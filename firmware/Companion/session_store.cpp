#include "session_store.h"
#include "session_files.h"
#include <Arduino.h>
#include <Preferences.h>
#include <memory>
#include <new>
namespace session {
namespace {
Preferences store;bool opened=false;
template<class S,unsigned Version> struct BankRecord{uint32_t version=Version;S current{},previous{};bool canUndo=false;uint8_t lastOp=0;uint32_t sourceKey{};int sourceCount=-1;};
using Core=BankRecord<State,7>;
static_assert(sizeof(State)==200 && sizeof(Core)==416,
              "Keep the 0.1.11 session core; use optional fields for new data");
struct Record : Core { character::Fields fields{}, previousFields{}; };
constexpr uint8_t trailerMagic[]={'C','F','X',1};
constexpr size_t headerSize=sizeof(Core)+sizeof(trailerMagic)+4;
constexpr size_t maxBank=headerSize+2*character::Fields::capacity;
using RecordV6=BankRecord<StoredStateV6,6>;
// FAT holds the two full snapshots. A torn write to the inactive bank cannot change the NVS pointer.
struct Pointer {uint32_t marker{},hash{};};
constexpr uint32_t bankMarker=0x53455360;
uint32_t cachedId{};
Pointer cachedPointer{};
Record cached{};
uint32_t checksum(const void *data,size_t length){
    auto *bytes=static_cast<const uint8_t*>(data);
    uint32_t h=2166136261u;
    for(size_t i=0;i<length;++i)h=(h^bytes[i])*16777619u;
    return h;
}
struct V5Record{uint32_t version;StoredStateV5 current,previous;bool canUndo;uint8_t lastOp;};
struct V4Record{uint32_t version;StoredStateV4 current,previous;bool canUndo;uint8_t lastOp;};
struct V3Record{uint32_t version;StoredStateV3 current,previous;bool canUndo;uint8_t lastOp;};
struct LegacyState{uint8_t spent[pools],created[5],spUsed;bool restored;};
struct LegacyRecord{uint32_t version;LegacyState current,previous;bool canUndo;uint8_t lastOp;};
static_assert(sizeof(LegacyRecord)==56);
struct V2State{
    uint8_t spent[pools],created[5],spUsed;
    bool restored;
    uint16_t temp,mageRounds,frostRounds;
    uint8_t cold;
    bool shieldSpell,tempKnown,useMisc;
};
struct V2Record{uint32_t version;V2State current,previous;bool canUndo;uint8_t lastOp;};
static_assert(sizeof(V2State)==36 && sizeof(V2Record)==80);
State migrate(const LegacyState &old){
    State s{};memcpy(s.spent,old.spent,pools);memcpy(s.created,old.created,5);
    s.spUsed=old.spUsed;s.restored=old.restored;return s;
}
State migrate(const V2State &old){
    State s{};memcpy(s.spent,old.spent,pools);memcpy(s.created,old.created,5);
    s.spUsed=old.spUsed;s.restored=old.restored;s.temp=old.temp;s.mageRounds=old.mageRounds;
    s.shieldSpell=old.shieldSpell;s.tempKnown=old.tempKnown;s.useMisc=old.useMisc;
    if(old.temp && old.cold>=5 && old.cold<=45 && old.cold%5==0)
        s.agathysRounds[old.cold/5-1]=old.frostRounds;
    return s;
}
void hydrate(State &s,const Build &b){
    if (b.tableHP) {
        s.hp.maximum=b.hpHint;
        s.hp.current=std::min(s.hp.current,s.hp.maximum);
    }
    reconcileUses(b,s);if(b.martialKnown)martial::reconcile(b.martial,s.combat);
    if(b.armored)s.mageRounds=0;
    if(b.known)for(int pool=0;pool<pools;pool++)s.spent[pool]=std::min(s.spent[pool],b.limit[pool]);
    s.spUsed=std::min(s.spUsed,b.spMax);
    for(int i=0;i<5;i++)if(!canCreate(b,i+1))s.created[i]=0;
    if(!b.modern || b.sorcerer<5)s.restored=false;
    if(!s.tempKnown){s.temp=std::clamp(b.sourceTemp,0,65535);s.tempKnown=true;}
    if(!s.temp)setTemp(s,0);
}
String key(uint32_t id){return "s"+String(id);}
bool ready(){if(!opened)opened=store.begin("dnd-session");return opened;}
bool readBank(uint32_t id,bool bank,uint32_t expectedHash,Record &r){
    auto length=sessionfiles::size(id,bank);
    if(length==sizeof(Core)){
        auto &core=static_cast<Core&>(r);
        if(!sessionfiles::read(id,bank,&core,sizeof(core)) || checksum(&core,sizeof(core))!=expectedHash ||
           core.version!=7)return false;
    }else if(length==sizeof(RecordV6)){
        RecordV6 old;
        if(!sessionfiles::read(id,bank,&old,sizeof(old)) || old.version!=6 || checksum(&old,sizeof(old))!=expectedHash)return false;
        static_cast<StoredStateV6 &>(r.current)=old.current;
        static_cast<StoredStateV6 &>(r.previous)=old.previous;
        r.canUndo=old.canUndo;r.lastOp=old.lastOp;r.sourceKey=old.sourceKey;r.sourceCount=old.sourceCount;
    }else{
        if(length<headerSize || length>maxBank)return false;
        std::unique_ptr<uint8_t[]> bytes(new(std::nothrow) uint8_t[length]);
        if(!bytes || !sessionfiles::read(id,bank,bytes.get(),length) ||
           checksum(bytes.get(),length)!=expectedHash)return false;
        auto *header=bytes.get()+sizeof(Core);
        if(memcmp(header,trailerMagic,sizeof(trailerMagic)))return false;
        unsigned current=character::Fields::readU16(header+4), previous=character::Fields::readU16(header+6);
        if(headerSize+current+previous!=length || !r.fields.load(bytes.get()+headerSize,current) ||
           !r.previousFields.load(bytes.get()+headerSize+current,previous))return false;
        memcpy(static_cast<Core*>(&r),bytes.get(),sizeof(Core));
        if(r.version!=7)return false;
    }
    return true;
}
bool get(uint32_t id,Record &r){
    if(!ready())return false;
    auto k=key(id);
    auto length=store.getBytesLength(k.c_str());
    if(length==sizeof(Pointer)){
        Pointer pointer;
        if(store.getBytes(k.c_str(),&pointer,sizeof(pointer))!=sizeof(pointer) ||
           (pointer.marker&~1u)!=bankMarker)return false;
        if(cachedId==id && pointer.marker==cachedPointer.marker && pointer.hash==cachedPointer.hash){
            r=cached;return true;
        }
        if(!readBank(id,pointer.marker&1,pointer.hash,r))return false;
        cached=r;cachedId=id;cachedPointer=pointer;return true;
    }
    if(length==sizeof(LegacyRecord)){
        LegacyRecord old{};
        if(store.getBytes(k.c_str(),&old,sizeof(old))!=sizeof(old) || old.version!=1)return false;
        r.current=migrate(old.current);r.previous=migrate(old.previous);r.canUndo=old.canUndo;r.lastOp=old.lastOp;return true;
    }
    if(length==sizeof(V2Record)){
        V2Record old{};
        if(store.getBytes(k.c_str(),&old,sizeof(old))!=sizeof(old) || old.version!=2)return false;
        r.current=migrate(old.current);r.previous=migrate(old.previous);r.canUndo=old.canUndo;r.lastOp=old.lastOp;return true;
    }
    if(length==sizeof(V3Record)){
        V3Record old{};
        if(store.getBytes(k.c_str(),&old,sizeof(old))!=sizeof(old) || old.version!=3)return false;
        static_cast<StoredStateV3 &>(r.current)=old.current;
        static_cast<StoredStateV3 &>(r.previous)=old.previous;
        r.canUndo=old.canUndo;r.lastOp=old.lastOp;return true;
    }
    if(length==sizeof(V4Record)){
        V4Record old{};
        if(store.getBytes(k.c_str(),&old,sizeof(old))!=sizeof(old) || old.version!=4)return false;
        static_cast<StoredStateV4 &>(r.current)=old.current;
        static_cast<StoredStateV4 &>(r.previous)=old.previous;
        r.canUndo=old.canUndo;r.lastOp=old.lastOp;return true;
    }
    if(length==sizeof(V5Record)){
        V5Record old{};
        if(store.getBytes(k.c_str(),&old,sizeof(old))!=sizeof(old) || old.version!=5)return false;
        static_cast<StoredStateV5 &>(r.current)=old.current;
        static_cast<StoredStateV5 &>(r.previous)=old.previous;
        r.canUndo=old.canUndo;r.lastOp=old.lastOp;return true;
    }
    return false;
}
bool save(uint32_t id,const Record &r){
    if(!ready())return false;
    auto k=key(id);
    bool bank=false;
    if(store.getBytesLength(k.c_str())==sizeof(Pointer)){
        Pointer old;
        if(store.getBytes(k.c_str(),&old,sizeof(old))!=sizeof(old) || (old.marker&~1u)!=bankMarker)return false;
        bank=!(old.marker&1);
    }
    auto *data=reinterpret_cast<const uint8_t*>(static_cast<const Core*>(&r));
    size_t length=sizeof(Core);
    std::unique_ptr<uint8_t[]> storage;
    if(r.fields.size() || r.previousFields.size()){
        length=headerSize+r.fields.size()+r.previousFields.size();
        storage.reset(new(std::nothrow) uint8_t[length]);
        if(!storage)return false;
        memcpy(storage.get(),data,sizeof(Core));
        auto *header=storage.get()+sizeof(Core);
        memcpy(header,trailerMagic,sizeof(trailerMagic));
        character::Fields::writeU16(header+4,r.fields.size());
        character::Fields::writeU16(header+6,r.previousFields.size());
        memcpy(storage.get()+headerSize,r.fields.data(),r.fields.size());
        memcpy(storage.get()+headerSize+r.fields.size(),r.previousFields.data(),r.previousFields.size());
        data=storage.get();
    }
    Pointer pointer{bankMarker|unsigned(bank),checksum(data,length)};
    Core check;
    void *readback=storage ? static_cast<void*>(storage.get()) : static_cast<void*>(&check);
    if(!sessionfiles::write(id,bank,data,length) || !sessionfiles::read(id,bank,readback,length) ||
       checksum(readback,length)!=pointer.hash || store.putBytes(k.c_str(),&pointer,sizeof(pointer))!=sizeof(pointer))return false;
    cached=r;cachedId=id;cachedPointer=pointer;return true;
}
}
bool readable(uint32_t id){
    Record r;
    return ready() && (!store.isKey(key(id).c_str()) || get(id,r));
}
State read(uint32_t id,const Build &b){Record r;if(!get(id,r))return initial(b);hydrate(r.current,b);return r.current;}
vitals::Health health(uint32_t id){Record r;return get(id,r)?r.current.hp:vitals::Health{};}
bool readFields(uint32_t id,character::Fields &out){
    if(!id || !ready())return false;
    if(!store.isKey(key(id).c_str()))return out.load(nullptr,0);
    Record r;
    if(!get(id,r))return false;
    out=r.fields;return true;
}
const char *commit(uint32_t id,const Build &b,Change c,std::initializer_list<FieldEdit> edits){
    if(c.op==Op::Feature && !edits.size())return "Could not save change";
    if(!id || !ready())return "Storage unavailable";
    Record r;
    if(!get(id,r)){
        if(store.isKey(key(id).c_str()))return "Saved state needs review";
        r.current=initial(b);
    }
    hydrate(r.current,b);auto before=r.current;
    if(auto error=apply(b,r.current,c))return error;
    r.previousFields=r.fields;
    for(const auto &edit:edits)
        if(!r.fields.set(edit.key,edit.value,edit.size))return "Could not save change";
    r.previous=before;r.canUndo=true;r.lastOp=static_cast<uint8_t>(c.op);
    r.sourceCount=-1;
    if(c.op==Op::Coin){r.sourceKey=c.pool;r.sourceCount=b.bag.money[c.pool];}
    if(c.op==Op::Stock || c.op==Op::ItemUse){
        pack::Item it;
        if(b.bag.item(c.itemId,it)){r.sourceKey=c.itemId;r.sourceCount=it.stock;}
    }
    return save(id,r)?nullptr:"Could not save change";
}
const char *commit(uint32_t id,const Build &b,Change c){return commit(id,b,c,{});}
bool undo(uint32_t id){
    Record r;if(!get(id,r) || !r.canUndo)return false;
    r.current=r.previous;r.fields=r.previousFields;r.previousFields.clear();r.canUndo=false;return save(id,r);
}
bool last(uint32_t id,Op &op){Record r;if(!get(id,r) || !r.canUndo)return false;op=Op(r.lastOp);return true;}
void reconcile(uint32_t id,const Build &build){
    Record r;
    if(!get(id,r))return;
    auto before=static_cast<const Core&>(r);
    auto refresh=[&](State &s){
        hydrate(s,build);
        if(build.bag.find)for(auto &v:s.bag.edits){
            pack::Item it;
            if(v.id && (!build.bag.item(v.id,it) || v.count==it.stock))v={};
        }
        for(int i=0;i<pack::coinCount;++i)if(build.bag.money[i]>=0 && build.bag.money[i]==s.bag.balances[i])
            s.bag.editedCoins&=~(1u<<i);
    };
    refresh(r.current);
    if(r.canUndo)refresh(r.previous);
    if(r.canUndo && r.sourceCount>=0){
        if(Op(r.lastOp)==Op::Coin && r.sourceKey<pack::coinCount){
            int source=build.bag.money[r.sourceKey];if(source>=0 && source!=r.sourceCount)r.canUndo=false;
        }else if(build.bag.find){
            pack::Item it;
            if(!build.bag.item(r.sourceKey,it) || it.stock!=r.sourceCount)r.canUndo=false;
        }
    }
    if(before.canUndo!=r.canUndo || memcmp(&before.current,&r.current,sizeof(State)) || memcmp(&before.previous,&r.previous,sizeof(State)))save(id,r);
}
String bondKey(uint32_t id){return "b"+String(id);}
uint32_t bondChoice(uint32_t character){
    if(!character || !ready())return 0;
    auto k=bondKey(character);
    uint32_t item=0;
    return store.isKey(k.c_str()) && store.getBytes(k.c_str(),&item,sizeof(item))==sizeof(item)?item:0;
}
bool setBondChoice(uint32_t character,uint32_t item){
    if(!character || !ready())return false;
    auto k=bondKey(character);
    if(!item)return !store.isKey(k.c_str()) || store.remove(k.c_str());
    return store.putBytes(k.c_str(),&item,sizeof(item))==sizeof(item);
}
void forget(uint32_t id){
    if(!ready())return;
    auto k=key(id);
    if(store.isKey(k.c_str()) && !store.remove(k.c_str()))return;
    if(cachedId==id)cachedId=0;
    sessionfiles::erase(id);
    setBondChoice(id,0);
}
}

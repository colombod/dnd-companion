// Run against the production catalog, import and bank transaction code.
#include "../firmware/Companion/library.h"
#include "../firmware/Companion/session_store.h"
#include "Preferences.h"
#include <cassert>
#include <iostream>
#include <sstream>

void removePortrait(uint32_t id){session::forget(id);}
namespace play {void forgetMix(uint32_t){}}

using character::Fields;
constexpr uint16_t known=1, future=0xe712;
const uint8_t first[]={0,0x80,0xff}, second[]={5};

void expect(const Fields &fields,uint16_t key,const uint8_t *expected,unsigned count){
    unsigned n;
    auto p=fields.get(key,n);
    assert(n==count);
    if(count)assert(p && !memcmp(p,expected,count));
    else assert(!p);
}

void codec(){
    Fields f;
    assert(f.set(future,first,sizeof(first)) && f.set(known,second,1));
    const uint8_t canonical[]={1,0,1,0,5,0x12,0xe7,3,0,0,0x80,0xff};
    assert(f.size()==sizeof(canonical) && !memcmp(f.data(),canonical,sizeof(canonical)));
    unsigned n;
    auto value=f.get(future,n);
    assert(f.set(known,value,n)); // Overlapping source is legal.
    assert(f.set(known,nullptr,0));
    expect(f,future,first,3);
    for(const std::vector<uint8_t> bad : {std::vector<uint8_t>{1,0,1}, {0,0,1,0,1},
        {1,0,0,0}, {1,0,2,0,1}, {1,0,1,0,5,1,0,1,0,6}, {2,0,1,0,5,1,0,1,0,6}}){
        assert(!f.load(bad.data(),bad.size()));expect(f,future,first,3);
    }
    uint8_t maximum[Fields::capacity-4]{};
    assert(!f.set(known,maximum,sizeof(maximum)) && !f.set(0,nullptr,0));
    assert(f.set(future,maximum,sizeof(maximum)) && f.size()==Fields::capacity);
    assert(!f.set(known,second,1));
}

Sheet source(const char *fixture,uint32_t id) {
    std::istringstream input(fixture);
    Sheet sheet{}; JsonDocument book;
    assert(!parseSheet(input,id,sheet,&book) && book["schema"]==8);
    return sheet;
}

void profiles(){
    auto a=source(R"({"success":true,"data":{"id":100,"name":"Elm","actions":{"class":[]},"unknown":{"nested":[1,2]},"classes":[{"level":3,"definition":{"name":"Druid"}}]}})",100);
    auto b=source(R"({"success":true,"data":{"id":101,"name":"Sable","actions":{"class":[]},"classes":[{"level":5,"definition":{"name":"Monk"}}]}})",101);
    Library lib;lib.begin();
    assert(lib.save(a) && lib.save(b));
    assert(lib.setField(a.id,future,first,3) && lib.setField(a.id,known,second,1));
    assert(lib.setField(b.id,future,second,1));
    auto synced=a;synced.synced++;strcpy(synced.name,"Elm updated");
    assert(lib.save(synced)); // The sheet refresh path writes the core summary.
    Library reboot;reboot.begin();Fields f;
    assert(reboot.readable() && reboot.readFields(a.id,f));expect(f,future,first,3);
    assert(reboot.setField(a.id,known,nullptr,0) && reboot.readFields(a.id,f));
    expect(f,known,nullptr,0);expect(f,future,first,3);
    Preferences::failKey="x100";
    assert(!reboot.setField(a.id,future,second,1));Preferences::failKey.clear();
    assert(reboot.readFields(a.id,f));expect(f,future,first,3);
    assert(reboot.readFields(b.id,f));expect(f,future,second,1);
    // A future importer still uses the playable book schema, but this importer
    // cannot faithfully regenerate it. Even a direct summary save is guarded.
    synced.bookRevision=casting::importRevision+1;
    assert(reboot.save(synced) && casting::playable(synced.bookVersion));
    assert(casting::newerBook(synced.bookVersion,synced.bookRevision) && !reboot.save(a));
    auto &blob=Preferences::data.at("dnd-library1/x100");
    blob[3]++;auto unknown=blob;
    assert(!reboot.setField(a.id,known,second,1) && blob==unknown);
    assert(!reboot.readable() && !reboot.readFields(a.id,f));
    assert(reboot.remove(a.id) && reboot.save(a) && reboot.readFields(a.id,f) && !f.size());
    assert(reboot.readFields(b.id,f));expect(f,future,second,1);
    auto replacement=b;replacement.id=102;
    assert(reboot.save(replacement,b.id) && reboot.readFields(102,f) && !f.size());
    const auto catalog=Preferences::data.at("dnd-library1/catalog3");
    Preferences::data.at("dnd-library1/c100").push_back(0x88);
    Library partial;partial.begin();
    assert(!partial.readable() && !partial.save(a) && !partial.remove(102));
    assert(Preferences::data.at("dnd-library1/catalog3")==catalog);
}

void sessions(){
    using namespace session;
    constexpr uint32_t a=100,b=101;
    Build build{};build.limit[0]=4;
    Change cast{Op::Cast,0};
    assert(!commit(a,build,cast) && !commit(b,build,cast));
    assert(sessionfiles::size(a,false)==416); // Launch reader sees its exact record.
    assert(!commit(a,build,cast,{{future,first,3},{known,second,1}}));
    Fields f;
    auto load=[&](){assert(readable(b));assert(readFields(a,f));};
    load();expect(f,future,first,3);
    assert(read(a,build).spent[0]==2 && read(b,build).spent[0]==1);
    assert(!commit(a,build,cast)); // Acts as a writer with no knowledge of either extension.
    auto refreshed=build;refreshed.limit[0]=2;
    reconcile(a,refreshed);load();expect(f,future,first,3);
    assert(undo(a));load();expect(f,future,first,3);
    assert(!commit(a,build,{Op::Feature},{{known,nullptr,0}}));
    load();expect(f,known,nullptr,0);expect(f,future,first,3);
    assert(undo(a));load();expect(f,known,second,1);expect(f,future,first,3);
    uint8_t full[Fields::capacity]{};
    assert(commit(a,build,cast,{{future,nullptr,0},{known,full,sizeof(full)}}));
    sessionfiles::corruptWrite=true;
    assert(commit(a,build,cast,{{future,second,1}}));sessionfiles::corruptWrite=false;
    Preferences::failKey="s100";
    assert(commit(a,build,cast,{{future,second,1}}));Preferences::failKey.clear();
    load();expect(f,future,first,3);assert(read(a,build).spent[0]==2);
    assert(readFields(b,f) && !f.size() && read(b,build).spent[0]==1);

    // A correctly checksummed, unrecognized envelope must also fail closed.
    auto &pointer=Preferences::data.at("dnd-session/s100");
    uint32_t marker;memcpy(&marker,pointer.data(),4);
    auto &bank=sessionfiles::files.at({a,bool(marker&1)});
    assert(bank.size()>424 && bank[419]==1);
    bank[419]=2;
    uint32_t hash=2166136261u;
    for(auto octet:bank)hash=(hash^octet)*16777619u;
    memcpy(pointer.data()+4,&hash,4);
    auto before=bank,selector=pointer;
    assert(!readable(a) && !undo(a) && commit(a,build,cast) && !readFields(a,f));
    reconcile(a,build);assert(bank==before && pointer==selector);
}

int main(){
    codec();profiles();sessions();
    std::cout<<"Character format passed: refresh, reboot, unknown fields, atomic play and Undo, failed writes, incompatible data and character isolation.\n";
}

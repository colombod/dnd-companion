#include "../firmware/Companion/sheet.h"
#include "../firmware/Companion/session_store.h"
#include <Preferences.h>
#include <cassert>
#include <fstream>
#include <iostream>
using namespace session;

static void parity(){
    for(bool modern:{false,true}){
        for(int hit=0;hit<3;++hit)for(int payment=0;payment<3;++payment)
        for(bool action:{false,true})for(bool bonus:{false,true})for(bool free:{false,true})
        for(int slots=0;slots<3;++slots)for(int left=0;left<2;++left){
            Build b;b.martialKnown=true;b.martial.paladin=5;b.martial.paladin2024=modern;b.martial.attacks=2;b.limit[0]=slots;
            auto s=initial(b);s.turn={true,uint8_t(action+2*bonus)};s.combat.swings=left;s.combat.freeUsed=!free;
            auto old=s;Change c{Op::Strike};c.strike.outcome=martial::Outcome(hit);c.strike.melee=true;c.strike.smite=payment-2;
            if(apply(b,s,c)){
                assert(!memcmp(&s,&old,sizeof(s)));std::cout<<"reject\n";continue;
            }
            auto accepted=s;assert(apply(b,s,c) && !memcmp(&s,&accepted,sizeof(s)));
            std::cout<<(s.turn.used&1)<<" "<<int(bool(s.turn.used&2))<<" "<<!s.combat.freeUsed<<" "
                <<remaining(b,s,0)<<" "<<int(s.combat.swings)<<" "<<s.combat.revision<<" "<<martial::damageDice(1,c.strike.outcome)<<"\n";
        }
        for(int level:{1,2,5,10,20})for(bool attacked:{false,true})for(bool bonus:{false,true})
        for(int points:{0,1,2})for(int left:{0,1,2}){
            Build b;b.martialKnown=true;b.martial.monk=level;b.martial.monk2024=modern;
            auto s=initial(b);s.turn={true,uint8_t(2*bonus)};s.combat.attacked=attacked;
            int max=martial::focusMax(b.martial);s.combat.focusUsed=std::max(0,max-points);s.combat.flurryLeft=left;
            Change c{Op::Strike};c.strike.unarmed=true;c.strike.style=martial::Style::Flurry;
            if(apply(b,s,c))std::cout<<"reject\n";
            else std::cout<<max-s.combat.focusUsed<<" "<<int(s.combat.flurryLeft)<<"\n";
        }
    }
    for(auto h:{martial::Outcome::Miss,martial::Outcome::Hit,martial::Outcome::Critical})
        for(int count:{1,2})for(int flat:{-6,0,4}){
            martial::Strike a;a.outcome=h;int draws=0;
            auto dmg=martial::resolveDamage({},a,count,6,flat,0,[&](int){++draws;return 3;});
            std::cout<<dmg.weapon<<" "<<draws<<"\n";
        }
}
static void naturalRolls(){
    for(int face=1;face<=20;++face)for(int hit=0;hit<3;++hit){
        Build b;b.martialKnown=true;auto s=initial(b);s.turn.tracking=true;
        Change c{Op::Strike};c.strike.kept=face;c.strike.outcome=martial::Outcome(hit);
        std::cout<<int(!apply(b,s,c))<<"\n";
    }
}
static void legacyBank(){
    struct V6 {uint32_t version=6;StoredStateV6 current{},previous{};bool undo=true;
        uint8_t op=uint8_t(Op::Stock);uint32_t key=12;int count=5;};
    V6 old;old.current.tempKnown=old.previous.tempKnown=true;
    old.current.bag.tablePotions=3;old.previous.bag.tablePotions=4;
    old.current.turn={true,2};old.current.hp.maximum=old.current.hp.current=25;
    uint32_t hash=2166136261u;
    auto bytes=reinterpret_cast<const uint8_t*>(&old);
    for(size_t i=0;i<sizeof(old);++i)hash=(hash^bytes[i])*16777619u;
    uint32_t ptr[]={0x53455360,hash};Preferences prefs;prefs.begin("dnd-session");
    assert(sessionfiles::write(42,false,&old,sizeof(old)) && prefs.putBytes("s42",ptr,sizeof(ptr))==sizeof(ptr));
    Build b;b.martialKnown=true;b.martial.monk=5;b.martial.focusUsed=2;
    auto s=read(42,b);assert(s.bag.tablePotions==3 && s.turn.used==2 && s.combat.focusUsed==2);
    assert(undo(42) && read(42,b).bag.tablePotions==4);
    sessionfiles::failWrite=true;assert(commit(42,b,{Op::StartTurn}));sessionfiles::failWrite=false;
    assert(!read(42,b).turn.tracking && read(42,b).bag.tablePotions==4);
}
static void equipmentCases(const char *file){
    std::ifstream input(file);JsonDocument envelope;assert(!deserializeJson(envelope,input));
    auto d=envelope["data"];auto c=d["classes"][0];auto feature=c["classFeatures"].add<JsonObject>();
    feature["definition"]["name"]="Unarmored Defense";feature["definition"]["id"]=941;
    auto mod=d["modifiers"]["class"].add<JsonObject>();mod["type"]="bonus";mod["subType"]="unarmored-armor-class";
    mod["componentId"]=941;mod["value"]=3;
    auto property=d["inventory"][0]["definition"]["properties"].add<JsonObject>();
    property["name"]="Versatile";property["notes"]="1d8";
    auto bookFor=[&](){std::string json;serializeJson(envelope,json);Sheet sh{};JsonDocument book;
        assert(!parseSheet(json,900004,sh,&book));return book;};
    auto book=bookFor();assert(book["gear"]["ac"]==17 && book["actions"][1]["twoHand"]=="1d8");
    auto other=d["classes"].add<JsonObject>();other["level"]=6;other["definition"]["name"]="Rogue";other["definition"]["id"]=7;
    book=bookFor();assert(book["actions"][1]["die"]=="1d8" && book["actions"][1]["toHit"]==8);
    auto armor=d["inventory"].add<JsonObject>();armor["equipped"]=true;
    auto def=armor["definition"].to<JsonObject>();def["filterType"]="Armor";def["name"]="Shield";def["armorTypeId"]=4;def["armorClass"]=2;
    book=bookFor();assert(book["martial"]["arts"]==false && book["gear"]["ac"]==14);
    assert(book["actions"][1]["stat"]=="STR" && book["actions"][1]["die"]=="1d6" && book["actions"][1]["twoHand"].isNull());
    assert(book["actions"][2]["fixedDamage"]==1);
    def["armorTypeId"]=3;def["armorClass"]=16;book=bookFor();assert(book["gear"]["ac"]==16 && book["martial"]["arts"]==false);
}
static void resourceEdges(){
    for(bool modern:{false,true}){
        Build b;b.martialKnown=true;b.martial.monk=5;b.martial.monk2024=modern;b.martial.focusUsed=2;
        for(auto rest:{Op::ShortRest,Op::LongRest}){
            Change c{rest};auto s=initial(b);assert(!apply(b,s,c) && s.combat.focusUsed==(modern?0:2));
            c.meditated=true;assert(!apply(b,s,c) && !s.combat.focusUsed);
        }
        b.martial.paladin=5;b.martial.paladin2024=modern;b.limit[12]=1;
        auto s=initial(b);assert(!apply(b,s,{Op::StartTurn}));
        Change c{Op::Strike};c.strike.revision=s.combat.revision;c.strike.outcome=martial::Outcome::Hit;
        c.strike.smite=12;assert(apply(b,s,c));c.strike.melee=true;c.strike.unarmed=true;
        if(!modern){assert(apply(b,s,c));c.strike.unarmed=false;}
        assert(!apply(b,s,c) && !remaining(b,s,12));
        c.strike.smite=martial::freeSmite;c.strike.revision=s.combat.revision;
        assert(apply(b,s,c));assert(!apply(b,s,{Op::StartTurn}));c.strike.revision=s.combat.revision;
        if(modern){
            assert(!apply(b,s,c) && s.combat.freeUsed);
            assert(!apply(b,s,{Op::ShortRest}) && s.combat.freeUsed);
            assert(!apply(b,s,{Op::LongRest}) && !s.combat.freeUsed);
        }
        assert(martial::radiant(9,modern,true,martial::Outcome::Critical)==(modern?22:12));
    }
}
int main(int argc,char **argv){
    if(argc==1){parity();naturalRolls();return 0;}
    assert(argc==5);legacyBank();equipmentCases(argv[4]);resourceEdges();
    for(int i=0;i<4;++i){
        std::ifstream source(argv[i+1]);JsonDocument book;Sheet sheet{};
        assert(!parseSheet(source,900001+i,sheet,&book));
        auto row=book["actions"][1];auto b=casting::build(book);auto s=initial(b);
        assert(b.martialKnown && b.martial.attacks==2 && row["toHit"]==7 && row["weaponBonus"]==4);
        assert(b.baseAC==(i>=2?17:11));
        assert(row["die"]==(i==2?"1d6":"1d8"));
        assert(!commit(sheet.id,b,{Op::StartTurn}));
        auto before=read(sheet.id,b);Change c{Op::Strike};c.strike.revision=before.combat.revision;
        c.strike.melee=true;c.strike.monkWeapon=i>=2;c.strike.outcome=martial::Outcome::Critical;
        if(i<2)c.strike.smite=i==0?0:martial::freeSmite;
        assert(!commit(sheet.id,b,c));assert(commit(sheet.id,b,c));
        auto after=read(sheet.id,b);assert(after.combat.swings==1 && after.turn.used==(i==1?3:1));
        assert(undo(sheet.id));auto restored=read(sheet.id,b);assert(!memcmp(&before,&restored,sizeof(before)));
    }
    std::cout<<"Four filtered imports and durable Attack / Undo passed.\n";
}

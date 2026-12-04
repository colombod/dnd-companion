#include "local_party.h"
#include "release_config.h"
#include "guest_table.h"
#include <Preferences.h>

namespace party {
namespace {
const char *const names[]={"Lanterns","Tides","Embers"};
struct Membership { uint32_t founder; uint32_t nameIndex; };
Membership current{};
bool loaded=false;
void load(){
    if(loaded)return;
    Preferences prefs;
    if(prefs.begin("qw-party",true)){
        if(prefs.getBytesLength("founder")==sizeof(current))
            prefs.getBytes("founder",&current,sizeof(current));
        prefs.end();
    }
    loaded=true;
}
bool store(Membership next){
    Preferences prefs;
    if(!prefs.begin("qw-party",false))return false;
    bool ok=prefs.putBytes("founder",&next,sizeof(next))==sizeof(next);
    if(ok)current=next;
    return ok;
}
}
const char *suggestion(int index){return names[index%3];}
const char *founderName(uint32_t character){load();return character && current.founder==character && current.nameIndex<3?names[current.nameIndex]:nullptr;}
const char *name(uint32_t character){
    if(!QUESTWHEEL_PARTY_PREVIEW)return nullptr;
    load();
    if(auto guest=guestTable::name(character))return guest;
    return character && current.founder==character && current.nameIndex<3?names[current.nameIndex]:nullptr;
}
bool found(uint32_t character,int index){
    load();
    return character && !current.founder && index>=0 && index<3 && store({character,uint32_t(index)});
}
bool leave(uint32_t character){if(guestTable::name(character))return guestTable::forget(character);
    return name(character) && store({0,0});}
}

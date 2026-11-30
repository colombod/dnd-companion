#include "../firmware/Companion/local_character.h"
#include "../firmware/Companion/session_store.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>

JsonDocument fixture(const char *name) {
    std::ifstream file(std::string("tools/test_support/local-characters/")+name+".json");
    JsonDocument doc;
    assert(file && !deserializeJson(doc,file));
    return doc;
}
int main() {
    for (const bool caster : {false,true}) {
        const uint32_t id=caster?0x80000002u:0x80000001u;
        auto file=fixture(caster?"caster":"martial");
        Sheet s{}; JsonDocument book;
        assert(!localchar::convert(file.as<JsonObjectConst>(),id,s,book) && localchar::owns(s));
        int mod{};
        assert(checks::Prepared(s.rolls,s.level,caster?2:3).modifier(mod) && mod==5);
        assert(checks::Prepared(s.rolls,s.level,checks::saves+(caster?4:2)).modifier(mod) && mod==(caster?3:4));
        assert(book["actions"][0]["toHit"]==5 && moves::readDice(book["actions"][0]["die"]).valid());
        const auto b=casting::build(book);
        assert(session::read(id,b).hp.maximum==(caster?19:29));
        assert(!session::commit(id,b,{session::Op::TakeHit,-1,0,false,session::Ward::None,3}));
        if(caster) {
            assert(!session::commit(id,b,{session::Op::Cast,0}));
            assert(session::remaining(b,session::read(id,b),0)==3);
        } else {
            session::Change use{session::Op::ItemUse};use.itemId=14;
            assert(!session::commit(id,b,use));
        }
        JsonDocument exported;
        std::string portable;serializeJson(book["local"],portable);
        assert(!deserializeJson(exported,portable));
        assert(exported.as<JsonObjectConst>()==file.as<JsonObjectConst>());
        exported["name"]="Renamed";
        assert(!localchar::convert(exported.as<JsonObjectConst>(),id,s,book) && s.id==id);
        auto changed=casting::build(book);
        assert(session::read(id,changed).hp.current==(caster?16:26));
        assert(session::undo(id)); // Renaming still allows undo of the last use.
        assert(session::read(id,changed).hp.current==(caster?16:26));
        if(caster)assert(session::remaining(changed,session::read(id,changed),0)==4);
        exported["scores"][2]=0;
        assert(localchar::convert(exported.as<JsonObjectConst>(),id,s,book));
        exported=fixture("martial");exported["resources"][1]=exported["resources"][0];
        assert(localchar::convert(exported.as<JsonObjectConst>(),id,s,book));
        exported=fixture("caster");exported["slots"][0]=1.75;
        assert(localchar::convert(exported.as<JsonObjectConst>(),id,s,book));
        exported=fixture("caster");exported["version"]=2;
        assert(localchar::convert(exported.as<JsonObjectConst>(),id,s,book));
    }
    std::cout<<"Two local sheets, exact modifiers, attack rolls, HP, slot/resource use, edit, Undo, file round trip and rejection passed.\n";
}

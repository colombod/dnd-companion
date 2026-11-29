#pragma once
#include "martial_rules.h"
#include "move_roll.h"
#include <ArduinoJson.h>
namespace equipment {
inline bool property(JsonVariantConst w,const char *name){
    for(auto p:w["properties"].as<JsonArrayConst>())if(p["name"]==name)return true;
    return false;
}
inline bool monkWeapon(JsonVariantConst w,bool modern){
    if(w["attackType"]!=1)return false;
    if(modern)return w["categoryId"]==1 || (w["categoryId"]==2 && property(w,"Light"));
    return w["type"]=="Shortsword" || (w["categoryId"]==1 && !property(w,"Heavy") && !property(w,"Two-Handed"));
}
inline martial::Profile martialProfile(JsonObjectConst d){
    martial::Profile p;
    for(auto c:d["classes"].as<JsonArrayConst>()){
        int id=c["definition"]["id"]|0,level=c["level"]|0;
        bool monk=id==11 || id==2190880,paladin=id==4 || id==2190881,fighter=id==10 || id==2190879;
        if(monk){p.monk=level;p.monk2024=id==2190880;}
        if(paladin){p.paladin=level;p.paladin2024=id==2190881;}
        bool extra=monk || paladin || fighter || id==9 || id==2190875 || id==5 || id==2190882;
        if(extra && level>=5)p.attacks=std::max<int>(2,p.attacks);
        if(fighter && level>=11)p.attacks=level>=20?4:3;
    }
    for(auto a:d["actions"]["class"].as<JsonArrayConst>()){
        if(a["name"]=="Ki Points" || a["name"]=="Focus Points" || a["name"]=="Monk’s Focus" || a["name"]=="Monk's Focus")
            p.focusUsed=std::clamp(a["limitedUse"]["numberUsed"]|0,0,int(p.monk));
    }
    for(auto c:d["classSpells"].as<JsonArrayConst>())for(auto spell:c["spells"].as<JsonArrayConst>())
        if(spell["definition"]["name"]=="Divine Smite" && (spell["prepared"]==true || spell["alwaysPrepared"]==true))p.preparedSmite=true;
    for(auto spell:d["spells"]["class"].as<JsonArrayConst>())
        if(spell["definition"]["name"]=="Divine Smite" && spell["usesSpellSlot"]==false && spell["limitedUse"]["resetType"]==2)
            p.freeUsed=(spell["limitedUse"]["numberUsed"]|0)>0;
    return p;
}
inline void martialDie(JsonObject row,const char *key,int sides){
    auto roll=moves::readDice(row[key]);
    if(roll.count!=1 || roll.bonus || roll.sides>=sides)return;
    char die[8];snprintf(die,sizeof(die),"1d%d",sides);row[key]=die;
}
}

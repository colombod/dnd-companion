#pragma once
#include "pack_rules.h"
#include <algorithm>
#include <cstdint>

namespace martial {
enum class Style : uint8_t { Attack, BonusStrike, Flurry };
enum class Outcome : uint8_t { Miss, Hit, Critical };
constexpr int noSmite=-2, freeSmite=-1;
struct Profile {
    uint8_t attacks=1,monk{},paladin{},focusUsed{};
    bool monk2024{},paladin2024{},arts{},freeUsed{},preparedSmite{};
};
struct Progress {
    uint32_t revision{};
    uint8_t swings{},flurryLeft{},focusUsed{};
    bool attacked{},monkAttack{},freeUsed{},slotCast{},initialized{};
};
struct Strike {
    Style style=Style::Attack;
    Outcome outcome=Outcome::Miss;
    bool unarmed{},melee{},monkWeapon{},fiendOrUndead{};
    int smite=noSmite;
    uint8_t kept{};
    uint32_t revision{};
};
constexpr int artsDie(int monk,bool modern){
    return (modern?6:4)+2*(int(monk>=5)+int(monk>=11)+int(monk>=17));
}
constexpr bool permitsOutcome(int face,Outcome h){
    if(face==1)return h==Outcome::Miss;
    if(face==20)return h!=Outcome::Miss; // A target can negate the critical while still taking a hit.
    return face>=0 && face<=20;
}
constexpr int damageDice(int count,Outcome hit){
    return hit==Outcome::Miss?0:count*(hit==Outcome::Critical?2:1);
}
constexpr int radiant(int level,bool modern,bool special,Outcome hit){
    return damageDice((modern?level+1:std::min(5,level+1))+int(special),hit);
}
inline int radiantDice(const Profile &p,const Strike &a){
    int n=a.smite==noSmite?0:radiant(a.smite<0?1:a.smite%9+1,p.paladin2024,a.fiendOrUndead,a.outcome);
    if(p.paladin>=11 && a.melee && (!a.unarmed || p.paladin2024))n+=damageDice(1,a.outcome);
    return n;
}
struct Damage {int weapon{},radiant{};};
template<class Die>
inline Damage resolveDamage(const Profile &p,const Strike &a,int count,int sides,int flat,int fixed,Die die){
    Damage result;
    if(a.outcome==Outcome::Miss)return result;
    int sum=count?flat:fixed;
    for(int i=0;i<damageDice(count,a.outcome);++i)sum+=die(sides);
    result.weapon=std::max(0,sum);
    for(int i=0;i<radiantDice(p,a);++i)result.radiant+=die(8);
    return result;
}
inline void newTurn(Progress &p){
    ++p.revision;p.swings=0;p.flurryLeft=0;p.attacked=false;p.monkAttack=false;p.slotCast=false;
}
inline int attacksLeft(const Profile &p,const Progress &s,const pack::Turn &turn){
    return turn.used&pack::timingMask(pack::Timing::Action)?s.swings:p.attacks;
}
inline int focusMax(const Profile &p){return p.monk>=2?p.monk:0;}
inline void reconcile(const Profile &p,Progress &s){
    if(!s.initialized){s.focusUsed=p.focusUsed;s.freeUsed=p.freeUsed;s.initialized=true;}
    s.focusUsed=std::min<int>(s.focusUsed,focusMax(p));
    s.swings=std::min<int>(s.swings,p.attacks-1);
    if(p.monk<2)s.flurryLeft=0;
    if(!p.paladin2024 || p.paladin<2)s.freeUsed=false;
}
// Called on a trial snapshot. A resource failure subsequently discards the entire strike.
inline const char *strike(const Profile &p,Progress &s,pack::Turn &turn,const Strike &a){
    if(!turn.tracking)return "Start turn tracking";
    if(!permitsOutcome(a.kept,a.outcome))return "Check natural roll";
    if(a.revision!=s.revision)return "Attack already resolved";
    if(a.style==Style::Attack){
        if(s.swings)--s.swings;
        else {
            if(auto e=pack::spend(turn,pack::Timing::Action))return e;
            s.swings=p.attacks-1;
        }
        s.attacked=true;s.monkAttack|=a.monkWeapon || a.unarmed;
    }else{
        if(!p.monk || !a.unarmed)return "Unarmed strike required";
        if(a.style==Style::BonusStrike && (!p.arts || (!p.monk2024 && !s.monkAttack)))return "Martial Arts unavailable";
        if(a.style==Style::Flurry && (p.monk<2 || (!p.monk2024 && !s.attacked)))return "Flurry unavailable";
        if(a.style==Style::Flurry && s.flurryLeft)--s.flurryLeft;
        else{
            if(auto e=pack::spend(turn,pack::Timing::Bonus))return e;
            if(a.style==Style::Flurry){
                if(s.focusUsed>=focusMax(p))return "No points remaining";
                ++s.focusUsed;s.flurryLeft=p.monk2024 && p.monk>=10?2:1;
                if(!p.monk2024)s.swings=0;
            }
        }
    }
    if(a.smite!=noSmite){
        if(a.smite<freeSmite || a.smite>=18 || a.outcome==Outcome::Miss || !a.melee ||
           (!p.paladin2024 && a.unarmed) || (p.paladin<2 && !(p.paladin2024 && p.preparedSmite)))
            return "Smite unavailable";
        if(p.paladin2024){
            if(auto e=pack::spend(turn,pack::Timing::Bonus))return e;
            if(a.smite>=0 && s.slotCast)return "Spell slot already used";
            s.slotCast|=a.smite>=0;
        }
        if(a.smite==freeSmite){
            if(!p.paladin2024 || p.paladin<2 || s.freeUsed)return "Free Smite unavailable";
            s.freeUsed=true;
        }
    }
    ++s.revision;return nullptr;
}
}

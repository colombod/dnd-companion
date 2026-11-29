#include "martial_ui.h"
#include "play.h"
#include "session_store.h"
#include "round_controls.h"
#include "rim_text.h"
#include "board.h"
#include "ui_language.h"
#include "roll_aid.h"
namespace martialui {
namespace {
using namespace martial;
using Event=bookui::Event;
enum class Stage { Closed, Choose, Outcome, Confirm, Receipt };
Stage stage;
uint32_t character;
Strike strike;
String name,error,damageType;
moves::Roll attack,damage;
int total,kept,fixedDamage,weaponTotal,radiantTotal;
constexpr uint32_t gold=0xf5d390,ink=0x172129,teal=0xa8e3da,ivory=0xf7edda;
constexpr dial::Capsule upper{180,139,198,42},middle{180,190,230,44},lower{180,244,194,44};
constexpr dial::Capsule miss{100,201,95,46},hit{205,201,95,46};
const char *styles[]={"Attack","Bonus strike","Flurry of Blows"};
const char *outcomes[]={"Miss","Hit","Critical"};
session::Change change(){session::Change c{session::Op::Strike};c.strike=strike;return c;}
bool legal(const session::Build &b,session::State s,int payment){
    auto c=change();c.strike.smite=payment;
    return !session::apply(b,s,c);
}
void cycle(const session::Build &b,const session::State &s,int step){
    // No Smite, free casting, nine normal pools and nine Pact pools.
    for(int i=0;i<20;++i){
        strike.smite=(strike.smite+2+20+step)%20-2;
        if(legal(b,s,strike.smite))return;
    }
    strike.smite=noSmite;
}
String payment(){
    if(strike.smite==noSmite)return ui::tr("No Smite");
    if(strike.smite==freeSmite)return ui::tr("Free Smite");
    return String(ui::tr(strike.smite>=9?"Pact L":"Spell L"))+session::level(strike.smite);
}
void choose(){stage=Stage::Choose;strike.kept=0;strike.outcome=Outcome::Miss;strike.smite=noSmite;strike.fiendOrUndead=false;error="";}
}
void reset(){stage=Stage::Closed;}
bool active(){return stage!=Stage::Closed;}
void open(uint32_t id,JsonObjectConst row,moves::Roll atk,moves::Roll dmg){
    character=id;name=row["name"]|"";damageType=row["type"]|"";
    attack=atk;damage=dmg;fixedDamage=row["fixedDamage"]|0;
    strike={};strike.unarmed=row["unarmed"]==true;strike.melee=row["melee"]==true;
    strike.monkWeapon=row["monkWeapon"]==true;choose();
}
void rolled(int value,int face){
    total=value;kept=face;strike.kept=face;stage=Stage::Outcome;error="";
}
void draw(JsonDocument &book){
    auto b=casting::build(book);auto s=session::read(character,b);
    auto &p=b.martial;
    arcText(ui::tr(stage==Stage::Receipt?"Attack result":"Weapon attack"),ArcLabel::PlayTitle,gold);
    dial::text(name,85,244,&lv_font_montserrat_20,ivory,true);
    if(stage==Stage::Choose){
        if(!s.turn.tracking)middle.draw(ui::tr("Start turn"),ink,gold);
        else{
            strike.revision=s.combat.revision;
            for(int i=0;i<3;++i){
                auto c=change();c.strike.style=Style(i);auto trial=s;
                if(session::apply(b,trial,c))continue;
                String label=ui::tr(styles[i]);
                if(i==0)label+="  "+String(s.combat.swings?s.combat.swings:p.attacks);
                if(i==2)label+=s.combat.flurryLeft?"  "+String(s.combat.flurryLeft):String("  -1 ")+ui::tr(p.monk2024?"Focus":"Ki");
                (i==0?upper:i==1?middle:lower).draw(label,ink,i==0?gold:teal);
            }
            if(!s.combat.swings && (s.turn.used&1))dial::text(ui::tr("Action spent"),134,180,&lv_font_montserrat_18,ivory);
        }
    }else if(stage==Stage::Outcome){
        dial::text(String(total),139,176,&lv_font_montserrat_36,gold);
        if(kept==1 || kept==20)dial::text(ui::tr(kept==1?"Natural 1":"Natural 20"),168,180,&lv_font_montserrat_14,teal);
        if(kept!=20)miss.draw(ui::tr("Miss"),ink,ivory);
        if(kept!=1){hit.draw(ui::tr("Hit"),ink,teal);lower.draw(ui::tr("Critical"),ink,kept==20?gold:ivory);}
    }else if(stage==Stage::Confirm){
        if(strike.style==Style::Flurry){
            int before=focusMax(p)-s.combat.focusUsed;
            dial::text(String(ui::tr(p.monk2024?"Focus":"Ki"))+"  "+before+" > "+(before-int(!s.combat.flurryLeft)),155,230,&lv_font_montserrat_18,teal);
        }
        String caption=ui::tr(outcomes[int(strike.outcome)]);
        if(strike.outcome!=Outcome::Miss){
            caption+="   ";
            if(damage.valid()){
                caption+=String(damageDice(damage.count,strike.outcome))+"d"+damage.sides;
                if(damage.bonus)caption+=String(damage.bonus>0?"+":"")+damage.bonus;
            }else caption+=String(fixedDamage);
            int n=radiantDice(p,strike);if(n)caption+=" + "+String(n)+"d8";
        }
        dial::text(caption,119,255,&lv_font_montserrat_20,ivory,true);
        bool hasSmite=false;
        if(p.paladin && strike.outcome!=Outcome::Miss && strike.melee)
            for(int pool=freeSmite;pool<session::pools && !hasSmite;++pool)hasSmite=legal(b,s,pool);
        if(hasSmite){
            middle.draw(payment(),ink,teal);
            if(strike.smite!=noSmite)dial::text(ui::tr(strike.fiendOrUndead?"Fiend / Undead":"Other target"),151,220,&lv_font_montserrat_14,ivory);
        }
        lower.draw(ui::tr("Confirm"),ink,gold);
    }else{
        dial::text(strike.outcome==Outcome::Miss?String(ui::tr("Miss")):String(weaponTotal+radiantTotal),125,185,&lv_font_montserrat_36,gold);
        String summary;
        if(strike.outcome!=Outcome::Miss){
            summary=String(weaponTotal)+" "+damageType;
            if(radiantDice(p,strike))summary+=" + "+String(radiantTotal)+" "+ui::tr("radiant");
        }
        dial::text(summary,165,250,&lv_font_montserrat_18,ivory,true);
        String remaining=String(martial::attacksLeft(p,s.combat,s.turn))+" "+ui::tr("attacks left");
        if(s.combat.flurryLeft)remaining+="  + "+String(s.combat.flurryLeft)+" "+ui::tr("Flurry");
        if(p.monk>=2)remaining+="   "+String(focusMax(p)-s.combat.focusUsed)+" "+ui::tr(p.monk2024?"Focus":"Ki");
        dial::text(remaining,202,264,&lv_font_montserrat_14,teal,true);
        dial::Capsule{117,250,99,42}.draw(ui::tr("Undo"),ink,ivory);
        dial::Capsule{234,250,103,42}.draw(ui::tr("Next"),ink,gold);
    }
    if(error.length())dial::text(error,281,224,&lv_font_montserrat_14,gold,true);
    returnArc(ui::tr(stage==Stage::Confirm?"Back to outcome":stage==Stage::Outcome?"Back to attack":"Back to weapon"));
}
bool turn(JsonDocument &book,int steps){
    if(stage!=Stage::Confirm || !steps || strike.outcome==Outcome::Miss)return false;
    auto b=casting::build(book);cycle(b,session::read(character,b),steps>0?1:-1);return true;
}
Event touch(JsonDocument &book,int x,int y,int dx,int dy){
    const auto move=dial::classifyGesture(dx,dy);
    const bool tap=move.tap;
    if(move.returns(x,y)){
        error="";
        if(stage==Stage::Confirm)stage=Stage::Outcome;
        else if(stage==Stage::Outcome)stage=Stage::Choose;
        else reset();
        return Event::Paint;
    }
    if(move.pageStep)return turn(book,move.pageStep)?Event::Paint:Event::None;
    if(!tap)return Event::None;
    auto b=casting::build(book);auto s=session::read(character,b);
    if(stage==Stage::Choose){
        if(!s.turn.tracking){
            if(!middle.contains(x,y))return Event::None;
            auto e=session::commit(character,b,{session::Op::StartTurn});if(e)error=ui::tr(e);
            return Event::Paint;
        }
        if(upper.contains(x,y))strike.style=Style::Attack;
        else if(middle.contains(x,y))strike.style=Style::BonusStrike;
        else if(lower.contains(x,y))strike.style=Style::Flurry;
        else return Event::None;
        strike.revision=s.combat.revision;
        if(auto e=session::apply(b,s,change())){error=ui::tr(e);return Event::Paint;}
        play::openMove(character,name,ui::tr(styles[int(strike.style)]),attack,true);return Event::Roll;
    }
    if(stage==Stage::Outcome){
        if(miss.contains(x,y))strike.outcome=Outcome::Miss;
        else if(hit.contains(x,y))strike.outcome=Outcome::Hit;
        else if(lower.contains(x,y))strike.outcome=Outcome::Critical;
        else return Event::None;
        if(!permitsOutcome(kept,strike.outcome))return Event::None;
        stage=Stage::Confirm;return Event::Paint;
    }
    if(stage==Stage::Confirm){
        if(middle.contains(x,y) && b.martial.paladin){turn(book,1);return Event::Paint;}
        if(y>=131 && y<=167 && abs(x-180)<100 && strike.smite!=noSmite){strike.fiendOrUndead=!strike.fiendOrUndead;return Event::Paint;}
        if(!lower.contains(x,y))return Event::None;
        if(auto e=session::commit(character,b,change())){error=ui::tr(e);return Event::Paint;}
        auto result=resolveDamage(b.martial,strike,damage.count,damage.sides,damage.bonus,fixedDamage,rollaid::die);
        weaponTotal=result.weapon;radiantTotal=result.radiant;stage=Stage::Receipt;pulse();return Event::Paint;
    }
    if(stage==Stage::Receipt){
        if(dial::Capsule{117,250,99,42}.contains(x,y)){
            session::Op last;
            if(!session::last(character,last) || last!=session::Op::Strike || !session::undo(character)){error=ui::tr("Could not save change");return Event::Paint;}
            choose();return Event::Paint;
        }
        if(dial::Capsule{234,250,103,42}.contains(x,y)){choose();return Event::Paint;}
    }
    return Event::None;
}
void describe(JsonDocument &book){
    auto b=casting::build(book);auto s=session::read(character,b);
    Serial.printf("MARTIAL stage=%d style=%d outcome=%d smite=%d swings=%u available=%d slot1=%d flurry=%u focus=%u free=%u turn=%u dice=%d radiant=%d damage=%d revision=%u\n",
        int(stage),int(strike.style),int(strike.outcome),strike.smite,s.combat.swings,martial::attacksLeft(b.martial,s.combat,s.turn),session::remaining(b,s,0),s.combat.flurryLeft,s.combat.focusUsed,
        s.combat.freeUsed,s.turn.used,damageDice(damage.count,strike.outcome),radiantDice(b.martial,strike),weaponTotal+radiantTotal,s.combat.revision);
}
}

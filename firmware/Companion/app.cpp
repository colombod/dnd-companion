#include "local_party.h"
#include "puck_host.h"
#include "party_radio.h"
#include "ui_language.h"
#include "app.h"
#include "usb_setup.h"
#include "ota.h"
#include "board.h"
#include "backlight.h"
#include "idle_scene.h"
#include "play.h"
#include "dice_gestures.h"
#include "book_ui.h"
#include "boot_scene.h"
#include "resources_ui.h"
#include "health_ui.h"
#include "pack_ui.h"
#include "library.h"
#include "local_character.h"
#include <memory>
#include "refresh.h"
#include "rules.h"
#include "networks.h"
#include "portraits.h"
#include "face.h"
#include "rim_text.h"
using dial::Rim;
#include "setup_wifi.h"
#include "round_controls.h"
#include "profile_state.h"
#include <WiFi.h>
#include <ctime>

enum class Page { Boot, Picker, Sheet, Setup, Review, Device, Play, Book, Resources, Language, Firmware, Health, Pack, Party };
static int partySuggestion;
static bool tableOpen, findingTable, handingOff;
static const dial::Capsule findTable{180,89,166,44};
static const dial::Capsule hostButton{180,266,170,40};
static bool hostMenu;
static unsigned drawnHostSave;
static unsigned long searchDeadline;
static guestTable::Phase drawnGuest;
static int privateAdjustment;
static partyRadio::Stage drawnStage;
static constexpr dial::Capsule tablePlayer{105,180,132,44},tableDM{255,180,132,44};
static constexpr dial::Capsule tableLeft{108,230,126,44},tableRight{252,230,126,44};
static String partyError;
static constexpr dial::Capsule partyAction{180,224,182,46};
static int sheetPair;
static constexpr dial::Capsule sheetDice{180,217,76,44};
static constexpr int sheetPages=QUESTWHEEL_PARTY_PREVIEW?6:5;
static void shiftPair(int by){sheetPair=((sheetPair+by)%sheetPages+sheetPages)%sheetPages;}
static Library library;
static Page page = Page::Boot;
static int candidate;
static uint32_t fetching, noticeId, bootStart;
static String notice;
static uint32_t replacing, reviewTicket, reviewOld, checkedId, checkedAt;
static bool discardFetch,repairBook;
static Sheet proposed{};
static String oldPackDetail,newPackDetail;
// Read only verified bank contents. A background review must not replace the book on the play screen.
static void comparePack(const Sheet &old,const Sheet &next){
    oldPackDetail="";newPackDetail="";
    if(!sameSummary(old,next) || old.bookVersion!=casting::version || next.bookVersion!=casting::version ||
       old.bookHash==next.bookHash)return;
    RollJsonMemory memory;JsonDocument a(&memory),b(&memory);
    if(!readMoveBook(old.id,old.bookBank,old.bookHash,a) || !readMoveBook(next.id,next.bookBank,next.bookHash,b))return;
    auto left=pack::source(a),right=pack::source(b);
    if(left.find && right.find && a["pack"]!=b["pack"]){
        for(auto book:{&b,&a})for(auto row:(*book)["pack"].as<JsonArrayConst>()){
            uint32_t id=row["id"]|0u;pack::Item was,now;
            bool had=left.item(id,was),has=right.item(id,now);
            if(had==has && was.stock==now.stock)continue;
            String name=row["name"]|"?";
            oldPackDetail=(had?String(was.stock):String("0"))+" × "+name;
            newPackDetail=(has?String(now.stock):String("0"))+" × "+name;
            return;
        }
    }
    for(int i=0;i<pack::coinCount;++i)if(left.money[i]>=0 && right.money[i]>=0 && left.money[i]!=right.money[i]){
        oldPackDetail=String(left.money[i])+" "+pack::coins[i];
        newPackDetail=String(right.money[i])+" "+pack::coins[i];return;
    }
}
static int changedRoll(const Sheet &old,const Sheet &next) {
    if(!sameSummary(old,next) || !old.rolls.version || !next.rolls.version)return -1;
    int rulesOnly=-1;
    for(int i=0;i<checks::count;i++){
        int a=0,b=0;
        bool haveA=checks::Prepared(old.rolls,old.level,i).modifier(a);
        bool haveB=checks::Prepared(next.rolls,next.level,i).modifier(b);
        if(haveA!=haveB || a!=b)return i;
        if(rulesOnly<0 && memcmp(&old.rolls.rows[i],&next.rolls.rows[i],sizeof(checks::Entry)))rulesOnly=i;
    }
    return rulesOnly;
}
static String reviewDetail(const Sheet &s,int row){
    if(row<0)return ui::tr("Level ")+String(s.level)+"   •   "+s.classes;
    int bonus;
    String text=ui::tr(checks::name(row));
    if(row>=checks::saves)text+=ui::tr(" save");
    else if(row>=checks::plain)text+=ui::tr(" check");
    if(!checks::Prepared(s.rolls,s.level,row).modifier(bonus))return text+"  ?";
    text+="  ";if(bonus>=0)text+="+";text+=bonus;
    const auto &e=s.rolls.rows[row];
    if(e.flags&checks::Concentration)return text+ui::tr("  •  concentration");
    if(e.flags&checks::Conditional)return text+ui::tr("  •  situational");
    if(e.flags&checks::Advantage)return text+ui::tr("  •  advantage");
    if(e.flags&checks::Disadvantage)return text+ui::tr("  •  disadvantage");
    if(e.flags&checks::Override)return text+ui::tr("  •  override");
    const char *training[]={"",ui::tr("  •  half"),ui::tr("  •  proficient"),ui::tr("  •  expert")};
    return text+training[e.training];
}
struct ImportJob { uint32_t id; bool finished; String message; };
static ImportJob jobs[Library::capacity];
static int jobCount;
static bool redraw = true, wasOnline;
static String networkName;
static lv_obj_t *batteryLabel;
static Page statusReturn=Page::Picker,healthReturn=Page::Sheet,reviewReturn=Page::Sheet;
static void openReview(){
    if(page!=Page::Review)reviewReturn=page;
    page=Page::Review;
}
static constexpr dial::Capsule wifiSwitch{180,112,192,44};
static constexpr dial::Capsule dimmer{72,205,48,48}, brighter{288,205,48,48};
static backlight::State light;
static unsigned savedLight;
static uint32_t lightAdjustedAt;
static bool lightSaveFailed;
static const char *wifiNotice=nullptr;
static void adjustLight(int steps) {
    if (!light.adjust(steps)) return;
    lightSaveFailed=false;
    lightAdjustedAt=millis();
    display_set_brightness(light.percent());
    redraw=true;
}
static bool wakeOnly(uint32_t now) {
    bool dimmed=light.dimmed;
    bool consumed=light.input(now);
    if (dimmed) {
        idle_scene::dismiss();
        display_set_brightness(light.percent());
    }
    return consumed;
}
static void updateLight(uint32_t now) {
    if (light.idle(now)) {
        display_set_brightness(light.percent());
        idle_scene::show(now);
    }
    idle_scene::tick(now);
    if (light.level==savedLight || now-lightAdjustedAt<backlight::saveQuietMs) return;
    if (ui::saveBrightness(light.level)) savedLight=light.level;
    else {
        light.level=savedLight;
        lightSaveFailed=true;
        display_set_brightness(light.percent());
        redraw=true;
    }
}
static String batteryDetail() {
    if (onCharger()) {
        String detail=lastBatteryPercent()<0 ? String(ui::tr("Unplug for level")) :
                      String(ui::tr("Last on battery"))+" ~"+lastBatteryPercent()+"%";
        if (usbHostPresent()) return String(LV_SYMBOL_CHARGE " ")+ui::tr("On charger")+"  ·  "+detail;
        return detail;
    }
    String power=powerSummary();
    return power.startsWith("~") ? String(ui::tr("Estimated level"))+"  "+power.substring(1) : String(ui::tr(power.c_str()));
}
const Sheet *getSheet(uint32_t id) { int i=library.find(id);return i>=0?&library.records[i]:nullptr; }
static uint32_t artworkRevision;
void artworkChanged() {++artworkRevision;redraw=true;}
bool setDisplayLanguage(const String &code){
    if(!ui::setLanguage(code.c_str()))return false;
    redraw=true;
    return true;
}
bool setPickerArt(const String &mode) {
    if (!library.setPickerArt(mode)) return false;
    redraw=true;
    return true;
}

static const uint32_t ink = 0x111521, gold = 0xd9b478, paper = 0xf0e7d6, teal = 0x88cabb;

static lv_obj_t *textAt(const String &s, int y, int width, const lv_font_t *font, uint32_t color,
                        lv_label_long_mode_t mode=LV_LABEL_LONG_DOT) {
    auto *obj = lv_label_create(lv_scr_act());
    lv_obj_set_width(obj, width);
    lv_label_set_long_mode(obj, mode);
    lv_obj_set_height(obj, lv_font_get_line_height(font) + 2);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_label_set_text(obj, s.c_str());
    lv_obj_set_pos(obj, (360 - width) / 2, y);
    return obj;
}
static void circle(int diameter, int centerY, uint32_t color, int border) {
    auto *obj = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, diameter, diameter);
    lv_obj_set_pos(obj, (360-diameter)/2, centerY-diameter/2);
    lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(obj, border, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(color), 0);
}
static bool phoneJoined, showPageCode;
static void setupQR() {
    bool url = showPageCode;
    String payload = url ? "http://192.168.4.1/" : "WIFI:T:WPA;S:" + accessName + ";P:" + accessPassword + ";;";
    arcText(ui::tr(url?"2 · Open setup":"1 · Join dial Wi-Fi"),ArcLabel::PlayTitle,gold);
    auto *quiet = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(quiet);
    lv_obj_set_pos(quiet, 79, 61);
    lv_obj_set_size(quiet, 202, 202);
    lv_obj_set_style_radius(quiet, 10, 0);
    lv_obj_set_style_bg_color(quiet, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(quiet, LV_OPA_COVER, 0);
    auto *qr = lv_qrcode_create(quiet, 166, lv_color_black(), lv_color_white());
    if (qr && lv_qrcode_update(qr, payload.c_str(), payload.length()) == LV_RES_OK) lv_obj_center(qr);
    else {
        if(qr)lv_obj_del(qr);
        textAt(url ? String("192.168.4.1") : accessName, 139, 194, &lv_font_montserrat_18, ink);
        if(!url)textAt(accessPassword,174,194,&lv_font_montserrat_18,ink);
    }
    textAt(url ? "192.168.4.1" : ui::tr("Scan with your phone"), 269, 259, &lv_font_montserrat_14, paper);
    returnArc(ui::tr("Done  •  Library"));
}
static String syncLabel(const Sheet &s) {
    if (fetching && fetching == s.id) {
        uint32_t kib=refreshKiB();
        return kib ? String(kib)+" KiB" : String(ui::tr("Refreshing from Beyond..."));
    }
    if (notice.length() && noticeId == s.id) return ui::tr(notice.c_str());
    if (!s.id) return ui::tr("Local character");
    if (!s.synced) return ui::tr("Saved on dial");
    time_t t = s.synced;
    struct tm utc{};
    gmtime_r(&t, &utc);
    char date[40];
    strftime(date,sizeof(date),"%Y-%m-%d %H:%M UTC",&utc);
    return String(ui::tr("Cached"))+" "+date;
}
static void render() {
    redraw = false;
    auto *screen = lv_scr_act();
    batteryLabel=nullptr;
    lv_obj_clean(screen);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(ink), 0);
    circle(352, 180, 0x755b3c, 3);
    if(page==Page::Sheet && puckHost::transportActive() && puckHost::savePhase()==1){
        arcText("Party save",ArcLabel::PlayTitle,gold);
        textAt("Dexterity save",120,285,&lv_font_montserrat_28,paper);
        textAt("Requested by the DM",172,260,&lv_font_montserrat_18,teal);
        partyAction.draw("Roll save",ink,gold);return;
    }
    if (page == Page::Boot) {
        boot::draw();
        return;
    }
    if (page == Page::Setup) {
        setupQR();
        return;
    }
    if (page == Page::Firmware) {
        const auto &v = ota::view();
        using ota::Stage;
        arcText(ui::tr("Firmware"), ArcLabel::PlayTitle, gold);
        textAt(String(ui::tr("Installed")) + "   v" + ota::version(), 72, 268, &lv_font_montserrat_18, paper);
        textAt(String(ui::tr("Build ID")) + "   " + ota::buildId(), 99, 300, &lv_font_montserrat_18, teal);
        const char *heading = "Check for updates";
        switch (v.stage) {
            case Stage::RestorePreview: heading = "Restore firmware?"; break;
            case Stage::Checking: heading = "Checking..."; break;
            case Stage::Available: heading = "Update available"; break;
            case Stage::Current: heading = "Up to date"; break;
            case Stage::Installing: heading = "Installing"; break;
            case Stage::Restarting: heading = "Restarting..."; break;
            case Stage::Failed: heading = v.message; break;
            default: break;
        }
        textAt(ui::tr(heading), 130, 300, &lv_font_montserrat_20, paper);
        if (v.stage == Stage::Available) {
            textAt(String("v") + v.release.version + "   •   " + String(v.release.size / 1048576.0, 2) + " MiB",
                   159, 285, &lv_font_montserrat_18, gold);
            textAt(v.release.note, 191, 274, &lv_font_montserrat_14, paper, LV_LABEL_LONG_SCROLL_CIRCULAR);
        } else if (v.stage == Stage::RestorePreview) {
            textAt(String("v") + ota::previousVersion(), 161, 285, &lv_font_montserrat_20, gold);
            textAt(ui::tr("Keep characters and Wi-Fi"), 192, 274, &lv_font_montserrat_14, paper);
        } else if (!ota::busy() && ota::previousVersion()) {
            dial::Capsule{180,190,218,44}.draw(ui::tr("Previous firmware"), ink, teal);
        } else if (v.stage == Stage::Installing) {
            textAt(String(v.percent) + "%", 173, 205, &lv_font_montserrat_36, gold);
            textAt(ui::tr("Keep the dial powered"), 226, 250, &lv_font_montserrat_14, paper);
        }
        if (!ota::busy()) {
            const char *action = v.stage == Stage::Available ? "Install update" : "Check now";
            if (v.stage == Stage::RestorePreview) action = "Restore now";
            dial::Capsule{180,249,192,46}.draw(ui::tr(action), ink, gold);
        }
        if (v.stage != Stage::Installing && v.stage != Stage::Restarting)
            returnArc(ui::tr(v.stage==Stage::Available || v.stage==Stage::RestorePreview?"Firmware":"Device status"));
        return;
    }
    if(page==Page::Party){
        const auto &s=library.records[library.active];
        const char *active=party::name(s.id);
        if(auto art=partyBackdrop()){auto *im=lv_img_create(screen);lv_img_set_src(im,art);lv_obj_set_style_img_opa(im,LV_OPA_60,0);}
        arcText(ui::tr("Party"),ArcLabel::PlayTitle,gold);
        if(hostMenu){
            auto v=partyRadio::view();drawnStage=v.stage;
            textAt(v.stage==partyRadio::Stage::HostRequest?String("Admit ")+v.peer+(v.wantsDM?" as DM?":"?"):String("Hosting ")+party::founderName(s.id),100,270,&lv_font_montserrat_28,paper);
            if(v.stage==partyRadio::Stage::HostVoting){textAt(String(puckHost::approvals())+" of "+puckHost::eligible()+" approved",165,260,&lv_font_montserrat_20,teal);}
            else if(v.stage==partyRadio::Stage::HostRequest){partyAction.draw(v.wantsDM?"Approve DM":"Approve player",ink,gold);}
            else {
                textAt(v.stage==partyRadio::Stage::Waiting?"Open to players":v.stage==partyRadio::Stage::HostGrant?"Player approved":"Private table network",156,260,&lv_font_montserrat_20,teal);
                partyAction.draw("Invite player",ink,gold);
            }
            hostButton.draw(v.stage==partyRadio::Stage::HostRequest?"Decline":"Stop hosting",paper,ink);returnArc("Back to sheet");return;
        }
        if(findingTable){
            using partyRadio::Stage;const auto v=partyRadio::view();drawnStage=v.stage;drawnGuest=guestTable::phase();
            if(handingOff){
                textAt(drawnGuest==guestTable::Phase::Failed?"Host unreachable":"Joining table",150,255,&lv_font_montserrat_28,paper);
            }else if(v.stage==Stage::Offer){
                textAt(v.tableName,99,252,&lv_font_montserrat_28,paper);
                textAt(String(v.hostName)+" · "+v.tableCode,151,245,&lv_font_montserrat_20,teal);
                partyAction.draw("Join",ink,gold);
            }else if(v.stage==Stage::Compare){
                char code[8];snprintf(code,sizeof(code),"%03u %03u",unsigned(v.passkey/1000),unsigned(v.passkey%1000));
                textAt("Match host code",100,244,&lv_font_montserrat_20,paper);
                textAt(code,156,264,&lv_font_montserrat_36,gold);partyAction.draw("Confirm",ink,gold);
            }else{
                const char *label=v.stage==Stage::Waiting?"Finding party":v.stage==Stage::Requested?"Waiting for host":
                                  v.stage==Stage::Confirmed?"Confirming": "Search ended";
                textAt(label,145,260,&lv_font_montserrat_28,paper);
                if(v.stage==Stage::Waiting)textAt("Nearby tables",192,236,&lv_font_montserrat_18,teal);
            }
            returnArc("Back to party");return;
        }
        if(tableOpen){
            using partyRadio::Stage;
            auto v=partyRadio::view();drawnStage=v.stage;
            String title,caption;
            switch(v.stage){
            case Stage::Waiting:{
                char code[8];snprintf(code,sizeof(code),"%03u %03u",unsigned(v.passkey/1000),unsigned(v.passkey%1000));
                textAt("Bluetooth pairing",103,260,&lv_font_montserrat_20,paper);
                textAt(code,155,280,&lv_font_montserrat_36,gold);
                textAt("Enter on your computer",210,260,&lv_font_montserrat_18,teal);
                returnArc("Close table");return;
            }
            case Stage::ApproveDM:title=String(v.peer)+" as DM?";caption="Your approval is required";
                tableLeft.draw("Decline",paper,ink);tableRight.draw("Approve",ink,gold);break;
            case Stage::AwaitVote:title="Joining as DM";caption=String("Waiting for ")+v.peer;break;
            case Stage::Ready:title=v.dm?"Dexterity save":"DM approved";
                if(v.dm){caption=String("DC 15   ·   Private adjustment ")+(privateAdjustment>=0?"+":"")+privateAdjustment;partyAction.draw("Request save",ink,gold);}
                else caption=String("At the table with ")+v.peer;
                break;
            case Stage::Save:title="Dexterity save";caption=v.dm?String("Waiting for ")+v.peer:"Roll on your dial";
                if(!v.dm)partyAction.draw("Roll save",ink,gold);break;
            case Stage::Result:
                if(v.dm){title=String(v.face+v.bonus+privateAdjustment);caption=String(v.face+v.bonus)+" plus DM adjustment · "+(v.face+v.bonus+privateAdjustment>=15?"Pass":"Fail");}
                else {title=String(v.face+v.bonus);caption=String("d20: ")+v.face+"   Save bonus: "+v.bonus;}break;
            case Stage::Declined:title="DM declined";break;
            case Stage::Failed:title="Bluetooth unavailable";break;
            case Stage::Closed:title="Table closed";break;
            }
            textAt(title,119,270,&lv_font_montserrat_28,paper);
            textAt(caption,165,282,&lv_font_montserrat_14,teal);
            returnArc("Close table");return;
        }
        if(puckHost::following())hostButton.draw("Party player",paper,ink);
        else if(party::founderName(s.id))hostButton.draw(puckHost::active()?"Hosted table":"Host table",paper,ink);
        findTable.draw("Find party",paper,ink);
        textAt(active?active:party::suggestion(partySuggestion),139,260,&lv_font_montserrat_28,paper);
        if(active){tablePlayer.draw("As player",paper,ink);tableDM.draw("As DM",paper,ink);}
        else textAt(partyError.length()?partyError:String(ui::tr("Turn to choose a name")),169,280,&lv_font_montserrat_18,teal);
        partyAction.draw(ui::tr(active?"Leave party":"Create party"),ink,gold);
        returnArc(ui::tr("Back to sheet"));return;
    }
    if(page==Page::Language){
        arcText(ui::tr("Language"),ArcLabel::PlayTitle,gold);
        const char *names[]={"English","Italiano","Español"};
        for(int i=0;i<3;i++){
            bool active=int(ui::language())==i;
            dial::Capsule{180,110+57*i,190,46}.draw(names[i],active?ink:paper,active?gold:0x283b40);
        }
        returnArc(ui::tr("Device status"));
        return;
    }
    if (page==Page::Device) {
        arcText(ui::tr("Device status"),ArcLabel::PlayTitle,gold);
        String wifi=WiFi.isConnected()?networkName:String(ui::tr(networkEnabled()?"Wi-Fi offline":"Wi-Fi off"));
        textAt(wifiNotice?String(ui::tr(wifiNotice)):wifi,65,243,&lv_font_montserrat_20,paper,LV_LABEL_LONG_SCROLL_CIRCULAR);
        const char *action=networkEnabled()?"Turn Wi-Fi off":"Turn Wi-Fi on";
        bool busy=fetching || ota::busy() || puckHost::transportActive();
        wifiSwitch.draw(ui::tr(busy?"Wi-Fi in use":action),ink,busy?paper:teal);
        String power=powerSummary();
        String source=usbHostPresent()?String(ui::tr("USB dial code"))+"  "+dialCode():
                      onCharger()?String(LV_SYMBOL_CHARGE " ")+ui::tr("On charger"):
                      String(ui::tr(power=="Power ?"?"Power unclear":"Battery power"));
        textAt(source,138,300,&lv_font_montserrat_18,paper);
        batteryLabel=textAt(batteryDetail(),162,318,&lv_font_montserrat_14,teal);
        dimmer.draw("-",light.level>backlight::minLevel?paper:teal,0x283b40);
        brighter.draw("+",light.level<backlight::maxLevel?paper:teal,0x283b40);
        textAt(ui::tr(lightSaveFailed?"Could not save":"Brightness"),182,174,&lv_font_montserrat_14,teal);
        textAt(String(light.level*20)+"%",200,150,&lv_font_montserrat_20,paper);
        dial::Capsule{112,253,120,44}.draw(ui::tr("Language"),paper,0x25393f);
        dial::Capsule{248,253,120,44}.draw(ui::tr("Firmware"),paper,0x25393f);
        returnArc(statusReturn==Page::Picker?ui::tr("Back to library"):ui::tr("Back to sheet"));
        return;
    }
    if (page == Page::Review && reviewTicket) {
        int i=library.find(reviewOld);
        int row=i>=0?changedRoll(library.records[i],proposed):-1;
        arcText(ui::tr("Sheet update"),ArcLabel::PlayTitle,gold);
        textAt(ui::tr(row<0 && oldPackDetail.length()?"Cached sheet":"ON YOUR DIAL"), 81, 265, &lv_font_montserrat_14, teal);
        if (i>=0) {
            textAt(library.records[i].name, 101, 285, &lv_font_montserrat_20, paper);
            textAt(row<0 && oldPackDetail.length()?oldPackDetail:reviewDetail(library.records[i],row), 129, 298, &lv_font_montserrat_14, paper);
        }
        textAt(ui::tr("FROM D&D BEYOND"), 158, 284, &lv_font_montserrat_14, teal);
        textAt(proposed.name, 178, 298, &lv_font_montserrat_20, paper);
        textAt(row<0 && newPackDetail.length()?newPackDetail:reviewDetail(proposed,row), 207, 295, &lv_font_montserrat_14, paper);
        dial::Capsule{180,259,174,44}.draw(ui::tr("Apply update"),ink,gold);
        returnArc(ui::tr("Keep current"));
        return;
    }
    if (page==Page::Play && library.count && library.records[library.active].id==play::owner()) {
        const auto &sheet=library.records[library.active];
        play::draw(sheet,syncLabel(sheet));return;
    }
    if (page==Page::Play) page=Page::Picker;
    if(page==Page::Pack){
        if(library.count && library.records[library.active].id==packui::owner()){packui::draw(library.records[library.active]);return;}
        page=Page::Picker;
    }
    if(page==Page::Health){
        if(library.count && library.records[library.active].id==healthui::owner()){healthui::draw(library.records[library.active],healthReturn==Page::Book?"Back to defenses":"Back to sheet");return;}
        page=Page::Picker;
    }
    if(page==Page::Resources){
        if(library.count && library.records[library.active].id==resources::owner()){const auto &s=library.records[library.active];resources::draw(s,syncLabel(s));return;}
        page=Page::Picker;
    }
    if(page==Page::Book){
        if(library.count && library.records[library.active].id==bookui::owner()){
            const auto &s=library.records[library.active];bookui::draw(s,syncLabel(s));return;
        }
        page=Page::Picker;
    }
    bool picking = page == Page::Picker;
    if (!library.count) {
        arcText(ui::tr("Device status"),ArcLabel::Status,paper);
        textAt(ui::tr("Your characters"),125,296,&lv_font_montserrat_28,paper);
        textAt(ui::tr("Add a character in Setup"),184,296,&lv_font_montserrat_14,teal);
        arcText(String(LV_SYMBOL_SETTINGS "  ")+ui::tr(networkEnabled()?"Phone setup":"Wi-Fi settings"),ArcLabel::Action,teal);
        return;
    }
    const auto &s = library.records[picking ? candidate : library.active];
    const String mode=picking?library.pickerArt():"both";
    if (mode!="icon") if (const auto *portrait = backgroundFor(s.id)) {
        auto *img = lv_img_create(screen);
        lv_img_set_src(img, portrait);
        lv_obj_set_pos(img, 0, 0);
    }
    if (mode!="background") {
        circle(136,180,gold,2);
        auto *frame=lv_obj_create(screen);
        lv_obj_remove_style_all(frame);
        lv_obj_set_size(frame,iconSize,iconSize);
        lv_obj_center(frame);
        lv_obj_set_style_radius(frame,LV_RADIUS_CIRCLE,0);
        lv_obj_set_style_clip_corner(frame,true,0);
        lv_obj_set_style_bg_color(frame,lv_color_hex(0x22303d),0);
        lv_obj_set_style_bg_opa(frame,LV_OPA_COVER,0);
        lv_obj_clear_flag(frame,LV_OBJ_FLAG_SCROLLABLE);
        const auto *icon=iconFor(s.id,iconSource(s.avatar));
        if (icon) {
            auto *img=lv_img_create(frame);
            lv_img_set_src(img,icon);
            lv_obj_center(img);
        } else {
            auto *initial=lv_label_create(frame);
            size_t n=1;
            while (n<sizeof(s.name) && (uint8_t(s.name[n])&0xc0)==0x80) ++n;
            lv_label_set_text(initial,String(s.name).substring(0,n).c_str());
            lv_obj_set_style_text_font(initial,&lv_font_montserrat_36,0);
            lv_obj_set_style_text_color(initial,lv_color_hex(gold),0);
            lv_obj_center(initial);
        }
    }
    circle(354, 180, 0xa38759, 1);
    String suffix=" · ";
    String power=powerSummary();
    if (onCharger()) suffix+=LV_SYMBOL_CHARGE " ";
    suffix+=ui::tr(power.c_str());
    arcText(connectionArc(wasOnline?networkName:String(ui::tr(networkEnabled()?"Offline":"Wi-Fi off")),suffix),ArcLabel::Status,paper);
    if (picking) {
        String position=library.count==1 ? String(ui::tr("1 saved character")) :
                        String(ui::tr("Character"))+" "+(candidate+1)+ui::tr(" of ")+library.count;
        arcText(position,ArcLabel::Level,gold);
    } else {
        String stats=ui::tr("Level ")+String(s.level)+ui::tr("  •  Proficiency +")+String(dnd::proficiencyBonus(s.level));
        arcText(stats,ArcLabel::Level,gold);
    }
    arcText(s.name,ArcLabel::Name,paper);
    arcText(s.classes,ArcLabel::Classes,gold);
    if (picking) {
        arcText(String(LV_SYMBOL_SETTINGS "  ")+ui::tr(networkEnabled()?"Phone setup":"Wi-Fi settings"),ArcLabel::Action,teal);
    } else {
        play::sheetLandmark(false,sheetPair);play::sheetLandmark(true,sheetPair);
        sheetDice.draw(ui::tr("Dice"),paper,ink);
        if (beyondEnabled && !localchar::owns(s)) arcText(fetching==s.id?ui::tr("Refreshing..."):String(LV_SYMBOL_REFRESH "  ")+ui::tr("Refresh sheet"),ArcLabel::Action,paper);
        const auto hp=localchar::owns(s) ? session::read(s.id,casting::build(bookui::currentBook(s))).hp : session::health(s.id);
        if(fetching!=s.id && hp.maximum && (!hp.current || sheetPair==3)){
            String health=String(hp.current)+" / "+hp.maximum+" HP";
            if(!hp.current){
                const char *condition=hp.status==vitals::Status::Dying?"Dying":hp.status==vitals::Status::Stable?"Stable":"Dead";
                health+="  •  ";health+=ui::tr(condition);
            }
            if(auto name=party::name(s.id))health+=String(" · ")+name;
            arcText(health,ArcLabel::Cache,hp.current?teal:gold);
        }else if(party::name(s.id) && fetching!=s.id)arcText(String(ui::tr("In party"))+" · "+party::name(s.id),ArcLabel::Cache,teal);
        else arcText(syncLabel(s),ArcLabel::Cache,teal);
    }
}
static void pick() {
    if (setupActive) setupClose();
    page = Page::Picker;
    candidate = library.active;
    redraw = true;
}
static void browse(int n) {
    int count = library.count;
    if (!count) return;
    candidate = ((candidate + n) % count + count) % count;
    redraw = true;
}
static void openSheet(int index) {
    if (index<0 || index>=library.count) return;
    if (setupActive) setupClose();
    bool saved = library.select(index);
    sheetPair=0;
    page = Page::Sheet;
    if (reviewTicket && library.records[index].id==reviewOld) openReview();
    candidate = index;
    if (!saved) { noticeId = library.records[index].id; notice = "Selection not saved"; }
    pulse();
    redraw = true;
    Serial.printf("OPEN %u %s\n", library.records[index].id, library.records[index].name);
}
static const char *beginFetch(uint32_t id, uint32_t oldId,bool forceBody=false) {
    if (ota::busy()) return "Firmware update in progress";
    if (fetching || reviewTicket) return "Finish the current refresh or review first.";
    int i=library.find(id);
    if (!beyondEnabled || (i>=0 && localchar::owns(library.records[i])) ||
        (oldId && library.find(oldId)>=0 && localchar::owns(library.records[library.find(oldId)]))) return "Choose a linked character";
    if (!oldId && i<0 && library.count==Library::capacity) return "Character library full";
    if (!networkEnabled()) return "Wi-Fi off";
    if (!WiFi.isConnected()) return "Wi-Fi offline";
    auto now=time(nullptr);
    if (i>=0 && casting::newerBook(library.records[i].bookVersion,library.records[i].bookRevision))
        return "Update firmware to refresh this sheet";
    bool haveRolls=!forceBody && i>=0 && library.records[i].rolls.version && library.records[i].bookVersion==casting::version && library.records[i].bookRevision==casting::importRevision && library.records[i].bookHash;
    if (!oldId && haveRolls && ((id==checkedId && millis()-checkedAt<30000) ||
        (i>=0 && now>=1700000000 && now>=library.records[i].synced && now-library.records[i].synced<30)))
        return "Checked just now";
    if (!startRefresh(id, haveRolls ? library.records[i].tag : SourceTag{})) return "Could not start refresh";
    fetching = id;
    repairBook=forceBody;
    replacing = oldId;
    discardFetch = false;
    redraw = true;
    return nullptr;
}
const char *importLink(uint32_t id) { return beginFetch(id,0); }
const char *editLink(uint32_t oldId,uint32_t id) {
    if (!oldId || !id || library.find(oldId)<0) return "Choose a saved character and enter a valid link.";
    if (id!=oldId && library.find(id)>=0) return "That character already has an entry.";
    return beginFetch(id,oldId);
}
const char *removeLink(uint32_t id) {
    uint32_t browsing=library.records[candidate].id;
    if (!id || !library.remove(id)) return "Could not remove that linked character.";
    candidate=library.find(browsing);
    if (candidate<0) candidate=library.active;
    if (fetching && (fetching==id || replacing==id)) discardFetch=true;
    if (reviewTicket && (reviewOld==id || proposed.id==id)) reviewTicket=0;
    if (checkedId==id) checkedId=0;
    for (int i=0;i<jobCount;i++) if (jobs[i].id==id) {
        jobs[i].finished=true; jobs[i].message="Removed";
    }
    if (page==Page::Review && !reviewTicket) page=Page::Picker;
    if (!library.count && page!=Page::Setup) page=Page::Picker;
    redraw=true;
    return nullptr;
}
static bool saveAcceptedSheet(const Sheet &sheet,uint32_t replacing){
    int old=library.find(sheet.id);
    bool changed=old<0 || library.records[old].bookHash!=sheet.bookHash;
    if(!library.save(sheet,replacing))return false;
    if(changed && sheet.bookHash){
        RollJsonMemory memory;
        JsonDocument book(&memory);
        if(readMoveBook(sheet.id,sheet.bookBank,sheet.bookHash,book))reconcilePlayState(sheet.id,book);
    }
    return true;
}
const char *validateLocalFile(JsonObjectConst file) {
    RollJsonMemory memory;
    JsonDocument book(&memory);
    Sheet sheet{};
    return localchar::convert(file,1,sheet,book);
}

const char *localFile(uint32_t id, JsonDocument &response) {
    int i=library.find(id);
    if (i<0 || !localchar::owns(library.records[i])) return "Choose a local character";
    const auto &s=library.records[i];
    RollJsonMemory memory;
    JsonDocument book(&memory);
    if (!readMoveBook(id,s.bookBank,s.bookHash,book) || !book["local"].is<JsonObject>())
        return "Could not read saved character";
    response["file"]=book["local"];
    response["revision"]=s.bookHash;
    return response.overflowed() ? "Could not read saved character" : nullptr;
}

const char *saveLocalFile(uint32_t id, uint32_t revision, JsonObjectConst file, JsonDocument &response) {
    if (ota::busy() || fetching || reviewTicket) return "Finish the current operation first";
    if (id < 0x80000000u) return "Invalid local character ID";
    const int i=library.find(id);
    if (i>=0 && !localchar::owns(library.records[i])) return "Character ID already in use";
    if (i<0 && (revision || library.count>=Library::capacity))
        return revision ? "Character no longer stored" : "Character library full";
    RollJsonMemory memory;
    JsonDocument book(&memory);
    Sheet next{};
    if (auto error=localchar::convert(file,id,next,book)) return error;
    const size_t size=measureMsgPack(book);
    std::unique_ptr<uint8_t, decltype(&free)> data(static_cast<uint8_t *>(ps_malloc(size)),free);
    if (!size || !data || serializeMsgPack(book,data.get(),size)!=size) return "Could not prepare character";
    uint32_t hash=2166136261u;
    for (size_t j=0;j<size;++j) hash=(hash^data.get()[j])*16777619u;
    next.bookHash=hash?hash:1;
    if (i>=0 && revision!=library.records[i].bookHash && next.bookHash!=library.records[i].bookHash)
        return "Character changed. Reopen it before saving";
    if (i<0 || library.records[i].bookHash!=next.bookHash) {
        next.bookBank=i>=0 && !library.records[i].bookBank;
        book.clear();
        if (!writeMoveBook(id,next.bookBank,data.get(),size) || !readMoveBook(id,next.bookBank,next.bookHash,book) ||
            !library.save(next)) return "Could not store character";
        if (i>=0 && library.active==i && page!=Page::Picker && page!=Page::Setup) page=Page::Sheet;
        redraw=true;
    }
    response["id"]=id; response["revision"]=next.bookHash;
    return nullptr;
}

const char *decideReview(uint32_t ticket,bool apply) {
    if (!ticket || ticket!=reviewTicket) return "Review expired. Reload the current update.";
    if (apply && !saveAcceptedSheet(proposed,reviewOld)) return "Could not save; the current sheet is still available.";
    noticeId=apply ? proposed.id : reviewOld;
    notice=apply ? "Update applied" : "Kept current sheet";
    for (int i=0;i<jobCount;i++) if (jobs[i].id==proposed.id) {
        jobs[i].finished=true; jobs[i].message=notice;
    }
    reviewTicket=0;
    if(page==Page::Review)page=apply?Page::Sheet:reviewReturn;
    else if(apply && ((page==Page::Pack && packui::owner()==reviewOld) || (page==Page::Play && play::owner()==reviewOld) || (page==Page::Book && bookui::owner()==reviewOld)))page=Page::Sheet;
    if (apply) pulse();
    redraw=true;
    return nullptr;
}
const char *queueLinks(const String &input) {
    if (!beyondEnabled) return "Link import unavailable";
    if (!input.length() || input.length() > 3000) return "Paste up to 12 links, one per line.";
    uint32_t batch[Library::capacity];
    int count = 0;
    for (int at = 0; at < int(input.length());) {
        int end = input.indexOf('\n', at);
        if (end < 0) end = input.length();
        String line = input.substring(at, end);
        line.trim();
        at = end + 1;
        if (!line.length()) continue;
        uint32_t id = characterLinkId(line);
        if (!id) return "Check the links. Use a D&D Beyond character URL on each line.";
        bool duplicate = false;
        for (int i = 0; i < count; i++) if (batch[i] == id) duplicate = true;
        for (int i = 0; i < jobCount; i++) if (!jobs[i].finished && jobs[i].id == id) duplicate = true;
        if (duplicate) continue;
        if (count == Library::capacity) return "Too many links in one request.";
        batch[count++] = id;
    }
    int pending = 0;
    for (int i = 0; i < jobCount; i++) if (!jobs[i].finished) pending++;
    if (pending + count > Library::capacity) return "Wait for the current imports to finish.";
    if (!count) return nullptr;
    int keep = 0;
    for (int i = 0; i < jobCount; i++) if (!jobs[i].finished) jobs[keep++] = jobs[i];
    jobCount = keep;
    for (int i = 0; i < count; i++) jobs[jobCount++] = {batch[i], false, "Queued"};
    return nullptr;
}
static void runQueue() {
    if (ota::busy() || fetching || reviewTicket || !WiFi.isConnected()) return;
    for (int i = 0; i < jobCount; ++i) {
        auto &job = jobs[i];
        if (job.finished) continue;
        const char *error = importLink(job.id);
        job.finished = error != nullptr;
        job.message = error ? error : "Fetching from D&D Beyond";
        break;
    }
}
String libraryStatus() {
    JsonDocument doc;
    networkStatus(doc);
    String net=doc["networkMessage"]|"";
    if(net.startsWith("Connecting to "))doc["networkMessage"]=String(ui::tr("Connecting to"))+" "+net.substring(14);
    else doc["networkMessage"]=String(ui::tr(net.c_str()));
    doc["language"]=ui::code();
    doc["pickerArt"]=library.pickerArt();
    doc["artworkRevision"]=artworkRevision;
    doc["localFiles"]=1; doc["beyond"]=beyondEnabled;
    if (reviewTicket) {
        auto review=doc["review"].to<JsonObject>();
        review["ticket"]=reviewTicket;
        const auto &old=library.records[library.find(reviewOld)];
        int row=changedRoll(old,proposed);
        review["before"]=String(old.name)+" / "+reviewDetail(old,row);
        review["after"]=String(proposed.name)+" / "+reviewDetail(proposed,row);
        review["revision"]=proposed.tag.revision;
    }
    auto entries = doc["library"].to<JsonArray>();
    for (int i = 0; i < library.count; i++) {
        auto row = entries.add<JsonArray>();
        row.add(library.records[i].name);
        row.add(library.records[i].classes);
        row.add(library.records[i].id);
        row.add(bool(library.records[i].avatar[0]));
        uint32_t source=iconSource(library.records[i].avatar);
        row.add(hasBackground(library.records[i].id));
        row.add(iconCurrent(library.records[i].id,source));
        row.add(source);
        row.add(hasCustomPortrait(library.records[i].id));
        row.add(localchar::owns(library.records[i]));
    }
    auto pending = doc["jobs"].to<JsonArray>();
    for (int i = 0; i < jobCount; i++) {
        auto row = pending.add<JsonArray>();
        row.add(String(jobs[i].id));
        row.add(ui::tr(jobs[i].message.c_str()));
        row.add(jobs[i].finished);
    }
    String response;
    serializeJson(doc, response);
    return response;
}
static void syncCurrent() {
    uint32_t id = library.records[library.active].id;
    if (!id) { pick(); return; }
    if (reviewTicket && reviewOld==id) { openReview(); redraw=true; return; }
    if (!beyondEnabled || localchar::owns(library.records[library.active])) return;
    const char *error = importLink(id);
    if (error) { noticeId = id; notice = error; redraw = true; }
}
static bool pendingHostSave(){
    return page==Page::Sheet && puckHost::transportActive() && puckHost::savePhase()==1;
}
static void rollHostSave(){
    const auto &sheet=library.records[library.active];int bonus;
    if(checks::Prepared(sheet.rolls,sheet.level,checks::saves+1).modifier(bonus) &&
       puckHost::recordRoll(sheet.id,random(1,21),bonus)){pulse();redraw=true;}
}
static void gesture(int x, int y, int dx, int dy) {
    const auto move=dial::classifyGesture(dx,dy);
    if(pendingHostSave()){if(move.tap && partyAction.contains(x,y))rollHostSave();return;}
    if(page==Page::Party){
        uint32_t id=library.records[library.active].id;
        if(hostMenu){
            if(move.returns(x,y)){partyRadio::close();hostMenu=false;page=Page::Sheet;}
            else if(move.tap && hostButton.contains(x,y)){if(partyRadio::view().stage==partyRadio::Stage::HostRequest)partyRadio::declineGuest();else {partyRadio::close();puckHost::stop();hostMenu=false;}}
            else if(move.tap && partyAction.contains(x,y)){
                if(partyRadio::view().stage==partyRadio::Stage::HostRequest)partyRadio::approveGuest();
                else if(partyRadio::view().stage==partyRadio::Stage::Closed)
                    partyRadio::invite(library.records[library.active].name,party::founderName(id));
            }
            redraw=true;return;
        }
        if(!findingTable && !tableOpen && move.tap && hostButton.contains(x,y) && !puckHost::following() && party::founderName(id)){
            if(!setupActive && (puckHost::active() || puckHost::start(id,party::founderName(id)))){
                guestTable::cancel();hostMenu=true;partyRadio::invite(library.records[library.active].name,party::founderName(id));
            }
            redraw=true;return;
        }
        if(findingTable){
            if(move.returns(x,y)){partyRadio::close();if(handingOff)guestTable::cancel();findingTable=handingOff=false;}
            else if(move.tap && partyAction.contains(x,y)){if(!partyRadio::choose())partyRadio::confirm();}
            redraw=true;return;
        }
        if(!tableOpen && move.tap && findTable.contains(x,y)){
            if(partyRadio::find(id,library.records[library.active].name)){
                findingTable=true;handingOff=false;searchDeadline=millis()+90000;
            }
            redraw=true;return;
        }
        if(tableOpen){
            using partyRadio::Stage;
            const auto v=partyRadio::view();
            if(move.returns(x,y)){partyRadio::close();tableOpen=false;}
            else if(move.tap && v.stage==Stage::ApproveDM){
                if(tableLeft.contains(x,y))partyRadio::vote(false);
                if(tableRight.contains(x,y))partyRadio::vote(true);
            }else if(move.tap && partyAction.contains(x,y)){
                if(v.dm && v.stage==Stage::Ready)partyRadio::request();
                if(!v.dm && v.stage==Stage::Save){
                    const auto &s=library.records[library.active];int bonus;
                    if(checks::Prepared(s.rolls,s.level,checks::saves+1).modifier(bonus))
                        partyRadio::roll(random(1,21),bonus);
                }
            }
            redraw=true;return;
        }
        if(move.tap && party::name(id) && (tablePlayer.contains(x,y)||tableDM.contains(x,y))){
            bool dm=tableDM.contains(x,y);privateAdjustment=0;
            partyRadio::open(dm,dm?"Mira":library.records[library.active].name);
            tableOpen=true;redraw=true;return;
        }
        if(move.returns(x,y))page=Page::Sheet;
        else if(move.tap && partyAction.contains(x,y)){
            bool ok=party::name(id)?party::leave(id):party::found(id,partySuggestion);
            if(ok){page=Page::Sheet;sheetPair=0;}else partyError=ui::tr("Could not change party");
        }
        redraw=true;return;
    }
    if(page==Page::Boot){if(move.tap){page=library.hasSelection?Page::Sheet:Page::Picker;redraw=true;}return;}
    if (page == Page::Firmware) {
        const auto stage = ota::view().stage;
        if (stage == ota::Stage::Installing || stage == ota::Stage::Restarting) return;
        const bool tap=move.tap;
        if (move.returns(x,y)) {
            if(stage==ota::Stage::Available || stage==ota::Stage::RestorePreview)ota::cancelPreview();
            else page=Page::Device;
        } else if (tap && stage != ota::Stage::Available && stage != ota::Stage::RestorePreview &&
                   dial::Capsule{180,190,218,44}.contains(x,y)) {
            ota::previewRestore();
        } else if (tap && dial::Capsule{180,249,192,46}.contains(x,y)) {
            const bool sheetBusy = fetching || setupActive || reviewTicket;
            if (stage == ota::Stage::RestorePreview) ota::restore(sheetBusy);
            else ota::start(stage == ota::Stage::Available, sheetBusy);
        }
        redraw = true;
        return;
    }
    if(page==Page::Health || page==Page::Pack){
        auto event=(page==Page::Pack?packui::touch:healthui::touch)(library.records[library.active],x,y,dx,dy);
        if(event==bookui::Event::Refresh)syncCurrent();
        if(event==bookui::Event::Back)page=page==Page::Health?healthReturn:Page::Sheet;
        if(event!=bookui::Event::None)redraw=true;return;
    }
    if(page==Page::Resources){
        auto event=resources::touch(library.records[library.active],x,y,dx,dy);
        if(event==bookui::Event::Back)page=Page::Sheet;
        if(event==bookui::Event::Refresh)syncCurrent();
        if(event!=bookui::Event::None)redraw=true;return;
    }
    if(page==Page::Book){
        auto event=bookui::touch(library.records[library.active],x,y,dx,dy);
        if(event==bookui::Event::Back)page=Page::Sheet;
        if(event==bookui::Event::Roll)page=Page::Play;
        if(event==bookui::Event::Health){healthReturn=Page::Book;healthui::open(library.records[library.active],false);page=Page::Health;}
        if(event==bookui::Event::Refresh){
            if(reviewTicket)syncCurrent();
            else{const char *error=beginFetch(bookui::owner(),0,true);if(error){noticeId=bookui::owner();notice=error;}}
        }
        if(event!=bookui::Event::None)redraw=true;
        return;
    }
    if (page==Page::Play){
        auto event=play::touch(library.records[library.active],x,y,dx,dy);
        if(event==play::Event::Back)page=play::fromMove()?Page::Book:Page::Sheet;
        if(event==play::Event::Refresh)syncCurrent();
        if(event!=play::Event::None)redraw=true;
        return;
    }
    if (move.pageStep) {
        if(page==Page::Picker)browse(move.pageStep);
        else if(page==Page::Setup){showPageCode=move.pageStep>0;redraw=true;}
        else if(page==Page::Sheet){shiftPair(move.pageStep);redraw=true;}
        return;
    }
    if (move.back) {
        if(page==Page::Sheet || page==Page::Setup)pick();
        else if(page==Page::Language){page=Page::Device;redraw=true;}
        else if(page==Page::Device){page=statusReturn;redraw=true;}
        else if(page==Page::Review)decideReview(reviewTicket,false);
        return;
    }
    if (!move.tap) return;
    if(page==Page::Language){
        if(dial::inReturn(x,y)){page=Page::Device;redraw=true;return;}
        const char *codes[]={"en","it","es"};
        for(int i=0;i<3;i++)if(dial::Capsule{180,110+57*i,190,46}.contains(x,y)){
            if(setDisplayLanguage(codes[i]))pulse();
            break;
        }
        return;
    }
    if (page==Page::Device) {
        if (dimmer.contains(x,y)) adjustLight(-1);
        else if (brighter.contains(x,y)) adjustLight(1);
        else if (wifiSwitch.contains(x,y)) {
            if (!fetching && !ota::busy() && !puckHost::transportActive()) {
                wifiNotice=setNetworkEnabled(!networkEnabled());
                if (!wifiNotice) pulse();
                redraw=true;
            }
        } else if(dial::Capsule{112,253,120,44}.contains(x,y)){page=Page::Language;redraw=true;}
        else if(dial::Capsule{248,253,120,44}.contains(x,y)){page=Page::Firmware;redraw=true;}
        else if (dial::inReturn(x,y)) {page=statusReturn;redraw=true;} }
    else if ((page==Page::Picker || page==Page::Sheet) && dial::inRim(x,y,Rim::Top)) {statusReturn=page;page=Page::Device;redraw=true;}
    else if (page == Page::Review) {
        if (dial::Capsule{180,259,174,44}.contains(x,y)) decideReview(reviewTicket,true);
        else if (dial::inReturn(x,y)) decideReview(reviewTicket,false);
    } else if (page == Page::Setup) {
        if (dial::inReturn(x,y)) pick();
        else if (x>=79 && x<281 && y>=61 && y<263) { showPageCode = !showPageCode; redraw = true; }
    } else if (page == Page::Picker) {
        if (dial::inRim(x,y,Rim::Bottom)) {
            if (!networkEnabled()) {statusReturn=Page::Picker;page=Page::Device;redraw=true;}
            else if (setupOpen()) { phoneJoined = showPageCode = false; page = Page::Setup; redraw = true; }
        } else if (library.count && dial::inHub(x,y)) openSheet(candidate);
    } else if (page==Page::Sheet && dial::inRim(x,y,Rim::Bottom)) syncCurrent();
    else if(page==Page::Sheet && (play::hitsLandmark(x,y,false) || play::hitsLandmark(x,y,true))){
        auto &sheet=library.records[library.active];bool right=play::hitsLandmark(x,y,true);
        if(sheetPair==5){if(!right){page=Page::Party;partyError="";redraw=true;}return;}
        if(sheetPair==4){packui::open(sheet,right);page=Page::Pack;}
        else if(sheetPair==3){healthReturn=Page::Sheet;healthui::open(sheet,right);page=Page::Health;}
        else if(sheetPair==2){resources::open(sheet.id,right);page=Page::Resources;}
        else if(sheetPair==1){bookui::open(sheet,right);page=Page::Book;}
        else {play::open(sheet.id,right);page=Page::Play;}
        redraw=true;
        if((sheetPair?!casting::playable(sheet.bookVersion):!sheet.rolls.version) && !fetching && WiFi.isConnected())syncCurrent();
    } else if (page==Page::Sheet && sheetDice.contains(x,y)){
        play::openTray(library.records[library.active].id);page=Page::Play;redraw=true;
    }
}
static void turnWheel(int turns) {
    if (!turns || wakeOnly(millis())) return;
    if(pendingHostSave()){rollHostSave();return;}
    if (page==Page::Device) adjustLight(turns);
    if(turns && page==Page::Play && play::wheel(library.records[library.active],turns,millis()))redraw=true;
    if (turns && page == Page::Picker) browse(turns);
    if(turns && page==Page::Party && tableOpen){
        auto v=partyRadio::view();
        if(v.dm && v.stage==partyRadio::Stage::Ready)privateAdjustment=std::clamp(privateAdjustment+turns,-20,20);
        redraw=true;return;
    }
    if(turns && page==Page::Party){partySuggestion=((partySuggestion+turns)%3+3)%3;redraw=true;return;}
    if(turns && page==Page::Sheet){shiftPair(turns);redraw=true;}
    if(turns && page==Page::Pack && packui::turn(library.records[library.active],turns))redraw=true;
    if(turns && page==Page::Health && healthui::turn(library.records[library.active],turns))redraw=true;
    if(turns && page==Page::Resources && resources::turn(turns))redraw=true;
    if(turns && page==Page::Book && bookui::turn(turns))redraw=true;
    if (turns) Serial.printf("WHEEL %+d\n", turns);
}
// A timed USB contact runs through the same touch sampler as the glass.
static uint32_t testContactStart,testContactDuration;
static uint16_t testX,testY;
static void pollInput() {
    turnWheel(wheelMovement());
    static int startX, startY, endX, endY;
    static bool down;
    static Page contactPage;
    static int furthestX,furthestY;
    static play::DieHold hold;
    static bool leftDie;
    static uint32_t lastSeen;
    uint16_t x, y;
    bool touching=finger(x,y);
    uint32_t now=millis();
    if(testContactDuration && now-testContactStart>=testContactDuration)testContactDuration=0;
    if(!touching && testContactDuration){x=testX;y=testY;touching=true;}
    if (touching) {
        if (wakeOnly(now)) {down=false;return;}
        int die=page==Page::Play?play::trayDieAt(x,y):-1;
        if (!down) {
            startX=x;startY=y;down=true;leftDie=false;
            contactPage=page;furthestX=furthestY=0;
            hold.begin(die,now);
        }
        endX=x;endY=y;lastSeen=now;
        int dx=endX-startX,dy=endY-startY;
        if(dx*dx+dy*dy>furthestX*furthestX+furthestY*furthestY){furthestX=dx;furthestY=dy;}
        if(hold.die>=0 && (die!=hold.die || !dial::classifyGesture(furthestX,furthestY).tap)){
            leftDie=true;hold.die=-1;
        }
        if(contactPage==page && hold.due(die,now) && play::removeDie(die))redraw=true;
    } else if (down && now-lastSeen > (contactPage==Page::Sheet ? 75u : 45u)) {
        down=false;
        Serial.printf("TOUCH %d,%d -> %d,%d\n",startX,startY,endX,endY);
        const auto move=dial::classifyGesture(furthestX,furthestY);
        if(contactPage==page && !hold.consumed && (!leftDie || !move.tap))
            gesture(startX,startY,furthestX,furthestY);
    }
}
static void status() {
    partyRadio::describe();
    Serial.printf("VOTE proposal=%u state=%u yes=%u eligible=%u\n",puckHost::proposalId(),puckHost::ballotState(),puckHost::approvals(),puckHost::eligible());
    Serial.printf("PARTYLINK venue=%u station=%s mode=%d\n",puckHost::venueEnabled(),WiFi.localIP().toString().c_str(),int(WiFi.getMode()));
    Serial.printf("SUCCESSION follower=%u leader=%u turn=%u actor=%u\n",puckHost::following(),puckHost::successor(),puckHost::turn(),puckHost::actor());
    Serial.printf("TABLE players=%u request=%u save=%u\n",puckHost::players(),puckHost::requestId(),puckHost::savePhase());
    Serial.printf("HOST active=%d stations=%u receipts=%u mode=%d\n",puckHost::active(),puckHost::transportActive()?WiFi.softAPgetStationNum():0,puckHost::receipts(),int(WiFi.getMode()));
    Serial.printf("GUEST phase=%d find=%d handoff=%d\n",int(guestTable::phase()),findingTable,handingOff);
    boardStatus();
    Serial.printf("BACKLIGHT set=%u output=%u dimmed=%d saved=%u duty=%u\n",
                  light.level*20,light.percent(),light.dimmed,savedLight*20,display_pwm_duty());
    ota::describe();
    Serial.printf("STATE page=%d candidate=%s active=%s count=%d wifi=%d refreshing=%u pickerArt=%s language=%s\n",
                  int(page), library.records[candidate].name, library.records[library.active].name,
                  library.count, WiFi.isConnected(), fetching,library.pickerArt(),ui::code());
    if(library.count)Serial.printf("CACHE schema=%u notice=%s\n",library.records[library.active].bookVersion,notice.c_str());
    JsonDocument net;
    networkStatus(net);
    Serial.printf("NETWORKS saved=%u nearby=%u scanning=%d phoneJoined=%d review=%d\n",
                  unsigned(net["saved"].size()),unsigned(net["nearby"].size()),net["scanning"].as<bool>(),
                  setupActive && WiFi.softAPgetStationNum()>0,reviewTicket!=0);
}
extern "C" void display_capture(lv_color_t *);
static void command(const String &cmd) {
    if (cmd.startsWith("DIALCFG ")) usbSetupRequest(cmd.c_str()+8);
    else if(cmd=="PARTY VENUE")Serial.println(puckHost::enableVenue()?"Party venue enabled":"Party venue unavailable");
    else if (cmd == "STATUS") {status();if(page==Page::Play)play::describe(library.records[library.active]);if(page==Page::Book)bookui::describe();if(page==Page::Resources)resources::describe(library.records[library.active]);}
    else if(cmd.startsWith("GESTURE ")){
        int x,y,dx,dy;
        if(sscanf(cmd.c_str(),"GESTURE %d %d %d %d",&x,&y,&dx,&dy)==4 && x>=0 && x<360 && y>=0 && y<360 && !wakeOnly(millis()))gesture(x,y,dx,dy);
    } else if(cmd.startsWith("TURN "))turnWheel(cmd.substring(5).toInt());
    else if(cmd.startsWith("HOLD ") && page==Page::Play){
        int x,y,ms=600;
        if(sscanf(cmd.c_str(),"HOLD %d %d %d",&x,&y,&ms)>=2 && play::trayDieAt(x,y)>=0 && ms>0 && ms<=10000){
            testX=x;testY=y;testContactStart=millis();testContactDuration=ms;
        }
    }
    else if (cmd.startsWith("PICKERART ")) Serial.println(setPickerArt(cmd.substring(10))?"Picker appearance saved":"Invalid picker appearance");
    else if (cmd == "SCAN") scanNetworks();
    else if (cmd.startsWith("ART ")) {
        unsigned id=0,length=0,source=0;
        char kind[12]{};
        if (sscanf(cmd.c_str(),"ART %u %11s %u %u",&id,kind,&length,&source)!=4) {
            Serial.println("ART invalid");return;
        }
        auto *sheet=getSheet(id);
        bool avatar=strcmp(kind,"icon")==0;
        if (!sheet || (!avatar && strcmp(kind,"background")!=0) ||
            !length || length>(avatar?iconLimit:backgroundLimit) ||
            (avatar && (!source || iconSource(sheet->avatar)!=source))) {
            Serial.println("ART invalid target or source");return;
        }
        auto *bytes=static_cast<uint8_t *>(ps_malloc(length));
        if (!bytes) {Serial.println("ART no memory");return;}
        Serial.println("ART ready");
        size_t used=0;
        uint32_t start=millis();
        while (used<length && millis()-start<8000) {
            int available=Serial.available();
            if (available>0) used+=Serial.read(bytes+used,std::min(size_t(available),size_t(length)-used));
            else delay(1);
        }
        bool ok=used==length && saveArtwork(id,avatar?ArtLayer::Icon:ArtLayer::Background,bytes,used,source);
        free(bytes);
        Serial.println(ok?"ART saved":"ART failed");
        if (ok) artworkChanged();
    }
    else if(cmd=="BOOTPREVIEW"){page=Page::Boot;bootStart=millis();redraw=true;}
    else if (cmd == "CAPTURE") {
        if(redraw)render();
        constexpr size_t bytes = 360*360*sizeof(lv_color_t);
        auto *pixels = static_cast<lv_color_t *>(ps_malloc(bytes));
        if (!pixels) { Serial.println("CAPTURE no memory"); return; }
        display_capture(pixels);
        Serial.println("RGB565 360 360");
        auto *src = reinterpret_cast<uint8_t *>(pixels);
        size_t sent = 0;
        uint32_t started = millis();
        while (sent < bytes && millis()-started < 8000) {
            sent += Serial.write(src+sent, std::min(size_t(1024), bytes-sent));
            delay(1);
        }
        free(pixels);
    }
    else if (cmd == "LIST") {
        for (int i=0; i<library.count; ++i) {
            const auto &s = library.records[i];
            Serial.printf("SHEET %u %s | %s | %u icon=%d background=%d\n", s.id, s.name, s.classes, s.synced,
                          iconCurrent(s.id,iconSource(s.avatar)),hasBackground(s.id));
        }
    } else if (cmd == "PICK") pick();
    else if (cmd.startsWith("ADD ")) {
        const char *error=queueLinks(cmd.substring(4));
        Serial.println(error?error:"Link queued");
    }
    else if (cmd == "HAPTIC") Serial.printf("HAPTIC acknowledged=%d\n", pulse());
    else if (cmd.startsWith("OPEN ")) {
        String value = cmd.substring(5);
        int index = library.find(strtoul(value.c_str(), nullptr, 10));
        if (index >= 0) openSheet(index);
    } else if (cmd == "REFRESH") {
        syncCurrent();
        if (!fetching) Serial.printf("REFRESH %s\n", notice.c_str());
    }
}
void appBegin() {
    ui::loadLanguage();
    light.level=savedLight=ui::loadBrightness();
    bootStart = millis();
    light.lastInput=bootStart;
    render();
    display_present_boot(light.percent());
    library.begin();
    candidate = library.active;
    wifiBegin();
    if(QUESTWHEEL_PARTY_PREVIEW && library.count)puckHost::resume(library.records[library.active].id);
    bootStart = millis();
    status();
}
void appLoop() {
    uint32_t character=library.count?library.records[library.active].id:0;
    if(puckHost::transportActive())puckHost::tick();else if(QUESTWHEEL_PARTY_PREVIEW)guestTable::tick(character);
    partyRadio::pollVotes();
    static unsigned lastYes;
    if(lastYes!=puckHost::approvals()){lastYes=puckHost::approvals();if(hostMenu)redraw=true;}
    if(drawnHostSave!=puckHost::savePhase()){drawnHostSave=puckHost::savePhase();redraw=true;}
    if(hostMenu && page==Page::Party && drawnStage!=partyRadio::view().stage)redraw=true;
    if(findingTable){
        const auto stage=partyRadio::view().stage;
        if(page!=Page::Party || int32_t(millis()-searchDeadline)>=0){
            partyRadio::close();if(handingOff)guestTable::cancel();findingTable=handingOff=false;redraw=true;
        }else if(!handingOff && stage==partyRadio::Stage::Granted){
            guestTable::Ticket t{};
            if(partyRadio::ticket(t) && t.character==character){
                partyRadio::close();guestTable::join(t);handingOff=true;redraw=true;
            }
        }else if(handingOff && guestTable::phase()==guestTable::Phase::Online){
            findingTable=handingOff=false;page=Page::Sheet;sheetPair=0;redraw=true;
        }else if(stage!=drawnStage || drawnGuest!=guestTable::phase())redraw=true;
    }
    if(tableOpen && page==Page::Party && drawnStage!=partyRadio::view().stage)redraw=true;
    static uint32_t previous = millis();
    uint32_t now = millis();
    static uint32_t powerSample;
    bool sampleDue=now-powerSample>=5000;
    if (sampleDue) {
        String old=powerSummary();
        bool hadUsb=usbHostPresent();
        samplePower();
        powerSample=now;
        if (powerSummary()!=old || hadUsb!=usbHostPresent()) redraw=true;
        if (batteryLabel) lv_label_set_text(batteryLabel,batteryDetail().c_str());
    }
    lv_tick_inc(now - previous);
    previous = now;
    if (page == Page::Boot) {
        uint32_t elapsed = now - bootStart;
        if (elapsed >= boot::duration) { page = library.hasSelection ? Page::Sheet : Page::Picker; redraw = true; }
        else boot::tick(elapsed);
    }
    pollInput();
    updateLight(millis());
    setupPoll();
    if (page == Page::Setup && !setupActive) pick();
    if (page == Page::Setup && (WiFi.softAPgetStationNum() > 0) != phoneJoined) {
        phoneJoined = WiFi.softAPgetStationNum() > 0;
        showPageCode = phoneJoined;
        redraw = true;
        Serial.printf("PAIR phoneJoined=%d\n", phoneJoined);
    }
    if (fetching && sampleDue && page==Page::Sheet && library.records[library.active].id==fetching) redraw=true;
    bool online=WiFi.isConnected();
    if (online!=wasOnline || (online && sampleDue)) {
        String name=online?displayNetworkName(WiFi.SSID()):String();
        if (online && name.isEmpty()) name="Connected";
        if (online!=wasOnline || name!=networkName) redraw=true;
        if (online!=wasOnline) Serial.printf("WIFI connected=%d\n",online);
        wasOnline=online;
        networkName=name;
    }
    RefreshResult result{};
    if (takeRefresh(result)) {
        fetching = 0;
        int old = library.find(replacing ? replacing : result.sheet.id);
        if(!discardFetch && !result.error[0] && !result.notModified){
            bool sameId=old>=0 && library.records[old].id==result.sheet.id;
            bool bank=sameId && library.records[old].bookBank;
            if(!sameId || result.sheet.bookHash!=library.records[old].bookHash || repairBook){
                bank=!bank;
                if(!writeMoveBook(result.sheet.id,bank,result.book,result.bookSize))strlcpy(result.error,"Could not store spellbook",sizeof(result.error));
            }
            result.sheet.bookBank=bank;
        }
        free(result.book);
        bool saved = false;
        noticeId = replacing ? replacing : result.sheet.id;
        if (discardFetch) notice = "Import cancelled";
        else if (result.error[0]) notice = result.error;
        else if(old>=0 && !result.notModified && library.records[old].rolls.version && !result.sheet.rolls.version)
            notice="Roll data missing; kept cached sheet";
        else {
            checkedId = result.sheet.id;
            checkedAt = millis();
            if (result.notModified && old >= 0) {
                result.sheet = library.records[old];
                result.sheet.synced = time(nullptr);
            }
            bool changed = old >= 0 && sheetChanged(library.records[old],result.sheet);
            if (changed) {
                comparePack(library.records[old],result.sheet);
                proposed = result.sheet;
                reviewOld = library.records[old].id;
                reviewTicket = esp_random() | 1u;
                notice = "Update ready to review";
                if ((page==Page::Sheet || page==Page::Play || page==Page::Book || page==Page::Resources || page==Page::Health || page==Page::Pack) && library.active==old) openReview();
            } else {
                saved = saveAcceptedSheet(result.sheet,replacing);
                notice = saved ? (old<0 ? "Character added" : "Up to date") : "Could not save sheet";
            }
        }
        for (int i = 0; i < jobCount; i++) {
            if (!jobs[i].finished && jobs[i].id == result.sheet.id) {
                jobs[i].finished = true;
                jobs[i].message = saved ? String(ui::tr("Saved"))+" "+result.sheet.name : notice;
            }
        }
        Serial.printf("REFRESH id=%u ok=%d %s\n", result.sheet.id,saved,notice.c_str());
        if (saved && library.records[library.active].id == noticeId) pulse();
        replacing=0;
        redraw = true;
    }
    if(page==Page::Health && healthui::tick(millis()))redraw=true;
    if(page==Page::Play && play::tick(millis()))redraw=true;
    if (ota::poll() && (page == Page::Firmware || page == Page::Device)) redraw = true;
    runQueue();
    static String line;
    static bool overflow;
    while (Serial.available()) {
        char c = Serial.read();
        if (c == '\n') {
            if (!overflow) {line.trim();command(line);}
            line="";
            overflow=false;
        } else if (!overflow && (line.length()>=usbLineLimit || !line.concat(c))) overflow=true;
    }
    if (redraw) render();
    lv_timer_handler();
    static bool healthy;
    if (!healthy && page != Page::Boot && display_transfers()) {
        ota::confirmHealthyBoot(!ota::needsBootCheck() || library.readable());
        healthy = true;
    }
}

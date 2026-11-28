#include "../firmware/Companion/library.h"
#include "../firmware/Companion/rim.h"
#include "../firmware/Companion/networks.h"
#include "Preferences.h"
#include "WiFi.h"
#include <cassert>
#include <iostream>

void removePortrait(uint32_t){}
namespace play {void forgetMix(uint32_t){}}
int main(){
    using dial::Rim;
    assert(dial::inRim(180,23,Rim::Top) && dial::inRim(290,70,Rim::Top));
    assert(dial::inRim(180,338,Rim::Bottom) && dial::inRim(70,290,Rim::Bottom));
    assert(!dial::inRim(25,25,Rim::Top) && !dial::inRim(180,310,Rim::Bottom));
    assert(!dial::inRim(62,282,Rim::Bottom) && !dial::inRim(180,23,Rim::Bottom));
    for (int x=0;x<360;x++) for (int y=0;y<360;y++) {
        int regions=dial::inHub(x,y)+dial::inRim(x,y,Rim::Top)+dial::inRim(x,y,Rim::Bottom);
        assert(regions<=1);
    }
    Preferences legacy;
    legacy.begin("dnd-library1");
    Sheet original{42,"Birch","Druid 4",100,4};
    uint32_t id=42;
    legacy.putBytes("ids",&id,sizeof(id));
    legacy.putBytes("active",&id,sizeof(id));
    legacy.putBytes("c42",&original,offsetof(Sheet,tag));
    Library library;library.begin();
    assert(std::string(library.pickerArt())=="both");
    assert(library.setPickerArt("icon") && !library.setPickerArt("bad"));
    assert(library.hasSelection && library.records[library.active].level==4);
    Sheet other{24,"Quill","Rogue 2",110,2};
    assert(library.save(other));
    assert(!library.save(other,42)); // Duplicate replacement.
    Sheet replacement{11,"Vale","Bard 1",112,1};
    Preferences::failKey="catalog3";
    assert(!library.save(replacement,42) && library.find(42)>=0 && library.find(11)<0);
    assert(!library.remove(42) && library.find(42)>=0);
    Preferences::failKey.clear();
    assert(library.save(replacement,42));
    Library reboot;reboot.begin();
    assert(std::string(reboot.pickerArt())=="icon");
    assert(reboot.find(42)<0 && reboot.records[reboot.active].id==11);
    assert(reboot.remove(11) && reboot.remove(24) && !reboot.remove(0));
    Library empty;empty.begin();
    assert(empty.count==0 && empty.active==0); // Removed seed stays removed at boot.
    auto saved=original;
    auto incoming=original;
    strcpy(incoming.tag.revision,"2026-10-02");
    assert(!sheetChanged(saved,incoming)); // Discovering first revision alone needs no review.
    strcpy(saved.tag.revision,"2026-10-01");
    assert(sheetChanged(saved,incoming));
    incoming=saved;strcpy(incoming.classes,"Druid 5");incoming.level=5;
    assert(sheetChanged(saved,incoming) && saved.level==4);

    legacy.begin("dnd-network1");
    legacy.putBytes("ssid","Table",5);legacy.putBytes("pass","test-only",9);
    networksBegin();
    auto poll=[](unsigned ms,bool setup=true){fakeMillis+=ms;networksPoll(setup);};
    auto joined=[&](const char *ssid){WiFi.online=true;WiFi.associated=ssid;poll(1);};
    poll(0,false);
    assert(!legacy.isKey("pass") && WiFi.attempted.empty());
    WiFi.found={{"Table",-72},{"Table",-45},{"Hidden Keep",-51}};
    WiFi.scan=WiFi.found.size();poll(1,false);poll(1,false);poll(400,false);
    assert(WiFi.attempted=="Table" && WiFi.supplied=="test-only");
    joined("Table");
    assert(!connectNetwork("Table","bad",false));
    poll(400);poll(21000);
    assert(!connectNetwork("Table","",true));
    poll(400);
    assert(WiFi.supplied=="test-only"); // A failed join never replaces a working password.
    joined("Table");
    assert(!saveNetwork("Tavern","second-test",false) && WiFi.online && WiFi.SSID()=="Table");
    assert(!connectNetwork("Tavern","",true));
    scanNetworks();poll(400);
    assert(WiFi.attempted=="Tavern" && WiFi.scan!=WIFI_SCAN_RUNNING);
    joined("Tavern");assert(WiFi.scan==WIFI_SCAN_RUNNING);
    WiFi.scan=3;poll(1);
    JsonDocument doc;networkStatus(doc);
    assert(doc["saved"].size()==2 && doc["nearby"].size()==2);
    std::string response;serializeJson(doc,response);
    assert(response.find("second-test")==std::string::npos && response.find("test-only")==std::string::npos);
    // The preferred network is Tavern. A stronger Table AP after the first
    // 20 visible entries must still win. Ignore unsaved networks at any RSSI.
    WiFi.disconnect(false,false);
    WiFi.found={{"Tavern",-60},{"Table",-80}};
    for (int i=0;i<22;i++) WiFi.found.push_back({std::to_string(i),-20});
    WiFi.found.push_back({"Table",-40});
    poll(1,false);assert(WiFi.scan==WIFI_SCAN_RUNNING);
    WiFi.scan=WiFi.found.size();poll(1,false);poll(1,false);poll(400,false);
    assert(WiFi.attempted=="Table");
    poll(21000,false);poll(400,false);
    assert(WiFi.attempted=="Tavern");
    WiFi.online=true;WiFi.associated="Tavern";poll(1,false);
    int scans=WiFi.scans;poll(60000,false);assert(WiFi.scans==scans);

    // Cold boot, two failed scans, then the saved SSID comes back. No setup input.
    WiFi.disconnect(false,false);networksBegin();
    WiFi.failScan=true;poll(0,false);poll(1,false);poll(400,false);
    assert(WiFi.attempted=="Tavern"); // Hidden fallback starts with last explicit selection.
    poll(20000,false);poll(1,false);poll(400,false);
    assert(WiFi.attempted=="Table");
    WiFi.failScan=false;poll(20000,false);
    assert(WiFi.scan==WIFI_SCAN_RUNNING);
    WiFi.scan=0;poll(1,false);poll(1,false);poll(400,false);poll(20000,false);
    assert(WiFi.scan==WIFI_SCAN_RUNNING);
    poll(16000,false); // A driver that stays busy also gets another round.
    poll(1,false);poll(400,false);poll(20000,false);
    assert(WiFi.scan==WIFI_SCAN_RUNNING);
    WiFi.found={{"Table",-45},{"Tavern",-45}};
    WiFi.scan=2;poll(1,false);poll(1,false);poll(400,false);
    assert(WiFi.attempted=="Tavern"); // Tie goes to last explicit selection.
    WiFi.online=true;WiFi.associated="Tavern";poll(1,false);

    Preferences::failKey="radioOn";
    assert(setNetworkEnabled(false) && networkEnabled() && WiFi.radioMode==WIFI_STA);
    Preferences::failKey.clear();
    assert(!setNetworkEnabled(false));
    networksBegin();
    assert(!networkEnabled() && WiFi.radioMode==WIFI_OFF && connectNetwork("Table","",true));
    int joins=WiFi.joins;scans=WiFi.scans;
    scanNetworks();poll(60000,false);poll(60000,true);
    assert(WiFi.joins==joins && WiFi.scans==scans);
    assert(!setNetworkEnabled(true));networksBegin();poll(1,false);
    assert(networkEnabled() && WiFi.scan==WIFI_SCAN_RUNNING);
    WiFi.found={{"Table",-45}};WiFi.scan=1;poll(1,false);poll(1,false);poll(400,false);
    assert(WiFi.attempted=="Table" && WiFi.supplied=="test-only");joined("Table");
    Preferences::failKey="networks2";
    assert(forgetNetwork("Table") && WiFi.online);
    Preferences::failKey.clear();
    assert(!forgetNetwork("Table") && WiFi.online); // Return the acknowledgement before disconnecting.
    poll(450);assert(!WiFi.online && connectNetwork("Table","",true));
    assert(!forgetNetwork("Table")); // Safe to retry a lost acknowledgement.
    assert(!connectNetwork("Tavern","",true));
    poll(400);assert(WiFi.supplied=="second-test");
    std::cout<<"Catalog migration, edits, deletion, failed writes, source diff, saved Wi-Fi, scan, forget and credential redaction passed.\n";
}

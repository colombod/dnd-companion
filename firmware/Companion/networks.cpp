#include "networks.h"
#include <WiFi.h>
#include <Preferences.h>
#include <algorithm>

namespace {
struct Credential { char ssid[33], password[65]; };
struct Store { Credential saved[8]; char preferred[33]; };
Store store{};
Credential trying{};
Preferences nv;
String message;
uint32_t started, queuedAt, lastScan, scanStarted;
bool joining, disconnectPending, scanRequested, scanning;
bool enabled=true, ranked=false, wasOnline=false, wasSetup=false, automaticJoin=false;
int strongest[8];
uint8_t attempted;
unsigned hiddenCursor;
constexpr int unseen=-128;
constexpr uint32_t retryDelay = 15000;
struct Seen { String ssid; int signal; bool locked; };
Seen nearby[20];
int seenCount;

int locate(const String &ssid) {
    for (int i=0;i<8;i++) if (ssid == store.saved[i].ssid) return i;
    return -1;
}
bool save(const Store &next) {
    if (nv.putBytes("networks2", &next, sizeof(next)) != sizeof(next)) return false;
    store = next;
    return true;
}
const char *credential(const String &ssid, const String &pass, bool reuse, Credential &next) {
    if (!ssid.length() || ssid.length()>32 || pass.length()>64) return "Check the network name and password.";
    int i = locate(ssid);
    if (reuse && i<0) return "This network is no longer saved.";
    if (i<0 && locate("")<0) return "Forget a saved network first (8 maximum).";
    strlcpy(next.ssid,ssid.c_str(),sizeof(next.ssid));
    strlcpy(next.password,reuse ? store.saved[i].password : pass.c_str(),sizeof(next.password));
    return nullptr;
}
bool remember(const Credential &entry,bool prefer) {
    int i=locate(entry.ssid);
    if (i<0) i=locate("");
    if (i<0) return false;
    Store next=store;
    next.saved[i]=entry;
    if (prefer || !next.preferred[0]) strlcpy(next.preferred,entry.ssid,sizeof(next.preferred));
    return !memcmp(&next,&store,sizeof(next)) || save(next);
}
bool hasSavedNetwork() {
    for (const auto &entry:store.saved) if (entry.ssid[0]) return true;
    return false;
}
void restartSearch(uint32_t now) {
    ranked=false;
    attempted=0;
    lastScan=now-retryDelay;
}
void clearWork() {
    trying={};
    joining=automaticJoin=disconnectPending=scanRequested=scanning=false;
    seenCount=0;
    wasOnline=wasSetup=false;
    restartSearch(millis());
}
void joinNext(uint32_t now) {
    int best=-1;
    for (int i=0;i<8;++i) {
        if (!store.saved[i].ssid[0] || (attempted & (1u<<i)) || strongest[i]==unseen) continue;
        if (best<0 || strongest[i]>strongest[best] ||
            (strongest[i]==strongest[best] && !strcmp(store.saved[i].ssid,store.preferred))) best=i;
    }
    if (best>=0) attempted |= 1u<<best;
    else {
        // Hidden SSIDs have no measured signal. Probe one per round, rotating
        // through the saved entries so new arrivals still get a fresh scan.
        ranked=false;
        lastScan=now;
        for (unsigned n=0;n<8;++n) {
            unsigned i=hiddenCursor;
            hiddenCursor=(i+1)%8;
            if (store.saved[i].ssid[0] && strongest[i]==unseen) { best=i;break; }
        }
    }
    if (best>=0 && !connectNetwork(store.saved[best].ssid,"",true)) automaticJoin=true;
}
void finishScan(int count) {
    seenCount=0;
    std::fill_n(strongest,8,unseen);
    for (int i=0;i<count && i<256;++i) {
        String name=WiFi.SSID(i);
        if (!name.length()) continue;
        int signal=WiFi.RSSI(i);
        int saved=locate(name);
        if (saved>=0) strongest[saved]=std::max(strongest[saved],signal);
        int j=0;
        while (j<seenCount && nearby[j].ssid!=name) ++j;
        if (j==seenCount) {
            if (seenCount==20) continue;
            ++seenCount;
        } else if (nearby[j].signal>=signal) continue;
        nearby[j]={name,signal,WiFi.encryptionType(i)!=WIFI_AUTH_OPEN};
    }
    WiFi.scanDelete();
    attempted=0;
    ranked=true;
}

}
void networksBegin() {
    store={};
    message="";
    nv.begin("dnd-network1");
    WiFi.persistent(false);
    enabled=nv.getUChar("radioOn",1)!=0;
    WiFi.mode(enabled ? WIFI_STA : WIFI_OFF);
    if (nv.getBytesLength("networks2") == sizeof(store)) nv.getBytes("networks2", &store, sizeof(store));
    else {
        String old = nv.getString("ssid");
        if (old.length()) {
            Store next{};
            strlcpy(next.saved[0].ssid,old.c_str(),sizeof(next.saved[0].ssid));
            strlcpy(next.saved[0].password,nv.getString("pass").c_str(),sizeof(next.saved[0].password));
            strlcpy(next.preferred,old.c_str(),sizeof(next.preferred));
            if (save(next)) { nv.remove("ssid"); nv.remove("pass"); }
        }
    }
    WiFi.setAutoReconnect(false);
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    hiddenCursor=std::max(0,locate(store.preferred));
    clearWork();
    configTime(0,0,"time.cloudflare.com","pool.ntp.org");
}
bool networkEnabled() {return enabled;}
const char *setNetworkEnabled(bool on) {
    if (on==enabled) return nullptr;
    if (!WiFi.mode(on ? WIFI_STA : WIFI_OFF)) return "Could not switch Wi-Fi";
    WiFi.scanDelete();
    clearWork();
    if (nv.putUChar("radioOn",on)!=1) {
        WiFi.mode(enabled ? WIFI_STA : WIFI_OFF);
        return "Could not save network settings.";
    }
    enabled=on;
    message="";
    return nullptr;
}
const char *connectNetwork(const String &ssid, const String &pass, bool reuse) {
    if (!enabled) return "Wi-Fi off";
    Credential next{};
    if (const char *error=credential(ssid,pass,reuse,next)) return error;
    if (trying.ssid[0] && !automaticJoin) return "A connection is in progress.";
    if (WiFi.isConnected() && WiFi.SSID()==ssid && reuse) {
        trying={};
        joining=automaticJoin=false;
        message="Connected";
        return nullptr;
    }
    // An explicit table choice takes priority over a background retry.
    if (trying.ssid[0] && automaticJoin && joining) disconnectPending=true;
    automaticJoin=false;
    trying=next;
    joining=false;
    queuedAt=millis();
    message="Connecting to " + ssid;
    return nullptr;
}
const char *saveNetwork(const String &ssid,const String &pass,bool reuse) {
    Credential next{};
    if (const char *error=credential(ssid,pass,reuse,next)) return error;
    if (ssid==trying.ssid) return "A connection is in progress.";
    if (!remember(next,false)) return "Could not save network settings.";
    message="Network saved";
    return nullptr;
}
const char *forgetNetwork(const String &ssid) {
    int i = locate(ssid);
    if (!ssid.length()) return "Network not found.";
    if (i<0) return nullptr;
    Store next = store;
    next.saved[i] = {};
    if (ssid==next.preferred) next.preferred[0]=0;
    if (!save(next)) return "Could not save network settings.";
    if (ssid==trying.ssid) {
        disconnectPending=joining;
        trying={};
        joining=false;
    }
    if (WiFi.isConnected() && ssid==WiFi.SSID()) disconnectPending=true;
    queuedAt=millis();
    message = "Network forgotten";
    return nullptr;
}
void scanNetworks() {
    if (enabled) scanRequested=true;
}
void networksPoll(bool setupActive) {
    if (!enabled) return;
    const uint32_t now=millis();
    const bool online=WiFi.isConnected();
    if (!wasSetup && setupActive && trying.ssid[0] && automaticJoin && !online) {
        if (joining) WiFi.disconnect(false,false);
        trying={};
        joining=automaticJoin=false;
    }
    if ((wasOnline && !online) || (wasSetup && !setupActive)) restartSearch(now);
    wasOnline=online;
    wasSetup=setupActive;
    // Let the setup POST reach the phone before the shared radio changes channel.
    if (disconnectPending && now-queuedAt>=400) {
        WiFi.disconnect(false,false);
        disconnectPending=false;
        restartSearch(now);
    }
    if (trying.ssid[0] && !scanning && !disconnectPending) {
        if (!joining && now-queuedAt>=400) {
            if (WiFi.isConnected()) WiFi.disconnect(false,false,150);
            WiFi.begin(trying.ssid,trying.password);
            started=now; joining=true;
        } else if (joining && WiFi.isConnected() && WiFi.SSID()==trying.ssid) {
            message=remember(trying,!automaticJoin) ? "Connected" : "Connected; could not save settings";
            trying={}; joining=false;
        } else if (joining && now-started>=20000) {
            WiFi.disconnect(false,false);
            message="Connection failed. Check the password or use another saved network.";
            trying={}; joining=false;
        }
    }
    const bool canSearch=!setupActive && !WiFi.isConnected() && !trying.ssid[0] && !disconnectPending;
    if (canSearch && !scanning && !scanRequested && hasSavedNetwork()) {
        if (ranked) joinNext(now);
        else if (now-lastScan>=retryDelay) scanRequested=true;
    }
    if (scanRequested && !scanning && !trying.ssid[0] && !disconnectPending) {
        scanRequested=false;
        WiFi.scanDelete();
        lastScan=scanStarted=now;
        scanning=WiFi.scanNetworks(true,false,false,110)==WIFI_SCAN_RUNNING;
        if (!scanning) {
            message="Scan failed. Try scanning again.";
            finishScan(0);
        }
    }
    if (!scanning) return;
    int n=WiFi.scanComplete();
    if (n==WIFI_SCAN_RUNNING && now-scanStarted<15000) return;
    scanning=false;
    if (n<0) message="Scan failed. Try scanning again.";
    finishScan(n);
}
void networkStatus(JsonDocument &doc) {
    doc["enabled"]=enabled;
    doc["online"]=WiFi.isConnected();
    doc["network"]=WiFi.isConnected()?WiFi.SSID():"";
    doc["networkMessage"]=message;
    doc["scanning"]=scanning || scanRequested;
    doc["connecting"]=trying.ssid;
    doc["automaticJoin"]=trying.ssid[0] && automaticJoin;
    auto saved=doc["saved"].to<JsonArray>();
    for (const auto &e:store.saved) if (e.ssid[0]) saved.add(e.ssid);
    auto found=doc["nearby"].to<JsonArray>();
    for (int i=0;i<seenCount;i++) {
        auto row=found.add<JsonArray>();
        row.add(nearby[i].ssid); row.add(nearby[i].signal); row.add(nearby[i].locked);
    }
}

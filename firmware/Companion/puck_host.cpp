#include "puck_host.h"
#include "networks.h"
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_random.h>
#include <psa/crypto.h>

namespace puckHost {
namespace {
struct Member { uint32_t id; uint8_t secret[32]; };
struct Profile {
    uint32_t founder;
    uint8_t group[8];
    char password[25];
    char name[17];
    Member seats[7];
};
Profile profile{};
enum SavePhase : uint8_t { None, AwaitRoll, Rolled, Delivered };
struct Encounter {
    uint8_t group[8];
    Member dm;
    uint32_t request;
    SavePhase phase;
    uint8_t face;
    int8_t bonus;
};
Encounter encounter{};
bool commit(const Encounter &next){
    Preferences p;
    if(!p.begin("qw-host",false) || p.putBytes("session1",&next,sizeof(next))!=sizeof(next))return false;
    encounter=next;return true;
}
WiFiUDP udp;
bool running=false;
unsigned accepted=0;
char network[24];
constexpr uint16_t port=45871;
bool save(const Profile &p){
    Preferences store;
    return store.begin("qw-host",false) && store.putBytes("table",&p,sizeof(p))==sizeof(p);
}
bool read(){
    Preferences store;
    return store.begin("qw-host",true) && store.getBytesLength("table")==sizeof(profile) &&
           store.getBytes("table",&profile,sizeof(profile))==sizeof(profile);
}
bool launch(){
    encounter={};
    Preferences store;
    if(store.begin("qw-host",true) && store.getBytesLength("session1")==sizeof(encounter))
        store.getBytes("session1",&encounter,sizeof(encounter));
    if(memcmp(encounter.group,profile.group,8))encounter={};
    snprintf(network,sizeof(network),"Questwheel-%02X%02X%02X%02X",profile.group[0],profile.group[1],profile.group[2],profile.group[3]);
    IPAddress ip(192,168,48,1);
    WiFi.persistent(false);
    running=WiFi.mode(WIFI_AP) && WiFi.softAPConfig(ip,ip,IPAddress(255,255,255,0)) &&
            WiFi.softAP(network,profile.password,6,0,7) && udp.begin(port);
    if(!running) WiFi.mode(networkEnabled()?WIFI_STA:WIFI_OFF);
    return running;
}
}
bool start(uint32_t founder,const char *name){
    if(!founder || !name || !*name)return false;
    if(!read() || profile.founder!=founder || strcmp(profile.name,name)){
        profile={};profile.founder=founder;strlcpy(profile.name,name,sizeof(profile.name));
        esp_fill_random(profile.group,sizeof(profile.group));
        uint8_t raw[12];esp_fill_random(raw,sizeof(raw));
        for(size_t i=0;i<sizeof(raw);i++)snprintf(profile.password+i*2,3,"%02x",raw[i]);
        if(!save(profile))return false;
    }
    if(!launch())return false;
    Preferences p;
    if(p.begin("qw-host",false) && p.putBool("enabled",true))return true;
    stop();return false;
}
bool resume(uint32_t founder){
    Preferences p;
    return p.begin("qw-host",true) && p.getBool("enabled") && read() && profile.founder==founder && launch();
}
void stop(){
    Preferences p;if(p.begin("qw-host",false))p.putBool("enabled",false);
    udp.stop();running=false;WiFi.mode(networkEnabled()?WIFI_STA:WIFI_OFF);
}
bool active(){return running;}
unsigned receipts(){return accepted;}
const uint8_t *group(){return profile.group;}
const char *password(){return profile.password;}
const char *ssid(){return network;}
bool admit(uint32_t id,const uint8_t *secret){
    if(!running || !id || encounter.dm.id)return false;
    Profile next=profile;
    for(auto &s:next.seats){
        if(s.id==id)return memcmp(s.secret,secret,32)==0;
        if(!s.id){s.id=id;memcpy(s.secret,secret,32);if(!save(next))return false;profile=next;return true;}
    }
    return false;
}
unsigned players(){
    unsigned count=0;for(const auto &seat:profile.seats)if(seat.id)++count;
    return count;
}
unsigned savePhase(){return encounter.phase;}
uint32_t requestId(){return encounter.request;}
bool admitDM(uint32_t id,const uint8_t *secret){
    // This slice supports the founder's unanimous vote at a two-seat table.
    if(!running || !id || players())return false;
    if(encounter.dm.id)return encounter.dm.id==id && !memcmp(secret,encounter.dm.secret,32);
    Encounter next{};memcpy(next.group,profile.group,8);
    next.dm.id=id;memcpy(next.dm.secret,secret,32);return commit(next);
}
bool recordRoll(uint32_t founder,int face,int bonus){
    if(!running || founder!=profile.founder || encounter.phase!=AwaitRoll ||
       face<1 || face>20 || bonus < -128 || bonus>127)return false;
    auto next=encounter;next.face=face;next.bonus=bonus;next.phase=Rolled;return commit(next);
}
static bool process(uint8_t *p,uint32_t sender){
    const unsigned op=p[0];
    if(op==1){p[0]=2;return true;}
    uint32_t request=0;
    for(int i=21;i<25;i++)request=(request<<8)|p[i];
    if(op==3){ // Authenticated leave by the seat itself.
        Profile next=profile;
        for(auto &m:next.seats)if(m.id==sender){
            m={};if(!save(next))return false;profile=next;p[0]=0x83;return true;
        }
        return false;
    }
    if(!request || sender!=encounter.dm.id)return false;
    auto next=encounter;
    if(op==4 && request!=next.request){
        if(next.request==UINT32_MAX || request!=next.request+1 ||
           (next.phase!=None && next.phase!=Delivered))return false;
        next.request=request;next.phase=AwaitRoll;next.face=0;next.bonus=0;
        if(!commit(next))return false;
    }
    if(request!=encounter.request || op<4 || op>6)return false;
    if(op==6 && next.phase!=Delivered){
        if(next.phase!=Rolled)return false;
        next.phase=Delivered;if(!commit(next))return false;
    }
    p[0]=op|0x80;p[25]=encounter.phase;p[26]=encounter.face;p[27]=uint8_t(encounter.bonus);p[28]=0;
    return true;
}
void tick(){
    if(!running)return;
    uint8_t packet[61];
    int size=udp.parsePacket();if(!size)return;
    if(size!=sizeof(packet)){udp.clear();return;}
    if(udp.read(packet,sizeof(packet))!=sizeof(packet) || memcmp(packet+1,profile.group,8))return;
    uint32_t id=0;for(unsigned i=9;i<13;i++)id=(id<<8)|packet[i];
    if(!id)return;
    const Member *member=nullptr;
    if(encounter.dm.id==id)member=&encounter.dm;
    else for(const auto &seat:profile.seats)if(seat.id==id){member=&seat;break;}
    if(member){
        const auto &s=*member;
        const auto alg=PSA_ALG_HMAC(PSA_ALG_SHA_256);
        psa_key_attributes_t attr=PSA_KEY_ATTRIBUTES_INIT;
        psa_set_key_type(&attr,PSA_KEY_TYPE_HMAC);psa_set_key_algorithm(&attr,alg);
        psa_set_key_usage_flags(&attr,PSA_KEY_USAGE_VERIFY_MESSAGE|PSA_KEY_USAGE_SIGN_MESSAGE);
        psa_key_id_t key=0;size_t written=0;
        if(psa_crypto_init()!=PSA_SUCCESS || psa_import_key(&attr,s.secret,32,&key)!=PSA_SUCCESS)return;
        bool ok=psa_mac_verify(key,alg,packet,29,packet+29,32)==PSA_SUCCESS;
        ok=ok && process(packet,id);
        if(ok && psa_mac_compute(key,alg,packet,29,packet+29,32,&written)==PSA_SUCCESS && written==32 &&
           udp.beginPacket(udp.remoteIP(),udp.remotePort())){
            udp.write(packet,sizeof(packet));if(udp.endPacket())++accepted;
        }
        psa_destroy_key(key);return;
    }
}
}

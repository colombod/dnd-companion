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
struct LegacyEncounter {
    uint8_t group[8];
    Member dm;
    uint32_t request;
    SavePhase phase;
    uint8_t face;
    int8_t bonus;
};
enum VoteState : uint8_t { NoVote, Voting, Rejected, Granted };
struct Encounter : LegacyEncounter {
    Member candidate;
    uint32_t proposal;
    uint8_t voters, yes;
    VoteState status;
    char candidateName[16];
};
Encounter encounter{};
bool commit(const Encounter &next){
    Preferences p;
    if(!p.begin("qw-host",false) || p.putBytes("session2",&next,sizeof(next))!=sizeof(next))return false;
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
#include "party_succession.inc"
bool venue=false;
char recoveryNetwork[32];
uint32_t retryRecovery=0, nextBeacon=0;
bool launch(){
    if(!loadSuccession())return false;
    encounter={};
    Preferences store;
    if(store.begin("qw-host",true)){
        if(store.getBytesLength("live2")==sizeof(live))store.getBytes("live2",&live,sizeof(live));
        if(store.isKey("session2")){
            if(store.getBytesLength("session2")!=sizeof(encounter) ||
               store.getBytes("session2",&encounter,sizeof(encounter))!=sizeof(encounter))return false;
        }else if(store.getBytesLength("session1")==sizeof(LegacyEncounter)){
            store.getBytes("session1",static_cast<LegacyEncounter*>(&encounter),sizeof(LegacyEncounter));
        }
    }
    if(memcmp(encounter.group,profile.group,8))encounter={};
    snprintf(network,sizeof(network),"Questwheel-%02X%02X%02X%02X",profile.group[0],profile.group[1],profile.group[2],profile.group[3]);
    IPAddress ip(192,168,48,1);
    WiFi.persistent(false);
    uint8_t venueGroup[8]{};
    venue=store.getBytesLength("venueGroup")==8 && store.getBytes("venueGroup",venueGroup,8)==8 &&
          !memcmp(venueGroup,profile.group,8) && networkEnabled();
    bool stationOnly=openElection && following();
    if(stationOnly)running=WiFi.mode(WIFI_STA);
    else running=WiFi.mode(venue?WIFI_AP_STA:WIFI_AP) && WiFi.softAPConfig(ip,ip,IPAddress(255,255,255,0)) &&
            WiFi.softAP(network,profile.password,6,0,7);
    running=running && udp.begin(port);
    snprintf(recoveryNetwork,sizeof(recoveryNetwork),"%s-R",network);
    retryRecovery=0;nextBeacon=0;
    if(running && openElection && configured() && !venue){
        WiFi.mode(stationOnly?WIFI_STA:WIFI_AP_STA);WiFi.begin(recoveryNetwork,profile.password);
        retryRecovery=millis()+15000;
    }
    if(!running) WiFi.mode(networkEnabled()?WIFI_STA:WIFI_OFF);
    return running;
}
}
bool start(uint32_t founder,const char *name){
    if(!founder || !name || !*name)return false;
    if(read() && profile.founder==founder && !strcmp(profile.name,name) && following())return false;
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
bool enableVenue(){
    if(!running || !networkEnabled())return false;
    Preferences store;
    if(!venue && (!store.begin("qw-host",false) || store.putBytes("venueGroup",profile.group,8)!=8))return false;
    venue=true;retryRecovery=0;
    return WiFi.mode(following()?WIFI_STA:WIFI_AP_STA);
}
bool venueEnabled(){return venue;}
bool transportActive(){return running;}
bool active(){return running && !following();}
bool following(){return sealed() && succession.follower;}
uint32_t turn(){return sameTerm()?live.turn:configured()?succession.turn:0;}
uint32_t actor(){return sameTerm()?live.actor:configured()?succession.actor:0;}
uint32_t successor(){return following()?succession.candidate:0;}
unsigned receipts(){return accepted;}
const uint8_t *group(){return profile.group;}
const char *password(){return profile.password;}
const char *ssid(){return network;}
bool admit(uint32_t id,const uint8_t *secret){
    if(configured() || !running || !id || encounter.dm.id || encounter.status==Voting || id==profile.founder)return false;
    Profile next=profile;
    for(const auto &s:next.seats)if(s.id==id)return memcmp(s.secret,secret,32)==0;
    for(auto &s:next.seats){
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
unsigned ballotState(){return encounter.status;}
unsigned approvals(){return __builtin_popcount(encounter.yes);}
unsigned eligible(){return __builtin_popcount(encounter.voters);}
uint32_t proposalId(){return encounter.proposal;}
static void grantIfUnanimous(Encounter &next){
    if(next.status==Voting && next.voters && next.yes==next.voters){
        next.dm=next.candidate;next.status=Granted;
        next.request=0;next.phase=None;next.face=0;next.bonus=0;
    }
}
bool proposeDM(uint32_t id,const uint8_t *secret,const char *name){
    if(configured() || !running || !id || id==profile.founder || players()>6)return false;
    if(encounter.dm.id)return encounter.dm.id==id && !memcmp(secret,encounter.dm.secret,32);
    if(encounter.status==Voting)return encounter.candidate.id==id && !memcmp(secret,encounter.candidate.secret,32);
    if(encounter.proposal==UINT32_MAX)return false;
    auto next=encounter;
    next.voters=1;next.yes=1; // The founder explicitly approved on the dial.
    for(unsigned i=0;i<7;i++){
        if(profile.seats[i].id==id)return false;
        if(profile.seats[i].id)next.voters|=1u<<(i+1);
    }
    memcpy(next.group,profile.group,8);next.candidate.id=id;
    memcpy(next.candidate.secret,secret,32);strlcpy(next.candidateName,name,sizeof(next.candidateName));
    next.status=Voting;++next.proposal;grantIfUnanimous(next);return commit(next);
}
static bool guestVote(uint32_t proposal,uint32_t sender,bool yes){
    if(!proposal || proposal!=encounter.proposal)return false;
    for(unsigned i=0;i<7;i++)if(profile.seats[i].id==sender){
        const unsigned bit=1u<<(i+1);
        if(!(encounter.voters&bit))return false;
        if(encounter.status!=Voting || (encounter.yes&bit))return true;
        auto next=encounter;
        if(yes)next.yes|=bit;else next.status=Rejected;
        grantIfUnanimous(next);return commit(next);
    }
    return false;
}
bool recordRoll(uint32_t founder,int face,int bonus){
    if(!running || founder!=profile.founder || encounter.phase!=AwaitRoll ||
       face<1 || face>20 || bonus < -128 || bonus>127)return false;
    auto next=encounter;next.face=face;next.bonus=bonus;next.phase=Rolled;return commit(next);
}
static bool process(uint8_t *p,uint32_t sender){
    const unsigned op=p[0];
    if(op==1){p[0]=2;return true;}
    if(configured() && op==3)return false;
    if(sealed() && op!=1 && op!=5)return false;
    if(following())return false;
    uint32_t request=0;
    for(int i=21;i<25;i++)request=(request<<8)|p[i];
    if(op>=7 && op<=13){
        if(op==7){for(int i=0;i<4;i++)p[21+i]=encounter.proposal>>(24-i*8);}
        else if(!request || request!=encounter.proposal)return false;
        if((op==8 || op==9) && !guestVote(request,sender,op==8))return false;
        p[0]=op|128;
        if(op>=10)memcpy(p+25,encounter.candidateName+4*(op-10),4);
        else {p[25]=encounter.status;p[26]=approvals();p[27]=eligible();p[28]=0;}
        return true;
    }
    if(op==3){ // Authenticated leave by the seat itself.
        if(sender==encounter.dm.id){
            if(encounter.phase==AwaitRoll || encounter.phase==Rolled)return false;
            Encounter empty{};memcpy(empty.group,profile.group,8);empty.proposal=encounter.proposal;
            if(!commit(empty))return false;p[0]=0x83;return true;
        }
        if(encounter.status==Voting){
            auto cancelled=encounter;cancelled.status=Rejected;if(!commit(cancelled))return false;
        }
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
    if(openElection && configured() && !venue && retryRecovery && !WiFi.isConnected() &&
       int32_t(millis()-retryRecovery)>=0){
        WiFi.begin(recoveryNetwork,profile.password);retryRecovery=millis()+15000;
    }
    if(openElection && following() && WiFi.isConnected() &&
       (venue || WiFi.SSID()==recoveryNetwork) && WiFi.getMode()==WIFI_AP_STA){
        WiFi.mode(WIFI_STA);
    }
    if(openElection && configured() && WiFi.isConnected() && int32_t(millis()-nextBeacon)>=0){
        uint8_t beacon[20]={'Q','W','R','2'};
        memcpy(beacon+4,profile.group,8);memcpy(beacon+12,succession.nonce,8);
        IPAddress broadcast(uint32_t(WiFi.localIP()) | ~uint32_t(WiFi.subnetMask()));
        if(udp.beginPacket(broadcast,45872)){udp.write(beacon,sizeof(beacon));udp.endPacket();}
        nextBeacon=millis()+10000;
    }
    uint8_t packet[61];
    int size=udp.parsePacket();if(!size)return;
    if(size!=sizeof(packet)){successionPacket(size);return;}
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

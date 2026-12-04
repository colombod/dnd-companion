#include "guest_table.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <Preferences.h>
#include <esp_random.h>
#include <psa/crypto.h>

namespace guestTable {
namespace {
Ticket saved{}, candidate{};
Phase state=Phase::Idle;
uint32_t loadedCharacter=0;
bool enrolling=false;
WiFiUDP socket;
uint8_t challenge[29]{};
unsigned long nextAttempt=0, deadline=0;
bool due(unsigned long now,unsigned long when){return int32_t(now-when)>=0;}
void storageKey(uint32_t id,char (&key)[10]){snprintf(key,sizeof(key),"g%08x",unsigned(id));}
void load(uint32_t character){
    if(loadedCharacter==character)return;
    saved={};char key[10];storageKey(character,key);
    Preferences p;
    if(p.begin("qw-guest",true)){
        if(p.getBytesLength(key)==sizeof(saved))p.getBytes(key,&saved,sizeof(saved));
        p.end();
    }
    loadedCharacter=character;
}
bool tag(const uint8_t *msg,uint8_t *digest){
    psa_key_attributes_t attrs=PSA_KEY_ATTRIBUTES_INIT;
    auto algorithm=PSA_ALG_HMAC(PSA_ALG_SHA_256);
    psa_set_key_type(&attrs,PSA_KEY_TYPE_HMAC);psa_set_key_algorithm(&attrs,algorithm);
    psa_set_key_usage_flags(&attrs,PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_key_id_t key=0;size_t size=0;
    if(psa_crypto_init()!=PSA_SUCCESS || psa_import_key(&attrs,candidate.secret,32,&key)!=PSA_SUCCESS)return false;
    auto rc=psa_mac_compute(key,algorithm,msg,sizeof(challenge),digest,32,&size);
    psa_destroy_key(key);return rc==PSA_SUCCESS && size==32;
}
void connect(){
    socket.stop();state=Phase::Connecting;deadline=millis()+9000;nextAttempt=millis();
    challenge[0]=1;memcpy(challenge+1,candidate.group,8);
    for(int i=0;i<4;i++)challenge[9+i]=candidate.character>>(24-i*8);
    esp_fill_random(challenge+13,16);
    if(!socket.begin(0)){state=Phase::Failed;nextAttempt=millis()+5000;}
}
}
Phase phase(){return state;}
bool returning(){return !enrolling;}
const char *name(uint32_t id){load(id);return saved.character && saved.character==id?saved.name:nullptr;}
void cancel(){socket.stop();state=Phase::Idle;enrolling=false;nextAttempt=millis()+5000;}
void join(const Ticket &ticket){load(ticket.character);candidate=ticket;enrolling=true;connect();}
bool forget(uint32_t id){
    load(id);Preferences p;char key[10];storageKey(id,key);
    if(!saved.character || !p.begin("qw-guest",false) || !p.remove(key))return false;
    cancel();saved={};return true;
}
void tick(uint32_t character){
    load(character);auto now=millis();
    if(state!=Phase::Idle && candidate.character!=character)cancel();
    if(!WiFi.isConnected()){
        if(state==Phase::Online)cancel();
        if(state==Phase::Connecting && due(now,deadline)){socket.stop();state=Phase::Failed;nextAttempt=now+5000;}
        return;
    }
    if((state==Phase::Idle || state==Phase::Failed || state==Phase::Online) &&
       !enrolling && character && saved.character==character && due(now,nextAttempt)){
        candidate=saved;connect();
    }
    if(state!=Phase::Connecting)return;
    uint8_t digest[32],packet[61];int port=candidate.port[0]*256+candidate.port[1];
    IPAddress dest(candidate.address);
    if(socket.parsePacket()==sizeof(packet) && socket.remoteIP()==dest && socket.remotePort()==port &&
       socket.read(packet,sizeof(packet))==sizeof(packet) && packet[0]==2 && !memcmp(packet+1,challenge+1,28) &&
       tag(packet,digest) && !memcmp(digest,packet+29,32)){
        if(enrolling){
            Preferences p;
            char key[10];storageKey(character,key);
            if(!p.begin("qw-guest",false) || p.putBytes(key,&candidate,sizeof(candidate))!=sizeof(candidate)){
                socket.stop();state=Phase::Failed;return;
            }
            saved=candidate;
        }
        enrolling=false;socket.stop();state=Phase::Online;nextAttempt=now+30000;
        Serial.printf("GUEST online character=%u party=%s\\n",character,saved.name);return;
    }
    if(due(now,deadline)){socket.stop();state=Phase::Failed;nextAttempt=now+5000;return;}
    if(due(now,nextAttempt)){
        nextAttempt=now+900;
        if(tag(challenge,digest) && socket.beginPacket(dest,port)){
            socket.write(challenge,sizeof(challenge));socket.write(digest,sizeof(digest));socket.endPacket();
        }
    }
}
}

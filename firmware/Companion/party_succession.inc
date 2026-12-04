// Included inside puckHost. Storage and wire formats are deliberately separate.
struct Succession {
    uint8_t group[8], nonce[8];
    uint32_t proposal, request, candidate, turn, actor;
    bool follower;
};
static Succession succession{};
static bool configured(){
    return succession.candidate && !memcmp(succession.group,profile.group,8) &&
           succession.proposal==encounter.proposal;
}
static bool sealed(){
    return configured() && encounter.request==succession.request && encounter.phase>=Rolled;
}
static bool storeSuccession(const Succession &next){
    Preferences store;
    if(!store.begin("qw-host",false) ||
       store.putBytes("handover1",&next,sizeof(next))!=sizeof(next))return false;
    succession=next;
    return true;
}
static bool loadSuccession(){
    Preferences store;
    succession={};
    if(!store.begin("qw-host",true))return false;
    return !store.isKey("handover1") ||
        (store.getBytesLength("handover1")==sizeof(succession) &&
         store.getBytes("handover1",&succession,sizeof(succession))==sizeof(succession));
}
static void encode32(uint8_t *p,uint32_t n){for(int i=3;i>=0;--i){p[i]=uint8_t(n);n>>=8;}}
static uint32_t decode32(const uint8_t *p){
    return uint32_t(p[0])<<24 | uint32_t(p[1])<<16 | uint32_t(p[2])<<8 | p[3];
}
static bool mac(const Member &m,const uint8_t *data,size_t n,uint8_t *out){
    psa_key_attributes_t attr=PSA_KEY_ATTRIBUTES_INIT;
    const auto alg=PSA_ALG_HMAC(PSA_ALG_SHA_256);
    psa_set_key_type(&attr,PSA_KEY_TYPE_HMAC);
    psa_set_key_algorithm(&attr,alg);
    psa_set_key_usage_flags(&attr,PSA_KEY_USAGE_SIGN_MESSAGE);
    psa_key_id_t key=0;
    if(psa_crypto_init()!=PSA_SUCCESS || psa_import_key(&attr,m.secret,32,&key)!=PSA_SUCCESS)return false;
    size_t written=0;
    bool ok=psa_mac_compute(key,alg,data,n,out,32,&written)==PSA_SUCCESS && written==32;
    psa_destroy_key(key);
    return ok;
}
static const Member *voter(unsigned index){
    return index<6?&profile.seats[index]:&encounter.dm;
}
static const Member *lookup(uint32_t id){
    if(!id)return nullptr;
    for(unsigned i=0;i<7;++i)if(voter(i)->id==id)return voter(i);
    return nullptr;
}
// Snapshot includes group, fresh epoch nonce, DM proposal, request, successor,
// initiative turn, current actor, founder, public roll and seven other seat IDs.
constexpr size_t snapSize=70, hashSize=32, proofSize=7*hashSize, headerSize=24;
static void snapshot(uint8_t *p){
    memcpy(p,profile.group,8);memcpy(p+8,succession.nonce,8);
    const uint32_t fields[]={encounter.proposal,encounter.request,succession.candidate,
        succession.turn,succession.actor,profile.founder};
    for(unsigned i=0;i<6;++i)encode32(p+16+4*i,fields[i]);
    p[40]=encounter.face;p[41]=uint8_t(encounter.bonus);
    for(unsigned i=0;i<7;++i)encode32(p+42+4*i,voter(i)->id);
}
static bool endorse(unsigned index,uint8_t *token){
    uint8_t data[4+snapSize]={'Q','V','0','1'};
    snapshot(data+4);
    return mac(*voter(index),data,sizeof(data),token);
}
static bool arm(const Member &sender,const uint8_t *payload){
    if(sender.id!=encounter.dm.id || encounter.status!=Granted || sealed())return false;
    uint32_t candidate=decode32(payload),turn=decode32(payload+4),actor=decode32(payload+8);
    uint32_t request=decode32(payload+12);
    if(!candidate || candidate==sender.id || !lookup(candidate) || !turn ||
       (actor!=profile.founder && !lookup(actor)) || !request ||
       request!=encounter.request+1 || (encounter.phase!=None && encounter.phase!=Delivered))return false;
    for(unsigned i=0;i<7;++i)if(!voter(i)->id)return false;
    if(configured())return succession.candidate==candidate && succession.turn==turn &&
                           succession.actor==actor && succession.request==request;
    Succession next{};
    memcpy(next.group,profile.group,8);esp_fill_random(next.nonce,8);
    next.proposal=encounter.proposal;next.request=request;next.turn=turn;
    next.actor=actor;next.candidate=candidate;
    return storeSuccession(next);
}
static bool acceptCertificate(const uint8_t *p){
    uint8_t local[snapSize];snapshot(local);
    if(memcmp(local,p,snapSize))return false;
    unsigned approvals=0;
    for(unsigned i=0;i<7;++i){
        uint8_t token[32];
        if(!endorse(i,token))return false;
        if(!memcmp(token,p+snapSize+32*i,32))++approvals;
    }
    if(approvals<5)return false;
    if(succession.follower)return true;
    auto next=succession;next.follower=true;
    return storeSuccession(next);
}
static void successionPacket(int size){
    uint8_t packet[headerSize+snapSize+proofSize+hashSize], digest[32];
    if(size<int(headerSize+hashSize) || size>int(sizeof(packet))){udp.clear();return;}
    if(udp.read(packet,size)!=size || memcmp(packet,"QT1",3) || memcmp(packet+4,profile.group,8))return;
    const auto *m=lookup(decode32(packet+12));
    if(!m || !mac(*m,packet,size-32,digest) || memcmp(digest,packet+size-32,32))return;
    const size_t payloadSize=size-headerSize-hashSize;
    uint8_t *p=packet+headerSize;
    size_t reply=0;
    switch(packet[3]){
    case 1:
        if(payloadSize!=16 || !arm(*m,p))return;
        break;
    case 2:
        if(payloadSize || !sealed())return;
        snapshot(p);reply=snapSize;
        for(unsigned i=0;i<7;++i){
            uint8_t token[32];size_t written=0;
            if(!endorse(i,token) || psa_hash_compute(PSA_ALG_SHA_256,token,32,p+reply,32,&written)!=PSA_SUCCESS || written!=32)return;
            reply+=32;
        }
        break;
    case 3:
        if(payloadSize!=snapSize+proofSize || !sealed() || m->id!=succession.candidate ||
           !acceptCertificate(p))return;
        snapshot(p);reply=snapSize;
        break;
    case 4: {
        if(!following() || m->id!=succession.candidate || payloadSize!=snapSize)return;
        uint8_t local[snapSize];snapshot(local);
        if(memcmp(p,local,snapSize))return;
        if(encounter.phase!=Delivered){
            auto next=encounter;next.phase=Delivered;
            if(!commit(next))return;
        }
        break;
    }
    default:return;
    }
    packet[3]|=128;
    if(!mac(*m,packet,headerSize+reply,packet+headerSize+reply))return;
    if(udp.beginPacket(udp.remoteIP(),udp.remotePort())){
        udp.write(packet,headerSize+reply+hashSize);udp.endPacket();
    }
}

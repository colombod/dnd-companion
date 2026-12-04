// Two-seat table. Character state belongs to the UI task. BLE callbacks only
// exchange the public encounter fields below; DC and DM adjustment stay in UI.
#include "party_radio.h"
#include "puck_host.h"
#include <Arduino.h>
#include "esp32-hal-alloc-ble-mem.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

extern "C" void ble_store_config_init(void);
namespace partyRadio {
namespace {
constexpr uint16_t nobody=BLE_HS_CONN_HANDLE_NONE;
const ble_uuid128_t service=BLE_UUID128_INIT(1,0,0,0,0x80,0x52,0x2d,0x91,0xdf,0x41,0xca,0x10,0x56,0xe0,0xa2,0xbc);
const ble_uuid128_t channel=BLE_UUID128_INIT(2,0,0,0,0x80,0x52,0x2d,0x91,0xdf,0x41,0xca,0x10,0x56,0xe0,0xa2,0xbc);
portMUX_TYPE guard=portMUX_INITIALIZER_UNLOCKED;
struct Lock {Lock(){portENTER_CRITICAL(&guard);} ~Lock(){portEXIT_CRITICAL(&guard);}};
View state{};
bool initialized=false,synced=false;
uint16_t link=nobody;
uint8_t addressType=BLE_OWN_ADDR_PUBLIC;
int lastError=0, disconnectReason=0, advertisingReason=0;
unsigned connections=0;
uint8_t voteCounts[2]{};
uint8_t requestId=0;
char seat[15]{};
bool searching=false, inviting=false;
uint32_t pendingPlayer;
uint8_t pendingSecret[32];
guestTable::Ticket handoff{};
bool validLabel(const uint8_t *p,unsigned size){
    for(unsigned i=0;i<size;++i)if(p[i]<32 || p[i]>126)return false;
    return size!=0;
}
// A ten-byte context identifies this encounter (8 bytes) and its turn (2).
uint8_t context[10]{};
bool resumable=false, received=false;
ble_addr_t approvedPeer{};
unsigned passkeyRequests=0;
bool mayResume(){
    return resumable && (state.stage==Stage::Save || state.stage==Stage::Result);
}
int gap(ble_gap_event*,void*);
void advertise(){
    {Lock lock;if(!synced || (state.stage!=Stage::Waiting && !mayResume()) || link!=nobody)return;}
    ble_gap_ext_adv_params params{};
    params.connectable=1;params.scannable=1;params.legacy_pdu=1;
    params.own_addr_type=addressType;params.primary_phy=BLE_HCI_LE_PHY_1M;params.secondary_phy=BLE_HCI_LE_PHY_1M;
    // Flags and one complete 128-bit service UUID fit a legacy advertisement.
    uint8_t payload[21]={2,1,6,17,7};memcpy(payload+5,service.value,16);
    {Lock lock;if(searching)payload[5]=3;else if(inviting)payload[5]=4;}
    int rc=ble_gap_ext_adv_configure(0,&params,nullptr,gap,nullptr);
    if(!rc){
        auto data=ble_hs_mbuf_from_flat(payload,sizeof(payload));
        rc=data?ble_gap_ext_adv_set_data(0,data):BLE_HS_ENOMEM;
    }
    bool resume;{Lock lock;resume=mayResume();}
    if(!rc)rc=ble_gap_ext_adv_start(0,resume?0:6000,0);
    if(rc){Lock lock;lastError=rc;if(state.stage==Stage::Waiting)state.stage=Stage::Failed;}
}
int gap(ble_gap_event *event,void*){
    switch(event->type){
    case BLE_GAP_EVENT_CONNECT:
        if(event->connect.status){advertise();break;}
        {Lock lock;if((state.stage==Stage::Waiting || mayResume()) && link==nobody){link=event->connect.conn_handle;++connections;return 0;}}
        ble_gap_terminate(event->connect.conn_handle,BLE_ERR_REM_USER_CONN_TERM);break;
    case BLE_GAP_EVENT_PASSKEY_ACTION:{
        ble_sm_io io{};io.action=event->passkey.params.action;
        if(io.action==BLE_SM_IOACT_DISP){{Lock lock;++passkeyRequests;io.passkey=state.passkey;}ble_sm_inject_io(event->passkey.conn_handle,&io);}
        break;
    }
    case BLE_GAP_EVENT_DISCONNECT:{
        bool resume=false;
        {Lock lock;disconnectReason=event->disconnect.reason;
         if(link==event->disconnect.conn.conn_handle){
             link=nobody;resume=mayResume();
             if(!resume && state.stage!=Stage::Granted)state.stage=Stage::Closed;
         }}
        if(resume)advertise();
        break;
    }
    case BLE_GAP_EVENT_ADV_COMPLETE:{
        Lock lock;advertisingReason=event->adv_complete.reason;
        if(advertisingReason==BLE_HS_ETIMEOUT && link==nobody && state.stage==Stage::Waiting)state.stage=Stage::Closed;break;
    }
    }
    return 0;
}
int access(uint16_t conn,uint16_t,ble_gatt_access_ctxt *ctx,void*){
    ble_gap_conn_desc peer{};
    if(ble_gap_conn_find(conn,&peer) || !peer.sec_state.authenticated || !peer.sec_state.encrypted)
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    {Lock lock;if(mayResume() && ble_addr_cmp(&peer.peer_id_addr,&approvedPeer)!=0)
        return BLE_ATT_ERR_INSUFFICIENT_AUTHOR;}
    uint8_t frame[80]{};uint16_t n=0;
    if(ctx->op==BLE_GATT_ACCESS_OP_READ_CHR){
        {Lock lock;if(conn!=link || state.stage==Stage::Closed)return BLE_ATT_ERR_INSUFFICIENT_AUTHOR;
         if(inviting){
             frame[0]=1;frame[1]=uint8_t(state.stage);memcpy(frame+2,puckHost::group(),8);
             if(state.stage==Stage::HostGrant){memcpy(frame+10,puckHost::password(),24);n=34;}
             else if(state.stage==Stage::HostVoting){memcpy(frame+10,voteCounts,2);n=12;}
             else {n=strlen(state.tableName);memcpy(frame+10,state.tableName,n);n+=10;}
         }else{
         frame[0]=1;frame[1]=uint8_t(state.stage);frame[2]=state.dm;frame[3]=requestId;
         if(state.stage==Stage::Result){frame[4]=state.face;frame[5]=uint8_t(state.bonus);}
         n=strlen(seat);memcpy(frame+6,seat,n);
         if(searching && state.stage==Stage::Requested){for(int i=0;i<4;i++)frame[6+n+i]=handoff.character>>(24-8*i);n+=4;}
         n+=6;}}
        return os_mbuf_append(ctx->om,frame,n)?BLE_ATT_ERR_INSUFFICIENT_RES:0;
    }
    if(ctx->op!=BLE_GATT_ACCESS_OP_WRITE_CHR || ble_hs_mbuf_to_flat(ctx->om,frame,sizeof(frame),&n) || n<2 || frame[0]!=1)
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    Lock lock;
    if(conn!=link || state.stage==Stage::Closed)return BLE_ATT_ERR_INSUFFICIENT_AUTHOR;
    if(inviting){
        if(state.stage!=Stage::Waiting || (frame[1]!=48 && frame[1]!=49) || n<47 || n>61 || memcmp(frame+2,puckHost::group(),8) ||
           !validLabel(frame+46,n-46))return BLE_ATT_ERR_WRITE_NOT_PERMITTED;
        state.wantsDM=frame[1]==49;
        pendingPlayer=0;for(int i=10;i<14;i++)pendingPlayer=(pendingPlayer<<8)|frame[i];
        if(!pendingPlayer)return BLE_ATT_ERR_UNLIKELY;
        memcpy(pendingSecret,frame+14,32);memcpy(state.peer,frame+46,n-46);state.peer[n-46]=0;
        state.stage=Stage::HostRequest;return 0;
    }
    if(searching){
        if(frame[1]==32 && state.stage==Stage::Waiting && n>=15){
            unsigned host=frame[12];if(!host || host>12 || n<=13+host || n-13-host>16 ||
                !validLabel(frame+13,host) || !validLabel(frame+13+host,n-13-host))return BLE_ATT_ERR_UNLIKELY;
            memcpy(handoff.group,frame+2,8);memcpy(state.hostName,frame+13,host);
            memcpy(state.tableName,frame+13+host,n-13-host);
            state.tableCode=frame[10]*256+frame[11];state.stage=Stage::Offer;return 0;
        }
        if(frame[1]==33 && n==14 && state.stage==Stage::Requested && !memcmp(frame+2,handoff.group,8)){
            uint32_t code=0;for(int i=10;i<14;i++)code=(code<<8)|frame[i];
            if(code>999999)return BLE_ATT_ERR_UNLIKELY;
            state.passkey=code;state.stage=Stage::Compare;return 0;
        }
        if(frame[1]==34 && n==48 && state.stage==Stage::Confirmed && !memcmp(frame+2,handoff.group,8)){
            memcpy(handoff.address,frame+10,4);memcpy(handoff.port,frame+14,2);
            memcpy(handoff.secret,frame+16,32);strlcpy(handoff.name,state.tableName,sizeof(handoff.name));
            state.stage=Stage::Granted;return 0;
        }
        return BLE_ATT_ERR_WRITE_NOT_PERMITTED;
    }
    switch(frame[1]){
    case 1: // Hello: requested peer role, bounded printable display name.
        if(state.stage!=Stage::Waiting || n<4 || n>18 || frame[2]!=uint8_t(!state.dm))break;
        for(int i=3;i<n;i++)if(frame[i]<32 || frame[i]>126)return BLE_ATT_ERR_UNLIKELY;
        approvedPeer=peer.peer_id_addr;memcpy(state.peer,frame+3,n-3);state.peer[n-3]=0;
        state.stage=state.dm?Stage::AwaitVote:Stage::ApproveDM;return 0;
    case 2:
        if(n!=3 || !state.dm || state.stage!=Stage::AwaitVote || frame[2]>1)break;
        state.stage=frame[2]?Stage::Ready:Stage::Declined;return 0;
    case 3: // One normal Dexterity save in this encounter.
        if((n!=3 && n!=13) || state.dm || !frame[2])break;
        if(n==13 && mayResume() && frame[2]==requestId && !memcmp(context,frame+3,sizeof(context)))return 0;
        if(state.stage!=Stage::Ready)break;
        if(n==13){
            if(!peer.sec_state.bonded || !(frame[11] || frame[12]))break;
            if(ble_addr_cmp(&peer.peer_id_addr,&approvedPeer)!=0)break;
            memcpy(context,frame+3,sizeof(context));resumable=true;
        }
        requestId=frame[2];state.stage=Stage::Save;return 0;
    case 5: // Acknowledge an already recorded result; safe to retry.
    case 6: // Confirm the original encounter and turn before consuming a reply.
    case 7: // Explicitly finish an acknowledged encounter.
        if(!mayResume() || n!=13 || frame[2]!=requestId || memcmp(context,frame+3,sizeof(context)))break;
        if(frame[1]==6)return 0;
        if(state.stage!=Stage::Result)break;
        if(frame[1]==5){received=true;return 0;}
        if(!received)break;
        resumable=false;return 0;
    case 4:
        if(n!=5 || !state.dm || state.stage!=Stage::Save || frame[2]!=requestId || frame[3]<1 || frame[3]>20)break;
        state.face=frame[3];state.bonus=int8_t(frame[4]);state.stage=Stage::Result;return 0;
    }
    return BLE_ATT_ERR_WRITE_NOT_PERMITTED;
}
ble_gatt_chr_def chars[2]{};
ble_gatt_svc_def services[2]{};
void sync(){
    int rc=ble_hs_util_ensure_addr(0);if(!rc)rc=ble_hs_id_infer_auto(0,&addressType);
    if(rc){Lock lock;lastError=rc;state.stage=Stage::Failed;return;}
    {Lock lock;synced=true;}advertise();
}
void host(void*){nimble_port_run();nimble_port_freertos_deinit();}
bool init(){
    if((lastError=nimble_port_init())!=ESP_OK)return false;
    ble_hs_cfg.sync_cb=sync;ble_hs_cfg.sm_io_cap=BLE_HS_IO_DISPLAY_ONLY;
    ble_hs_cfg.sm_mitm=1;ble_hs_cfg.sm_sc=1;ble_hs_cfg.sm_bonding=1;
    ble_hs_cfg.sm_our_key_dist=ble_hs_cfg.sm_their_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.store_status_cb=ble_store_util_status_rr;ble_store_config_init();
    ble_svc_gap_init();ble_svc_gatt_init();ble_svc_gap_device_name_set("Questwheel");
    chars[0].uuid=&channel.u;chars[0].access_cb=access;
    chars[0].flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE|BLE_GATT_CHR_F_READ_AUTHEN|BLE_GATT_CHR_F_WRITE_AUTHEN;
    services[0].type=BLE_GATT_SVC_TYPE_PRIMARY;services[0].uuid=&service.u;services[0].characteristics=chars;
    if((lastError=ble_gatts_count_cfg(services)) || (lastError=ble_gatts_add_svcs(services))){nimble_port_deinit();return false;}
    nimble_port_freertos_init(host);return true;
}
}
static bool begin(bool dm,const char *identity,uint32_t guest,const char *hosted=nullptr){
    uint32_t pass=100000+esp_random()%900000;
    {Lock lock;if(link!=nobody || state.stage!=Stage::Closed)return false;
     inviting=hosted!=nullptr;searching=guest!=0;handoff={};handoff.character=guest;resumable=false;received=false;memset(context,0,sizeof(context));
     strlcpy(seat,identity,sizeof(seat));state={};if(hosted)strlcpy(state.tableName,hosted,sizeof(state.tableName));state.dm=dm;state.passkey=pass;state.stage=Stage::Waiting;requestId=0;}
    if(initialized){advertise();return true;}
    initialized=init();if(!initialized){Lock lock;state.stage=Stage::Failed;}return initialized;
}
bool invite(const char *player,const char *party){return begin(false,player,0,party);}
bool approveGuest(){
    uint32_t id;uint8_t secret[32];uint16_t connection;bool dm;char name[16];
    {Lock lock;if(!inviting || state.stage!=Stage::HostRequest)return false;
     id=pendingPlayer;connection=link;dm=state.wantsDM;strlcpy(name,state.peer,sizeof(name));memcpy(secret,pendingSecret,sizeof(secret));}
    bool ok=dm?puckHost::proposeDM(id,secret,name):puckHost::admit(id,secret);
    {Lock lock;if(link!=connection || state.stage!=Stage::HostRequest)return false;
     voteCounts[0]=puckHost::approvals();voteCounts[1]=puckHost::eligible();
     state.stage=!ok?Stage::Failed:dm && puckHost::ballotState()==1?Stage::HostVoting:Stage::HostGrant;}
    return ok;
}
void declineGuest(){Lock lock;if(inviting && state.stage==Stage::HostRequest)state.stage=Stage::Declined;}
void pollVotes(){
    Lock lock;if(!inviting || state.stage!=Stage::HostVoting)return;
    voteCounts[0]=puckHost::approvals();voteCounts[1]=puckHost::eligible();
    if(puckHost::ballotState()==2)state.stage=Stage::Declined;
    if(puckHost::ballotState()==3)state.stage=Stage::HostGrant;
}
bool open(bool dm,const char *identity){return begin(dm,identity,0);}
bool find(uint32_t id,const char *identity){return id && begin(false,identity,id);}
bool choose(){Lock lock;if(!searching || state.stage!=Stage::Offer)return false;state.stage=Stage::Requested;return true;}
bool confirm(){Lock lock;if(!searching || state.stage!=Stage::Compare)return false;state.stage=Stage::Confirmed;return true;}
bool ticket(guestTable::Ticket &out){Lock lock;if(!searching || state.stage!=Stage::Granted)return false;out=handoff;return true;}
void close(){
    uint16_t conn;
    {Lock lock;conn=link;state.stage=Stage::Closed;resumable=false;}
    if(initialized){ble_gap_ext_adv_stop(0);if(conn!=nobody)ble_gap_terminate(conn,BLE_ERR_REM_USER_CONN_TERM);}
}
void describe(){
    View v;int rc,disc,adv;unsigned count,pins,turn;bool connected,acked;int face,bonus;
    {Lock lock;v=state;rc=lastError;disc=disconnectReason;adv=advertisingReason;count=connections;connected=link!=nobody;pins=passkeyRequests;turn=context[8]*256+context[9];acked=received;face=v.face;bonus=v.bonus;}
    Serial.printf("PARTY_SAVE turn=%u face=%d bonus=%d received=%d passkeys=%u\n",turn,face,bonus,acked,pins);
    Serial.printf("PARTY stage=%d dm=%d rc=%d links=%u connected=%d adv=%d disconnect=%d\n",int(v.stage),v.dm,rc,count,connected,adv,disc);
}
View view(){Lock lock;return state;}
bool vote(bool yes){Lock lock;if(state.stage!=Stage::ApproveDM)return false;state.stage=yes?Stage::Ready:Stage::Declined;return true;}
bool request(){Lock lock;if(!state.dm || state.stage!=Stage::Ready)return false;requestId=1;state.stage=Stage::Save;return true;}
bool roll(int face,int bonus){Lock lock;if(state.dm || state.stage!=Stage::Save || face<1 || face>20 || bonus< -128 || bonus>127)return false;
    state.face=face;state.bonus=bonus;state.stage=Stage::Result;return true;}
}

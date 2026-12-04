#pragma once
#include <stdint.h>
#include "guest_table.h"

namespace partyRadio {
enum class Stage { Closed, Waiting, ApproveDM, AwaitVote, Ready, Save, Result, Declined, Failed, Offer, Requested, Compare, Confirmed, Granted, HostOffer, HostRequest, HostGrant, HostVoting };
struct View {
    Stage stage;
    bool dm;
    bool wantsDM;
    char peer[16];
    uint32_t passkey;
    int face, bonus;
    char tableName[17], hostName[13];
    unsigned tableCode;
};
bool open(bool asDM,const char *identity);
bool find(uint32_t id,const char *name);
bool choose();
bool confirm();
bool ticket(guestTable::Ticket &out);
bool invite(const char *player,const char *party);
bool approveGuest();
void declineGuest();
void pollVotes();
void close();
View view();
void describe();
bool vote(bool yes);
bool request();
bool roll(int face,int sheetBonus);
}

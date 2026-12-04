#pragma once
#include <stdint.h>
namespace puckHost {
bool start(uint32_t founder,const char *name);
bool resume(uint32_t founder);
void stop();
bool active();
bool enableVenue();
bool venueEnabled();
bool transportActive();
bool following();
uint32_t turn();
uint32_t actor();
uint32_t successor();
const char *ssid();
const char *password();
const uint8_t *group();
bool admit(uint32_t id,const uint8_t *secret);
bool proposeDM(uint32_t id,const uint8_t *secret,const char *name);
unsigned ballotState();
unsigned approvals();
unsigned eligible();
uint32_t proposalId();
unsigned players();
unsigned savePhase();
uint32_t requestId();
bool recordRoll(uint32_t founder,int face,int bonus);
void tick();
unsigned receipts();
}

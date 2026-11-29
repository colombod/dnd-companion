#pragma once
#include "session_rules.h"
#include "character_fields.h"
#include <cstdint>
#include <initializer_list>
namespace session {
bool readable(uint32_t id);
State read(uint32_t id,const Build &b);
vitals::Health health(uint32_t id);
const char *commit(uint32_t id,const Build &b,Change c);
// Apply optional field edits in the same transaction as their rules change.
struct FieldEdit {uint16_t key; const uint8_t *value; unsigned size;};
const char *commit(uint32_t id,const Build &b,Change c,std::initializer_list<FieldEdit> edits);
bool readFields(uint32_t id,character::Fields &out);
bool undo(uint32_t id);
bool last(uint32_t id,Op &op);
void reconcile(uint32_t id,const Build &build);
uint32_t bondChoice(uint32_t character);
bool setBondChoice(uint32_t character,uint32_t item);
void forget(uint32_t id);
}

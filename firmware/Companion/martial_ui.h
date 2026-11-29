#pragma once
#include "book_ui.h"
#include "move_roll.h"
namespace martialui {
void reset();
bool active();
void open(uint32_t id,JsonObjectConst weapon,moves::Roll attack,moves::Roll damage);
void draw(JsonDocument &book);
bookui::Event touch(JsonDocument &book,int x,int y,int dx,int dy);
bool turn(JsonDocument &book,int steps);
void rolled(int total,int kept);
void describe(JsonDocument &book);
}

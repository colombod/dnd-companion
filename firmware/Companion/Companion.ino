#include "board.h"
#include "app.h"

void setup() {
    display_hold_dark();
    Serial.begin(115200);
    boardBegin();
    appBegin();
}

void loop() {
    appLoop();
    delay(5);
}

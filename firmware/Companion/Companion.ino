#include "board.h"
#include "app.h"
#include "usb_setup.h"

void setup() {
    display_hold_dark();
    // USB Serial/JTAG can receive a complete character file between loop iterations.
    Serial.setRxBufferSize(usbLineLimit + 1);
    Serial.begin(115200);
    boardBegin();
    appBegin();
}

void loop() {
    appLoop();
    delay(5);
}

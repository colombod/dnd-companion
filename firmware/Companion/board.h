#pragma once
#include <Arduino.h>

void boardBegin();
int wheelMovement();
bool finger(uint16_t &x, uint16_t &y);
bool pulse();
void boardStatus();
void samplePower();
String powerSummary();
bool onCharger();
bool usbHostPresent();
const char *dialCode();
int lastBatteryPercent();
extern "C" unsigned display_transfers();
extern "C" void display_hold_dark();
extern "C" void display_present_boot(unsigned percent);
extern "C" void display_set_brightness(unsigned percent);
extern "C" unsigned display_pwm_duty();

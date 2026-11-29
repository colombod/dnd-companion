#include "board.h"
#include "battery_estimate.h"
#include <Wire.h>
#include <lvgl.h>
#include <SensorDRV2605.hpp>
#include "bidi_switch_knob.h"
#include <atomic>
#include <HWCDC.h>

extern "C" void display_init();
static SensorDRV2605 motor;
static bool motorPresent;
static std::atomic<int> steps{0};
static uint32_t pulses, touches, turns;
static int touchChip = -1;
static int rail;
static bool usbHost;
static battery::Gauge gauge;
int lastBatteryPercent(){return gauge.lastPercent;}
const char *dialCode() {
    static char code[7];
    if (!code[0]) snprintf(code,sizeof(code),"%06lX",(unsigned long)((ESP.getEfuseMac() >> 24) & 0xffffff));
    return code;
}
void samplePower() {
    uint32_t total=0;
    for (int i=0;i<8;i++) total+=analogReadMilliVolts(1);
    rail=(total*2+4)/8;
    usbHost=HWCDC::isPlugged();
    gauge.sample(rail,usbHost);
}
bool usbHostPresent() { return usbHost; }
bool onCharger() { return gauge.charger; }
String powerSummary() {
    if (onCharger()) return "On charger";
    if (rail<2800 || rail>4250) return "Power ?";
    if (gauge.currentPercent<0) return "Reading battery";
    return String("~")+gauge.currentPercent+"%";
}

static void right(void *, void *) { steps.fetch_add(1); }
static void left(void *, void *) { steps.fetch_sub(1); }

static bool readTouch(uint8_t reg, uint8_t *buf, size_t count) {
    Wire.beginTransmission(0x15);
    Wire.write(reg);
    if (Wire.endTransmission(false) || Wire.requestFrom(uint8_t(0x15), count) != count) return false;
    return Wire.readBytes(buf, count) == count;
}

void boardBegin() {
    Wire.begin(11, 12, 300000);
    Wire.setTimeOut(15);
    uint8_t id;
    if (readTouch(0xA7, &id, 1)) touchChip = id;
    motorPresent = motor.begin(Wire, 11, 12);
    if (motorPresent) {
        motor.selectLibrary(1);
        motor.setMode(SensorDRV2605::MODE_INTTRIG);
        motor.setWaveform(0, 2);
        motor.setWaveform(1, 0);
    }
    knob_config_t pins{8, 7};
    auto k = iot_knob_create(&pins);
    ESP_ERROR_CHECK(k ? ESP_OK : ESP_FAIL);
    ESP_ERROR_CHECK(iot_knob_register_cb(k, KNOB_LEFT, left, nullptr));
    ESP_ERROR_CHECK(iot_knob_register_cb(k, KNOB_RIGHT, right, nullptr));
    display_init();
    analogSetPinAttenuation(1,ADC_11db);
    samplePower();
}

bool finger(uint16_t &x, uint16_t &y) {
    uint8_t data[5];
    if (!readTouch(0x02, data, 5) || (data[0] & 15) != 1) return false;
    x = ((data[1] & 15) << 8) | data[2];
    y = ((data[3] & 15) << 8) | data[4];
    if (x >= 360 || y >= 360) return false;
    touches++;
    return true;
}
int wheelMovement() {
    int n = steps.exchange(0);
    turns += abs(n);
    return n;
}
bool pulse() {
    if (!motorPresent) return false;
    motor.run();
    pulses++;
    return true;
}
void boardStatus() {
    Serial.printf("POWER rail_mV=%d source=%s chargeTelemetry=unavailable lastBatteryEstimate=%d\n",rail,powerSummary().c_str(),lastBatteryPercent());
    Serial.printf("HW lcdTransfers=%u touchID=%d touchSamples=%lu detents=%lu motor=%d pulses=%lu psram=%u heap=%u\n",
                  display_transfers(), touchChip, (unsigned long)touches, (unsigned long)turns, motorPresent,
                  (unsigned long)pulses, ESP.getPsramSize(), ESP.getFreeHeap());
}

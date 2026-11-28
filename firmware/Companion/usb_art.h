#pragma once
#include <ArduinoJson.h>

void usbArtPoll();
void usbArtDiscard();
const char *usbArtRequest(const String &op, const JsonDocument &request, JsonDocument &reply);

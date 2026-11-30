#pragma once
#include <stddef.h>

constexpr size_t usbLineLimit = 4096;
// Payload follows the "DIALCFG " prefix in a newline-delimited USB request.
void usbSetupRequest(const char *payload);

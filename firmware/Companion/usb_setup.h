#pragma once
// Payload follows the "DIALCFG " prefix in a newline-delimited USB request.
void usbSetupRequest(const char *payload);

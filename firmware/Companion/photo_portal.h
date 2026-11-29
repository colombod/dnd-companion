#pragma once
#include <WebServer.h>
#include "sheet.h"
void photoRoutes(WebServer &server);
void photoPoll();
const Sheet *getSheet(uint32_t id);
void artworkChanged();

// A successful view stays valid until the next photo poll or source request on the main loop.
struct IconPreview {
    int status;
    const uint8_t *data;
    size_t size;
    const char *message;
};
IconPreview profileIconPreview(uint32_t id, uint32_t expectedSource);
const char *resetCharacterBackground(uint32_t id);
const char *restoreLinkedPortrait(uint32_t id);

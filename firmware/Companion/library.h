#pragma once
#include "sheet.h"
#include "character_fields.h"
#include <Arduino.h>

class Library {
public:
    static constexpr int capacity = 12;
    Sheet records[capacity]{};
    int count = 0, active = 0;
    bool hasSelection = false;
    void begin();
    bool readable() const;
    int find(uint32_t id) const;
    bool save(const Sheet &sheet, uint32_t replacing = 0);
    bool readFields(uint32_t id, character::Fields &out) const;
    bool setField(uint32_t id, uint16_t field, const uint8_t *bytes, unsigned size);
    bool remove(uint32_t id);
    bool select(int index);
    const char *pickerArt() const;
    bool setPickerArt(const String &value);
private:
    uint8_t appearance=0;
};

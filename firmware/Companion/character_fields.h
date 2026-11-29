#pragma once
#include <cstdint>
#include <cstring>

// Optional fields use stable 16-bit IDs. Values belong to their feature and
// travel as opaque bytes. Missing fields occupy no space.
namespace character {
struct Fields {
    static constexpr unsigned capacity = 256;
    const uint8_t *data() const { return bytes; }
    unsigned size() const { return used; }
    void clear() { used=0; }

    static unsigned readU16(const uint8_t *p) { return p[0] | (unsigned(p[1]) << 8); }
    static void writeU16(uint8_t *p, unsigned n) { p[0] = n; p[1] = n >> 8; }

    // Wire entries are sorted and unique. Zero is reserved and zero-length
    // values are represented by absence.
    bool load(const uint8_t *data, unsigned size) {
        if (size > capacity || (size && !data)) return false;
        unsigned last = 0, pos = 0;
        while (pos < size) {
            if (size - pos < 4) return false;
            unsigned key = readU16(data + pos), length = readU16(data + pos + 2);
            if (key <= last || !length || length > size - pos - 4) return false;
            pos += 4 + length;
            last = key;
        }
        if (size) memmove(bytes, data, size);
        used = size;
        return true;
    }

    const uint8_t *get(uint16_t key, unsigned &length) const {
        unsigned pos = position(key);
        if (pos == used || readU16(bytes + pos) != key) { length = 0; return nullptr; }
        length = readU16(bytes + pos + 2);
        return bytes + pos + 4;
    }
    // A zero length removes just this field.
    bool set(uint16_t key, const uint8_t *value, unsigned size) {
        if (!key || size > capacity - 4 || (size && !value)) return false;
        unsigned pos = position(key);
        unsigned old = pos < used && readU16(bytes + pos) == key ? 4 + readU16(bytes + pos + 2) : 0;
        unsigned next = size ? 4 + size : 0;
        if (used - old + next > capacity) return false;
        // Stage before moving existing keys; value may come from this same collection.
        Fields result;
        result.used = used - old + next;
        memcpy(result.bytes, bytes, pos);
        if (size) {
            writeU16(result.bytes + pos, key);
            writeU16(result.bytes + pos + 2, size);
            memcpy(result.bytes + pos + 4, value, size);
        }
        memcpy(result.bytes + pos + next, bytes + pos + old, used - pos - old);
        *this = result;
        return true;
    }
private:
    uint8_t bytes[capacity]{};
    uint16_t used{};

    unsigned position(uint16_t key) const {
        unsigned pos = 0;
        while (pos < used && readU16(bytes + pos) < key) pos += 4 + readU16(bytes + pos + 2);
        return pos;
    }
};
}

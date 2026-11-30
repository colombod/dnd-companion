# Extending a saved character

The launch firmware stores a character summary, a book of spells and actions, and a local play session. The D&D Beyond importer populates the summary and book. A feature should put each value with the writer that owns it. For example, a new subclass might import the maximum number of uses from Beyond, remember the player's preferred damage type, and spend a use during a turn. Those three values have different lifetimes.

| Value | Where to put it | What happens on refresh or Undo |
| --- | --- | --- |
| Source attribute, such as the maximum uses | An optional named key in the MessagePack book | A successful Beyond refresh recomputes it. Check for presence before applying a rule. |
| Player choice, such as a preferred damage type | A profile field through `Library::setField` | Survives sheet refreshes and play Undo. Removing or replacing that character clears the choice. |
| Play state, such as uses spent | A session field passed to `session::commit` | The play change, its optional fields and their previous values commit together. Undo restores them together. |

## How to add a field

Local characters use the same summary, book and session stores. Their device-assigned ID stays with the entry through edits. The roll snapshot’s reserved byte is `0x51` for local characters. The book’s `local` key carries the versioned portable source object, including unknown optional fields. Setup validates the new book, writes and reads back the inactive bank, then commits its pointer. An ordinary edit does not write a session or Undo bank. A stale editor must reopen the saved character before applying a different file. [Portable format and examples](LOCAL-CHARACTERS.md)

Keep the 1,068-byte launch picker summary and 416-byte session core fixed. Keep the meaning, order and representation of their existing fields. The build checks their sizes. New book keys can share schema 8. Increment `casting::importRevision` when a feature needs a full import to populate them. Extension-aware firmware can play the known parts of a newer revision of schema 8. It asks for a firmware update before it would replace a book produced by a newer importer.

Give each optional profile or session field a permanent nonzero 16-bit ID in its own store. Record the ID, value encoding and missing-value behavior here when the first feature uses it. Neither store has allocated a production ID yet. Encode integers explicitly and keep values independent of C++ struct padding. Allocate a new ID when a value's meaning changes. Reading an absent field returns no value. A zero-length edit deletes only that field.

For a play transaction, validate the feature's rule first. Pass its edits together with the core action, for example `session::commit(id, build, change, {{fieldId, value, length}})`. Use `Op::Feature` for a validated change that touches only extension state. Read with `session::readFields` and `Fields::get`. An unrelated cast, rest or refresh preserves unknown fields. A feature whose rules require a reset on a rest must implement that reset and qualify which older firmware may edit the character.

## What goes on flash

Each field is a little-endian ID and byte length (two bytes each), followed by its opaque value. Entries are strictly ordered by ID. Each set fits in 256 bytes **including** entry headers. Malformed, duplicate, unsupported-format and oversized data fail validation. A failed edit or full store leaves the last committed data available.

- Profile fields occupy one optional NVS blob per character, under `x<id>` in `dnd-library1`. The four header bytes are `C F P 01` (the last byte is numeric). The entry stream follows. An empty set needs no NVS key.
- Session banks keep the launch core. If the current state or its Undo snapshot has fields, the core is followed by `C F X 01`, the two stream lengths as little-endian 16-bit numbers, then the current and previous streams. Maximum bank size is 936 bytes. The checksum covers the complete bank. Firmware verifies the inactive file before it switches the existing NVS selector.
- With both streams empty, the writer emits the original 416-byte bank. Existing characters require no conversion on startup.

## Compatibility boundary

Software with the extension reader can edit fields it understands and preserve other valid fields byte-for-byte. An older reader cannot safely apply a rule whose behavior depends on an unknown field. Changed rule semantics, required fields, a new envelope version or larger budgets need an explicit compatibility decision and release-pair tests.

Released **0.1.11** reads and writes the original core and ignores the separate profile key during ordinary play. It cannot play a session with an extension trailer. Its writer refuses that bank and leaves its contents intact for extension-aware firmware. An update that starts using session fields must account for that boundary before it offers restore to 0.1.11. [Firmware update qualification](FIRMWARE-UPDATES.md)

## Reproduce the checks

After preparing the pinned firmware dependencies, run the format test from the repository root.

```sh
c++ -std=c++17 -Itools/test_support -I.build/libraries/ArduinoJson/src \
  tools/check_character_format.cpp firmware/Companion/library.cpp \
  firmware/Companion/session_store.cpp -o .build/check_character_format
.build/check_character_format
python3 tools/check_restore_pair.py v0.1.11 HEAD
python3 tools/check_restore_pair.py HEAD HEAD
```

The first executable uses two synthetic imports and the production catalog and session writers. The pair test compiles each revision separately, carries the stored bytes between fresh processes, and checks both characters and Undo. Using the candidate on both sides exercises an extension-aware client that encounters an unknown field. A board build and physical update qualification cover the ESP32 and the installer separately.

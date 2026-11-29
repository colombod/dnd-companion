# Party Mode design

Planned for a future release. Implementation begins when two Waveshare ESP32-S3-Knob-Touch-LCD-1.8 dials are available. The first milestone is two players at one table, offline, using their own saved characters.

## Starting a session

A player opens **Party → Create** and gives the party a name. A second opens **Join**. Both dials show the same short pairing code and the two character names. Each player confirms on their own dial. **Saved parties** can hold more than one group, for example a Tuesday campaign and a weekend one. Only one party is active at a time. The roster shows each member’s active character and whether their dial is nearby.

Give each party its own persistent ID. Inside it, key each member by their board’s stable Bluetooth identity. Verify the peer through a bonded, encrypted handshake before trusting that identity. Use the factory-derived Bluetooth interface address on the S3 and validate its relationship to the Bluetooth stack’s identity on the target build. A rotating advertising address, character name, USB port or Wi-Fi SSID cannot identify a returning member. Discover with a short-lived join advertisement. Exchange the stable ID inside the authenticated connection. [Espressif MAC address allocation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/misc_system_api.html#mac-address) · [Espressif BLE security](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/ble/ble-security.html)

Persist the roster, party names, active party ID and opt-in setting alongside the bond store. A normal restart recalls the last party on both dials and reconnects known peers when Party Mode is enabled. Switching characters updates the visible name. Pending offers stay bound to the original character. Pausing discovery keeps the saved party. **Forget party** removes that roster after confirmation; keep the peer bond if another saved party still uses it. A replacement board pairs as a new member. Confirm usable party and member limits against measured storage and radio performance.

## Casting and passing things

| Player action | On the sender’s dial | On the recipient’s dial |
| --- | --- | --- |
| Cast normally | **Cast** always works as it does in solo play, including with Bluetooth off. | No interaction required. |
| Cast a targeted spell | An optional **Choose party member** opens a round picker. Tap names, see the count, swipe up to the same preview. The normal cast stays available for unpaired allies, enemies or mixed targets. | See caster, spell and effect. Accept or decline an offered effect. |
| Bless or inspire | Show eligible targets, target count at the chosen slot level, concentration if applicable, and the sender’s resource cost once. Bardic Inspiration uses the giver’s die and feature edition. | **Accept** adds a received effect using the existing roll reminders. Name the source and show when it can apply or expire. |
| Heal an ally | Preview the spell or potion and its cost. Resolve healing dice once. Send that result to the chosen ally. | Confirm the amount. The local Health engine caps HP and handles zero HP or stability. |
| Hand over an item | In **Pack**, choose a transferable item, quantity and recipient. Preview the remaining stack. Passing a potion and administering it are separate actions. | Preview the incoming stack and accept. Received scrolls retain their identity and available casting data. Unmapped items can be recorded as local inventory for table resolution. |

Self-only spells omit the party picker. Area spells, attacks, saving throws and unusual target restrictions stay under table control unless their rules are mapped. An area may offer an optional reminder without treating its occupants as individual spell targets. Physical proximity over Bluetooth cannot establish game distance, line of sight or eligibility. Spell and item changes stay on the participants’ dials. D&D Beyond receives no writes.

## Reconnection and ownership

* Each dial owns its character’s save. A message proposes an effect or exchange. A local player and the common rules engine decide what to record. Share only the fields needed for that action.
* Use a versioned envelope with party ID, sender and recipient board and character IDs, transaction ID, operation and rules payload. Persist outstanding offers and accepted receipts. Delivering the same ID twice must never spend a second slot, grant another item or heal twice.
* A confirmed cast spends its cost once even if a recipient declines or leaves. Track acceptance separately for each target of a multicast spell. Ending concentration sends an update tied to the original casting. Show an offline ally’s pending status and support a manual ruling when they return.
* For an item handoff, reserve the quantity on the sender before offering it. The receiver persists acceptance and the incoming item together. Acknowledgement completes the debit and releases the reservation. On reconnect, reconcile the recorded decision before retrying or releasing a reservation. A timeout alone cannot prove rejection. An agreed return uses a new, linked transfer. One-sided Undo cannot silently duplicate stock.
* Negotiate supported operations on reconnect. If a peer cannot interpret a payload, show why and leave its character unchanged. Firmware update, library refresh and device setup must leave pending operations recoverable.

## Implementation and acceptance

1. With two boards, prototype discovery, code confirmation, encrypted reconnection and recall of two named parties. Start with a BLE central and peripheral pair using the NimBLE host available for the project’s locked core. Establish what happens when the host leaves. Measure the practical party size before offering multi-peer support. Wi-Fi and BLE share the S3’s 2.4 GHz radio. [Waveshare board](https://www.waveshare.com/wiki/ESP32-S3-Knob-Touch-LCD-1.8) · [Espressif NimBLE](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/bluetooth/nimble/index.html) · [RF coexistence](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/coexist.html)
2. Add an optional target chooser to the existing cast preview and prove a no-party cast takes the same number of steps. Start with a single-target heal and received Bardic Inspiration, then add Bless, mixed targets and concentration ending. Test 2014 and 2024 cases against the [supported rules](RULES.md).
3. Add consumable transfers through the Pack transaction engine. Model item conservation, duplicate delivery and crash recovery in Lean. Replay persisted messages in host tests with lost acknowledgements, duplicate offers, rejection and restart at each transaction boundary.
4. On the two physical dials, power each one off separately with an offer pending and with an acknowledgement missing. Confirm the same party returns and compare both inventories, HP, slots and effects. Switch party and character and verify isolation. Repeat while refreshing a sheet on Wi-Fi. Measure free internal heap, frame timing, power use and release app size against the 3 MiB OTA slot. Require a measured fit and a working Previous firmware route before shipping.

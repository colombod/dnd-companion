# Party Mode design

Design preview for a future release. A party is a saved table of players. Two boards are enough for the first Bluetooth experiment. Qualifying group delivery requires at least three real boards, including an unselected observer.

## A night with the Lanterns

![Nine round-screen concept sketches. Orphen hosts Igrisbaldo, Vesper and Ember. After a reboot three are present. Orphen casts Bless on Igrisbaldo and Vesper. Vesper receives the pending offer on return.](screens/party-flow.webp)

1. **Create and join.** Orphen opens **Party → Create party → Lanterns → Invite nearby**. Igrisbaldo, Vesper and Ember each tap **Join party** to become discoverable. Orphen taps each open guest in **Invite nearby**. For each join, the host and that guest compare a fresh short code and both confirm. Guests need one introduction to the host. After the membership is saved on both sides, the host distributes the updated roster. Four names appear under Lanterns. A rejected or interrupted join never shows Ready.
2. **Rejoin after a break.** Orphen restarts. All four names return from storage. Presence starts empty and fills as each guest reconnects and authenticates. In the sketch Igrisbaldo and Ember have returned. Vesper still shows **Offline**. Guests can play locally while the host is away. For this design the host coordinates group delivery; host failover is outside this milestone.
3. **Choose whom to bless.** Orphen can cast directly and manage targets at the table, or tap **Choose targets**. Tap names to toggle them, use **At table** for other creatures, then **Done** to return to the preview. Swipe up to cancel picker edits. Orphen chooses Igrisbaldo and Vesper, two of three possible targets at level 1. Vesper is a known party member at the game table whose dial is offline. Orphen can keep him selected. Bluetooth presence does not decide tabletop range.
4. **Cast once.** The preview names both targets and shows the slot count going from two to one. One confirmation records concentration, the debit and two addressed offers together. Igrisbaldo taps **Track Bless**. Ember receives no offer, sees no prompt and gains no reminder.
5. **Catch up.** Vesper reconnects without entering another code. If Orphen still confirms that cast is active and Vesper has the same character open, Vesper can track or decline it. Ending concentration first makes the old offer ineligible. A duplicate confirmation or receipt never spends another slot. The host shows each selected player’s response independently.

In 2014 and 2024 Bless has a 30-foot range, takes concentration for up to one minute, and permits three creatures with a first-level slot, plus one per higher slot level. Use the character’s existing casting engine for casting time, components, slot and edition rules. A tabletop round or player-confirmed end advances duration; a minute spent discussing tactics is not a minute of game time. Distinct overlapping Bless casts retain their sources but never supply two Bless dice to one roll. [2014 spell rules](https://www.dndbeyond.com/sources/dnd/basic-rules-2014/spells) · [2024 spell rules](https://www.dndbeyond.com/spells/2618933-bless)

## Acceptance contract

| Preconditions and action | Observable result |
| --- | --- |
| Fresh boards, opt-in enabled, matching code, both confirm | One shared party identity and one membership per board. A retry adds no duplicate. A one-sided confirmation never displays Ready. |
| Two saved parties, restart with the second selected | The same roster opens offline. A verified member reconnects without another code. A stranger, wrong party or missing bond cannot become Ready. With Party paused, the roster survives and the radio does not search for it. |
| Legal level-1 cast with two remaining slots, no party selected | One ordinary confirmation leaves one slot and concentration on Bless; zero outgoing offers. Cancel before confirmation leaves both unchanged. |
| One named ally and two table targets at level 1 | Preview shows 3/3. A fourth target or duplicate selection cannot be added. Level 2 allows four total. A known ally who goes offline stays labeled pending, or can be removed before confirmation. |
| Invalid casting prerequisites or no slot remaining | Cast cannot commit. No offer, debit or new concentration. A retry of a committed cast uses its saved transaction ID. |
| Correct recipient accepts, then reboots before acknowledging | One durable decision and at most one applicable Bless bonus. Replay resends the same receipt. A different active character cannot accept the old offer. |
| Sender ends concentration before delivery, or either dial reboots offline | Keep a terminal record keyed to that cast. A delayed offer cannot revive it. After losing contact mark status unverified; require current caster confirmation or explicit table adjudication before applying a stale reminder. |
| First input wakes a dimmed screen during an offer | Restore the preview at saved brightness. A separate deliberate tap confirms; turning the dial only browses in a picker. |
| Four saved members, host reboots, guests return in any order | Membership survives. Each authenticated reconnect adds presence without displacing an earlier guest. |
| Orphen has two slots and selects only Igrisbaldo and Vesper | One slot remains, concentration points to this cast and exactly two addressed offers exist. Ember's reminder journal stays empty even if the transport misroutes an envelope. |
| Selected Vesper reconnects while the cast remains active | Retrying the confirmed cast and delivering duplicate offers produces one receipt for Vesper. A guest who remains offline stays pending. |

**Desktop evidence.** Lean 4.24.0 checks [the transition model](../rules/Party.lean). For any successful cast the new offers are exactly the selected list mapped to the cast ID, with no duplicate targets. Slot debit and concentration happen once; repeating the same confirmation leaves that state unchanged. An issued offer delivered to an unselected dial leaves its receipt unchanged. The presence proof checks that authenticating one member preserves the presence of every other member.

Run `python3 tools/check_party_table.py` for [the four-dial simulation](../tools/check_party_table.py). It reopens independent stores for each guest and the host, interrupts the caster transaction, retries it, then tries every subset of the three guests in every reconnect order (48 scenarios). It inspects exact outbound and received addresses and deliberately misdelivers and duplicates messages. Run `python3 tools/check_party_flow.py` for [72 additional receiver crash, decline and concentration-end orderings](../tools/check_party_flow.py).

**Assumptions.** Identity and party membership have already been authenticated; the ordinary spell engine has approved the cast. Eventual receipt requires the selected dial and coordinating host to reconnect while the cast is active and retry. The four-dial simulation uses one character per board and one active cast. BLE authentication, distributing roster revisions, actual flash atomicity and real-device delivery are hardware qualification work.

### Reproduce the desktop checks

From the repository root, use Python 3.10 or later with assertions enabled and the Lean toolchain pinned in `rules/lean-toolchain`.

```sh
(cd rules && lean Party.lean) || exit 1
for suite in flow table relay invite switch name; do
  python3 "tools/check_party_${suite}.py" || exit 1
done
```

The five counted suites cover 192 simulated scenarios. The sixth checks the name editor. These programs exercise design models with synthetic identities and data. They assume an authenticated sender and an atomic local save. Healing, inspiration and inventory transfers are proposals beyond the checked Bless flow.

### Hardware qualification pending

All rows below are pending on physical Waveshare ESP32-S3-Knob-Touch-LCD-1.8 dials. The sketches are host renders. Party Mode has no released firmware implementation.

| Dials | Test at the table | Evidence to capture |
| --- | --- | --- |
| 2 | Open and close invitations, compare codes, decline, then join and reconnect after power-off. Repeat with Wi-Fi active. | Both screens show the intended peer. Only confirmed membership survives. Record discovery and reconnect times. |
| 2 | Browse, cancel and confirm a saved party switch; power off immediately before and after confirmation. Interrupt casting, receiving and acknowledgement separately. | Last confirmed party reopens. Compare saved slot, concentration, pending offer and recipient receipt on both boards. Check that waking or swiping across a control never confirms it. |
| 3 | Two hosts invite the same guest. Decline one, join the other and reboot with both hosts nearby. Separately, cast with one selected ally and one unselected observer. | Host labels and codes stay distinguishable on glass. Only the active party reconnects. Only the selected ally sees the offer. |
| 4 | A guest casts through a host to two selected allies. Disconnect one ally and restart the host, then replay while the cast is live and after it ends. | Only the caster spends a slot. Each selected ally can accept once. The unselected host gets no spell prompt. An ended cast cannot reappear. |
| Under load | Exercise radio, touch and rendering together during reconnect and Wi-Fi activity. | Record build ID, board count, free internal heap, touch latency, power and app size against the 3 MiB OTA slot. Use measurements to choose a supported party size. |

## Starting a session

A player opens **Party → Create** and gives the party a name. Each guest opens **Join party**. The host and that guest compare an invitation code and confirm on their own dials. Repeat for every guest. **Saved parties** can hold more than one group, for example a Tuesday campaign and a weekend one. Only one party is active at a time. The roster shows each member’s active character and whether their dial is nearby.

Give each party its own persistent ID. Inside it, key each member by their board’s stable Bluetooth identity. Verify the peer through a bonded, encrypted handshake before trusting that identity. Use the factory-derived Bluetooth interface address on the S3 and validate its relationship to the Bluetooth stack’s identity on the target build. A rotating advertising address, character name, USB port or Wi-Fi SSID cannot identify a returning member. Discover guests through short-lived opt-in advertisements. Exchange the stable ID inside the authenticated connection. [Espressif MAC address allocation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/misc_system_api.html#mac-address) · [Espressif BLE security](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/ble/ble-security.html)

Persist the roster, party names, active party ID and opt-in setting alongside the bond store. A normal restart recalls the last party on both dials and reconnects known peers when Party Mode is enabled. Switching characters updates the visible name. Pending offers stay bound to the original character. Pausing discovery keeps the saved party. **Forget party** removes that roster after confirmation; keep the peer bond if another saved party still uses it. A replacement board pairs as a new member. Confirm usable party and member limits against measured storage and radio performance.

## Create, join or manage with one hand

![Concept screens for a suggested party name, wheel-based custom name, invitation code, host roster, guest casting and receipt.](screens/party-guest.webp)

**Create.** Tap **Party → Create party**. The dial proposes a readable name such as *Lanterns*. Tap **Create & invite** to use it immediately, or turn for another suggestion. A party gets a stable ID, so renaming it or meeting another party with the same name leaves membership intact.

**Custom name.** Tap **Custom name** for a blank draft; Rename starts with the saved label. Turn the ring through a wrapping character strip, then tap the large center **Add** target. Turning previews the next character. Tap **Aa/123** to cycle lowercase, uppercase and digits/punctuation. **Space**, **Delete** and **Done** have separate touch areas. Done returns a nonblank draft to the creation preview, or saves a rename. Swipe up discards the current editor draft. Start with a 20-character limit and these Latin input sets for the prototype. A native-speaker and on-glass test should determine expanded language sets and entry speed.

**Guest discovery.** Tap **Party → Join party**. This turns on **Open to invites** for a proposed 60 seconds and shows a countdown and **Stop**. The guest advertises a Questwheel BLE service and a temporary encounter token. The host taps **Invite nearby**, sees only open, compatible guests and taps the intended guest. For similar entries, show a short visible dial code on both the guest screen and discovery row. Avoid publishing a character sheet or stable board identifier in the advertisement. The discovery code helps identify a dial; the fresh confirmation code comes from the subsequent authenticated handshake.

**Accept.** The guest sees *Ember invites you to Lanterns*. Both players compare and confirm the handshake code. Only after both saves reconcile does the new member appear Ready. During the discovery window, keep up to two distinct invitation cards. Keep the current card in place when another arrives. Swipe sideways or turn to browse; tap **Decline** to dismiss only that host and party for this window. Keep the other card available. Tap **Compare code** on the intended card to start its handshake. Completing the join closes discovery and clears any remaining cards. Expiry closes discoverability. Reopening generates a fresh encounter token. On reboot the dial can reconnect to the saved host privately while remaining closed to new invitations. Distinct nearby parties get separate rosters. Measured discovery time and iOS/phone setup coexistence remain hardware checks.

**Two parties at one table.** Orphen sees *Birch invites you to Tides · host dial 38* and *Ember invites you to Lanterns · host dial 74*. Show the inviting host’s short dial code on both the invitation and the host’s own screen so players can distinguish identical names; final confirmation uses the handshake code. Orphen declines Tides. Lanterns remains available without another scan. After he joins Lanterns and restarts, his dial recalls the saved host and party IDs. It waits for Ember if she is offline, even when Birch is nearby. A fresh invitation requires explicitly reopening discovery. The [two-host desktop simulation](../tools/check_party_invite.py) exercises both arrival orders, either party choice, both reconnect orders and duplicate labels, then reloads membership from disk.

**Manage.** Tap **Party** again for the current roster. Tap a name for member details, swipe sideways or turn for another page, swipe up to return. Hosts have **Invite nearby**, **Rename** and **Remove member**; guests have **Leave party**. Removal and leaving each require a separate named confirmation. Pausing Party stops discovery and delivery while preserving the roster. Rejoining a saved party needs zero typing and zero taps when it is already active.

### Switch campaigns deliberately

Joining a second party saves its membership and keeps the current campaign active. In **Party → Saved parties**, turn the wheel or swipe sideways to browse. Tap *Lanterns* to review **Switch from Tides to Lanterns?** Show the two host names and explain that pending Tides offers stay with Tides. Tap **Switch to Lanterns** to commit. **Stay in Tides** or an upward swipe cancels. A spin on the confirmation screen cannot change its destination. Choosing the already active party needs no confirmation.

On confirmation, persist the active party, clear live presence and reconnect only to its saved host. Switching campaigns does not spend a slot or end concentration. Suppress delivery from the inactive campaign. Even if Vesper belongs to both rosters, his Lanterns session cannot receive a Tides offer. On returning to Tides, check that the original cast is still active before retrying.

[Campaign-switch simulation](../tools/check_party_switch.py) exercises both campaigns as the destination, both wheel directions and all eight subsets of three eligible allies. It reloads the saved picker state from disk before and after confirmation and exercises stale offers while the original cast is still live.

## When the caster is a guest

Ember hosts Lanterns. Orphen casts from his own spell screen. Igrisbaldo and Vesper each see **Bless from Orphen**. Hosting needs no tap during a cast. Orphen alone changes from two slots to one and starts concentration. Ember stays at two slots with no concentration or reminder unless explicitly targeted. When targeted, hosting and accepting the spell are separate roles.

The caster journals the cost and addressed offers. The host authenticates the submitting guest and queues each envelope under its original party, caster, cast, recipient and character. It can retry delivery after restart. An offline target waits; reconfirm the cast is live with the caster before delivery. Recipients deduplicate their own receipts. An unselected host necessarily processes the routing envelope; it gets no player-facing effect.

[Guest relay simulation](../tools/check_party_relay.py) rotates all three guests as eligible casters, with all eight subsets of the other players for each. It checks host restart, authenticated resubmission, delayed and duplicate delivery, host-as-target, sender attribution, and slots/concentration on all four dials. [Lean](../rules/Party.lean) checks caster-local updates and preservation of envelope fields across successful relay. [Name-entry](../tools/check_party_name.py) and [invitation](../tools/check_party_invite.py) interaction models exercise cancellation, character selection, timeout and consent. These sketches assume authenticated connections; usability, BLE advertisement privacy, concurrent scanning and on-device persistence remain to qualify.

## Casting and passing things

| Player action | On the sender’s dial | On the recipient’s dial |
| --- | --- | --- |
| Cast normally | **Cast** always works as it does in solo play, including with Bluetooth off. | No interaction required. |
| Cast a targeted spell | An optional **Choose targets** opens a round picker. Tap names, check the count, then tap **Done** to keep the selection. The normal cast stays available for unpaired allies, enemies or mixed targets. | See caster, spell and effect. Accept or decline an offered effect. |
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

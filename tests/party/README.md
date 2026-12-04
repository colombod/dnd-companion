# Party protocol acceptance

Party is a development preview. Release builds omit its sheet navigation, party labels and saved-network activation. The public installer and player guide follow the published release. On promotion, use the released tag to update the guide, gesture map, screenshots, install assets and Wi-Fi manifest together.

## Run the regressions

Use Python 3.12+ with `tools/party_peer/requirements.txt` installed. Install Lean through elan using the repository pin, then run from the repository root.

```sh
(cd rules && elan toolchain install "$(cat lean-toolchain)")
python tests/party/regression.py
```

The runner checks every Party model and PrivateSave with warnings treated as errors, compares all 22,520 two-to-eight-seat decisions of the production removal ballot against the executable Lean oracle, then exercises the simulated dials and peer implementation. A failing subprocess fails the suite. The Party protocol PR check runs on changes to the firmware, models, tests or peer. The Docker workflow retains its own triggers.

| Rule to protect | Formal specification | Regression that can catch an implementation error |
|---|---|---|
| Join, recall, selected targets and relay | Party | Invitation, switch, relay and recovery scenarios |
| Binding a role to a roster and getting unanimous DM approval | PartyDMRole, PartyUnanimous | Missing, stale, declined or duplicate votes in the simulator and private-network hardware replay |
| Initiative, targeted saves, public prompts and private rulings | PartyDM | Guest DM with separate persistent stores and reordered replies |
| No double spending and interruptible portraits | PartyTransfer, PartyPortraitBudget | Independent-process crashes and interrupted image transfers |
| Majority election, 4–4 partition, stale terms and checkpoint handover | PartyConsensus | A specification for future host succession. Physical failover and vote persistence across partitions are open. |
| Exactly one accepted save for a request | PrivateSave | Real USB-driven roll, real Wi-Fi loss, duplicate response, restart before acknowledgement and duplicate acknowledgement |

The election theorem assumes a single committed roster and one durable vote per board and term. It does not establish elections across competing roster revisions, automatic recovery in every partition or network timing. A private-table DM proposal includes the founder and all retained player seats, including disconnected seats. The founder approves on the dial. Desktop players inspect the candidate and vote from their authenticated seat. A player's first vote is final. A decline closes the proposal and a retry has a new proposal number.

## Recorded hardware scenarios

Use a backed-up test dial on the corresponding development build and the correct main-processor USB port. Keep evidence, credentials and ledgers under ignored `.local/`. Compile the association helper using the [Mac peer instructions](../../tools/party_peer/README.md). Each script accepts `--help`. Supply the character ID and the known port from your own fixture. Provide a Mac Wi-Fi interface and its original saved SSID. A wired connection can keep the workstation online.

| Given | When | Then | Executable |
|---|---|---|---|
| A Mac hosts a new campaign on a shared LAN | The puck finds, joins and confirms it, then reboots | The sheet reopens, the host authenticates the saved seat with Bluetooth disabled | `join_hardware.py --host mac` |
| A founder has a local party and an available player seat | The Mac player joins the puck AP, then the puck reboots | The same seat authenticates, AP-only, with zero Bluetooth connections after boot | `join_hardware.py --host puck` |
| A puck hosts a private party with one enrolled guest and no DM | The guest explicitly leaves, the founder admits the DM, rolls a Dexterity save, then the Mac Wi-Fi radio is switched off before collection | On return, two public replies produce one durable ruling. Duplicate acknowledgements succeed, and the private adjustment stays on the Mac | `radio_hardware.py` |

For a repeat from a clean start, use a disposable fixture restored to these preconditions. The save scenario intentionally changes membership. Run the save scenario with the fixture values below.

```sh
python tests/party/radio_hardware.py --port "$DIAL_PORT" --character "$FOUNDER_ID" \
  --founder-name "$FOUNDER_NAME" --interface en0 --restore-network "$PREVIOUS_SSID" \
  --party Lanterns --name Mira --leaving-ticket .local/fixture/player.json \
  --associate .build/mac-associate --out .local/private-save/new-run
```

### Physical qualification

One Waveshare ESP32-S3 and a bonded Mac ran development build `a7d2b5022`. The former guest left over authenticated UDP, then the founder approved the new DM through the normal on-dial touch handler. The Mac and puck exchanged game messages over the puck AP. The puck recorded the roll before the Mac radio was disabled and reported zero associated stations. After Wi-Fi rejoined, the persisted public roll was 3 + 2. The DM's local −4 adjustment yielded 1 against DC 15. After reopening SQLite, a second fetch returned identical public values and inserted no second result. Two acknowledgements left the request delivered. The public packet bodies were checked against the wire schema. Private fixture traces and keys stay local.

Release qualification still needs the advertised party size on independent radios, unanimous admission across independent player pucks, safe roster changes during partitions, host succession and user-facing recovery. The single-host Dexterity exchange has a narrower scope than the design.

### Unanimous private-table DM admission

Run `unanimous_hardware.py` with the same USB port, founder character, Mac Wi-Fi interface, original network and association helper as the save scenario. Supply `--player Ember --dm Mira --player-ticket PATH --party Lanterns --out NEW_PRIVATE_DIRECTORY`. If a prior run finished with an active DM, supply that DM's ticket via `--prior-dm` to explicitly leave before forming the roster. The scenario reuses Ember's original identity. It writes the new DM ticket privately.

| Given | When | Required observation |
|---|---|---|
| The founder and one retained guest form the roster | Founder approves a DM candidate and repeats the tap | Candidate sees 1 of 2, receives no credential and cannot request a save |
| The candidate is waiting | Guest declines, then sends a late approval | The candidate observes the decline and the closed proposal stays declined |
| A fresh proposal has the founder's vote | Guest Wi-Fi turns off, then the guest reconnects | The puck sees zero stations; the same proposal still needs the guest |
| The guest is back | An old proposal vote arrives, then the guest approves the current proposal twice | The old vote cannot grant authority; the new proposal closes at 2 of 2, and the DM authenticates |

The founder uses the Waveshare screen. The retained player and candidate use separate authenticated Mac peer identities. One Mac supplies their physical radios. This fixture exercises authenticated player voting over the puck AP and candidate admission over BLE. Additional Waveshare player devices and full-table radio capacity have separate qualification.

On build `fe189159d`, proposal 1 ended after Ember declined. Proposal 2 stayed at 1 of 2 after a repeated founder tap, complete loss of the Mac Wi-Fi station, and Ember's authenticated rejoin. A delayed vote for proposal 1 was rejected. Two approvals from Ember yielded one grant at 2 of 2. Mira authenticated after the grant; the on-dial roster still contained Ember. The test restored the Mac's original Wi-Fi address.

### Full table, one puck and one Mac

Run `full_table_hardware.py` with the former DM and Ember's private tickets, the founder ID and name, and the Mac network/USB arguments shown by `--help`. The first run enrolls five more guest identities. Use `--saved-roster FIRST_RUN_DIRECTORY` and the latest DM ticket to repeat with the persisted six guests after a firmware change. Always use a new private output directory.

The scenario gives each Mac player a separate process and seat key. Ember's process exits after the founder votes. Five other players approve and replay their votes while Ember is absent. At six of seven, the candidate has no admission credential and a protected DM command must time out. A new Ember process opens the original ticket, checks the same proposal and votes. Only then can Mira authenticate as DM. The Lean theorem quantifies over any missing voter among seven, including retries, disconnects and rejoins. This qualifies seat identity, consent and application recovery over a real puck AP. Six Mac processes share one Wi-Fi station.

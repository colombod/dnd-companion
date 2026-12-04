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
| Binding a role to a roster and getting unanimous DM approval | PartyDMRole | Missing, stale, declined or duplicate votes in the role simulation |
| Initiative, targeted saves, public prompts and private rulings | PartyDM | Guest DM with separate persistent stores and reordered replies |
| No double spending and interruptible portraits | PartyTransfer, PartyPortraitBudget | Independent-process crashes and interrupted image transfers |
| Majority election, 4–4 partition, stale terms and checkpoint handover | PartyConsensus | A specification for future host succession. Physical failover and vote persistence across partitions are open. |
| Exactly one accepted save for a request | PrivateSave | Real USB-driven roll, real Wi-Fi loss, duplicate response, restart before acknowledgement and duplicate acknowledgement |

The election theorem assumes a single committed roster and one durable vote per board and term. It does not establish elections across competing roster revisions, automatic recovery in every partition or network timing. The current private-network firmware supports the founder as sole voter for DM admission. It refuses a DM grant while another player seat is present.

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

Release qualification still needs the advertised party size on independent radios, unanimous admission with multiple actual voters, safe roster changes during partitions, host succession and user-facing recovery. The single-host Dexterity exchange has a narrower scope than the design.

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

### Host loss between roll delivery and acknowledgement

Run `host_drop_hardware.py --help` in the party peer environment. Start with the approved DM's ticket, the full six-guest roster on Orphen's host, three saved sheets and no pending save. Supply the verified main processor port, MAC, build, association helper, esptool, original Mac network and a fresh private evidence directory. The test rolls a Dexterity save and records it on the DM before stopping the host in ROM. It verifies that the old endpoint disappears, restarts the same processor, then checks the replay and acknowledges it. This does not flash firmware.

The separate Lanterns examples in `rules/PartyConsensus.lean` exercise taking over with four and five of eight votes, a stale checkpoint, the original turn and a duplicate commit. A working radio handoff still requires a guest to recover the committed checkpoint and electorate, host the successor network, and fence the original host on rejoin.

Build `1d6348867` on one Waveshare and a Mac recorded request 1 as a 14 with a +2 sheet bonus. The Mac received it before acknowledgement. With the puck held in ROM, the party endpoint stopped responding. After restarting Orphen and reconnecting Mira, the result was identical and the reopened DM ledger treated it as a duplicate. The dial reported delivery and three sheets, and the Mac recovered its prior Wi-Fi address. No successor served traffic during this physical run.

### Takeover during an unacknowledged roll

`takeover_hardware.py` exercises the development firmware, six Mac player seats and a guest DM. Use its `--help` for the ticket order and the same radio, backup and restoration prerequisites as the host-drop scenario. It needs eight admitted seats, an active DM and a founder on the character sheet. Save tickets and generated journals privately.

| When | Acceptance check |
| --- | --- |
| Mira nominates Ember for turn 4 and Orphen rolls | Each member receives a puck-authenticated checkpoint with the same party, turn owner, roll and frozen electorate. Mira's adjustment and DC stay in her own ledger. |
| The physical founder stops before acknowledgement | Each voter checks reachability before persisting its decision. Votes bind to one nominee and one checkpoint. Four distinct proofs plus duplicates leave the result unavailable. |
| The fifth distinct seat votes | Ember serves the original turn and roll while Orphen is still offline. Restarting Ember recovers that result from disk. |
| The original Wi-Fi link returns | Ember presents the majority certificate. Orphen persists his player role and returns his stored roll. Ember reconciles it before acknowledging. Both repeats and a second reboot leave a single result and the original turn. |

The trial exercises **game coordinator** succession. During the outage the independently credentialed Mac seats exchange UDP datagrams on loopback. On return the puck supplies the Wi-Fi access point and Ember serves as game coordinator. This does not qualify moving the access point between radios.

The standalone peer tools are `tools/party_peer/standby.py` (prepare, replicate, vote) and `tools/party_peer/succession.py` (serve and reconcile). The DM prepares a specific turn and nominates one admitted player. Capture its checkpoint after the roll. The incumbent fences gameplay mutations at that boundary, including while isolated. If replication has not finished, the successor cannot reconstruct a missing roll. The scope is recovering this turn; continuous multi-turn replication, discovery of a replacement AP and electing a replacement with no prior nomination remain outside this implementation. The normal installer and stable OTA feed are unchanged.

Hardware result on development build `34d324424`: Orphen rolled 16 + 2 on turn 4, request 2. Ember's fifth distinct approval made that result available while the puck was held in ROM. After both services restarted, the automatic return handshake left the puck reporting follower, Ember as leader, turn 4, Orphen as actor and the save acknowledged. Replayed votes and reconciliation left one recorded result in each of Ember's and Mira's private databases. A new save request to the displaced host timed out. The final USB readback showed Orphen on his sheet, three characters and one saved network. Credentials, full backups and player databases were excluded from the repository.

### Open election before a roll reaches another player

Run `open_election_hardware.py --help` for the one-puck/Mac acceptance scenario. It uses an already configured venue network on the **dial** and independent loopback peers on the Mac. It never starts Internet Sharing, changes a Mac association, or replaces a route. The private working directory contains seat credentials and must stay off Git.

Mira opens a turn with its actor and save request. All seven remote seats can cache the electorate and candidate-specific commitments while the save is still pending. The cache contains no die value. After the founder drops, the seats discover available candidates and prefer the lowest reachable eligible ID. Each seat persists one choice for the party and epoch. A candidate can serve game actions after five distinct endorsements. A partition or split vote can leave the election waiting.

Mira can advance initiative and open a new save for its actor. The player submits the roll with a seat-specific key. Repeating either operation leaves one action. Orphen's older request keeps its own identity when later turns advance. Its result stays pending until a device that still holds it authenticates and returns it. Permanent loss of its sole copy leaves that action unresolved.

Use `tools/party_peer/open_election.py` for prepare, replicate, vote, status, advance, ask and roll. Start a candidate using `succession.py` with its own ticket, checkpoint, wrapped key and database. Use the same private state directory on restart. Ask and roll use the same turn, actor and request ID. The DM retains the ruling and any private modifier.

**Private Wi-Fi.** The recovery SSID is the original party SSID with `-R` appended. An admitted peer uses its saved WPA2 password. A rebooted puck in private mode seeks this 2.4 GHz network. In venue mode it recalls its saved network. Once the majority certificate is accepted and a replacement transport is connected, the returning puck retires its original AP and operates as a station. It advertises the group and epoch locally so the coordinator can authenticate it at its new address. A beacon alone grants no authority.

For a dedicated Linux test radio, `tools/party_peer/recovery_wifi.py --ticket SEAT.json --interface wlan1 --out PRIVATE_DIRECTORY` prepares hostapd and DHCP configuration files. In an isolated radio namespace use 192.168.49.1/24 on that interface, hostapd for the radio and dnsmasq for local DHCP. Keep forwarding disabled. The helper only writes private files. It does not enable sharing. The corresponding macOS hardware exercise requires a second access point or permission to use the Mac's active Wi-Fi interface. Neither configuration generation nor venue-mode testing qualifies a private AP-to-AP handoff.

**Hardware evidence.** Build `9f21bad63`, one Waveshare and one Mac. Ember did not stand. Vesper and Rowan stood after the puck stopped. Four approvals could not serve turn 4. Five elected Vesper. Mira advanced to Ash, whose 18 + 1 was recorded for request 3 during the outage. Orphen's original 10 + 2 arrived on request 2 after his return. Both repeated requests had exactly one result. USB confirmed station-only mode and Ash still on turn 5. A Mac peer startup error interrupted the first attempt before any vote. The runner verified the cached epoch and resumed the same saved roll.

After the run, a separate listener with no target IP discovered the returning puck's epoch beacon on the venue LAN and verified a fresh authenticated challenge at the advertised address. Final USB readback showed follower mode, the original AP off, three characters and one saved Wi-Fi network.

The [two-puck private Wi-Fi qualification](two-puck-wifi.md) covers the remaining radio handoff, the successor firmware prerequisites and the evidence needed to distinguish a new access point from a venue-LAN reconnection.

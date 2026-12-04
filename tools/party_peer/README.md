# Questwheel Bluetooth table peer

Play one seat from a computer with a Bluetooth Low Energy adapter. The development firmware advertises and the computer connects. Either end can be the DM. This two-seat encounter exercises approval and one normal Dexterity save. Keep the computer and dial nearby. After installing the Python dependencies, the game needs no network.

## Install on the host

From the repository root, with Python 3.11 or newer:

| | macOS or Linux | Windows PowerShell |
|---|---|---|
| Create environment | `python3 -m venv .venv` | `py -3 -m venv .venv` |
| Install | `.venv/bin/python -m pip install -r tools/party_peer/requirements.txt` | `.venv\Scripts\python -m pip install -r tools/party_peer/requirements.txt` |
| Find open tables | `.venv/bin/python tools/party_peer/peer.py scan` | `.venv\Scripts\python tools/party_peer/peer.py scan` |

Use the same Python executable for the commands below. macOS uses Core Bluetooth and may ask for Bluetooth permission. Windows uses WinRT. Linux uses the host BlueZ daemon and a desktop pairing agent. With Bleak 3.1, the supported desktop platforms are macOS 10.15+, Windows 11 build 22000+ and Linux with BlueZ 5.55+. [Bleak platform documentation](https://bleak.readthedocs.io/en/latest/backends/index.html)

## At the table

On the dial, open the character sheet, navigate to **Party**, create or open a named party and choose **As player** or **As DM**. Start the computer in the opposite role within 60 seconds. If several dials are open, run `scan` and pass the chosen identifier with `--device`. macOS identifiers are local to that Mac.

- **Mira on the computer.** Run `python tools/party_peer/peer.py join dm --name Mira --dc 15 --adjustment 2`. Enter the dial’s pairing code if prompted. On the dial, approve Mira, then tap **Roll save**. The computer applies the adjustment privately.
- **Mira on the dial.** Run `python tools/party_peer/peer.py join player --name Orphen --save-bonus 2`. Enter the actual table save bonus. Approve or decline the named DM at the prompt. On the dial, turn the wheel to set the private adjustment, then tap **Request save**. Press Enter on the computer to roll.
- The CLI prints the application bytes for each distinct read and each successful write. The save request carries a request number. The reply carries that number, the natural die and the character’s public save bonus. The private adjustment and DC stay in DM memory.
- `--hold 30` keeps the result visible for thirty seconds before the computer disconnects. Closing the encounter ends this session. Reconnect and multi-player recovery remain separate qualification work.

The computer utility requires no USB driver or serial port. USB gesture capture is a separate developer tool. Install and run the Bluetooth utility on the host OS.

## Qualification

The macOS peer and one Waveshare dial ran both roles over authenticated Bluetooth on development build `d92cfa1e7`. The dial had Wi-Fi disabled for the encounters. USB injected the player's gestures and captured the display. The public GATT frames were recorded at the peer.

| DM seat | Admission and save | DM-local result |
|---|---|---|
| Mac | Orphen approved Mira on the dial and rolled 2 + 2 = 4. | The Mac applied +5 against DC 15, for 9 and a failed save. |
| Dial | The Mac player declined the first DM request, ending that encounter. On a new connection the player approved and rolled 20 + 2 = 22. | Mira set −3 with the wheel. The dial displayed 19 and a pass against DC 15. |

The public messages carried the request ID, die and character save bonus. Neither adjustment, DC nor adjudicated result appeared in those messages. Windows and Linux x64 dependency sets were resolved for Python 3.12. Physical Bluetooth sessions on those operating systems and a second Waveshare dial remain untested.

## Host a table for a searching dial

On a Mac and dial connected to the same Wi-Fi network, run this from the repository using the peer's Python environment. Replace the address with the Mac's Wi-Fi IPv4 address. The host needs to accept incoming UDP on port 45871.

```sh
python tools/party_peer/host.py --party Lanterns --host Mac --address $HOST_LAN_IP
```

From Orphen's sheet, open Party. Tap **Find party**, **Join**, then **Confirm** after comparing the number on both screens. The host approves the named character. The dial returns to the sheet after the host authenticates it over Wi-Fi. The host stores membership in a private SQLite file. Keep that file and the host address for subsequent sessions. To reopen an existing table without enabling Bluetooth discovery, start the same command with `--saved-only`.

This development flow admits one guest per host invocation. A previously unpaired computer may require a separate operating-system pairing prompt. The current handoff uses an existing LAN.

## Play at a puck-hosted table on macOS

From the founder's Party screen, tap **Host table**. The puck opens a private WPA2 network and an invitation. On the Mac, compile the Wi-Fi association helper once, then start the player. The Python environment must include the peer's requirements.

```sh
swiftc tools/party_peer/mac_associate.swift -o .build/mac-associate
python tools/party_peer/puck_player.py --party Lanterns --name Ember \
  --ticket ~/.questwheel/lanterns-ember.json --associate .build/mac-associate --watch
```

Orphen sees **Admit Ember?** and taps **Approve player**. The encrypted Bluetooth connection gives the Mac the private Wi-Fi details. The player utility switches the Mac's Wi-Fi to the table and checks the puck's reply using Ember's own saved key. Other applications using that Wi-Fi interface will also switch networks. A wired connection can stay in use.

Keep the ticket private. Reopen the same ticket to return. With `--watch`, the player waits through a puck reboot and reconnects automatically. The puck restores the access point when the founder's character reopens. To finish, stop the utility and tap **Stop hosting** in the founder's Party screen. The macOS Wi-Fi helper is specific to CoreWLAN. Linux and Windows need their own association helpers for this path.

## Vote on a DM at a private table

The candidate requests a DM seat with `puck_player.py --dm` and a separate ticket. The founder sees the candidate's name and can approve or decline on the dial. Once the founder approves, the candidate sees the vote count. Each previously admitted player, including one who reconnects later, can inspect the proposal over the private network:

```sh
python tools/party_peer/dm_vote.py --ticket "$PLAYER_TICKET" status
python tools/party_peer/dm_vote.py --ticket "$PLAYER_TICKET" --proposal "$PROPOSAL" approve
```

Use the number shown beside the candidate's name. Use `decline` to end that proposal. Unanimous approval unlocks the DM ticket. A retry requires a new proposal number, and a repeated vote cannot add another approval.

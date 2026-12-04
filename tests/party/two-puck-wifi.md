# Qualifying Lanterns on a successor puck’s private Wi-Fi

**Status: pending hardware qualification.** The existing run exercised an open election with one Waveshare and Mac peers. The returning puck joined a saved venue LAN. This test asks whether a second Waveshare can bring up the replacement network, win the election, and serve the original puck over that network with the venue LAN unavailable.

| Before host loss | While Orphen is offline | After Orphen returns |
| --- | --- | --- |
| Puck A (Orphen) hosts Lanterns. Puck B (Vesper) is an admitted player. | B broadcasts the recovery WLAN. A majority grants B game authority. | A joins B as a station, returns its pending roll and stays a player. |

## Prepare the bench

1. Identify and pulse A and B separately over USB. Record their board identities, build IDs and roles in private evidence. Back up both dials and verify each backup before installing a candidate. Record the starting character, settings and party on each.
2. Use private party networking on both dials. Keep the Mac’s existing interfaces, routes and Internet Sharing settings as they are. USB can observe both dials. To run the full eight-seat scenario, give the simulated seats their own isolated network path, such as a dedicated spare Wi-Fi radio. With only the two dials and USB diagnostics, exercise association and recovery discovery and record the voting test as pending. The electorate still requires five distinct votes.
3. **Check the candidate firmware before running.** This PR contains the returning puck’s recovery-network client. The successor service and election voters exercised so far run on desktop peers. Confirm B can retain its admitted seat and recovery credentials, start the recovery SoftAP, receive votes and serve the checkpoint on-device. Implement any missing guest-side path before claiming a pass. A Linux hostapd configuration or a Mac running the coordinator cannot establish that B performed those operations.
4. Form the eight-seat Lanterns roster with A and B and six simulated members, including Mira as guest DM. Cache the electorate and pending request before the die is rolled. Record the original SSID, A’s AP BSSID and B’s station association. Keep passwords, seat tickets, endorsements and raw backups out of the repository.

## Run the interruption

| Action | Required observation |
| --- | --- |
| On turn 4, roll Orphen’s pending save on A. Disconnect A before it sends the result. | A has the roll locally. The remote ledger still shows that request pending. No successor was nominated. |
| Let B offer the recovery WLAN using the saved party credentials. | A separate station observes the original SSID plus `-R` on 2.4 GHz, with **B’s AP BSSID**. It obtains a local address and reaches B. Record how the first voter finds B while A is absent. Starting the AP alone grants no game authority. |
| Deliver four different approvals and repeat one. Then deliver a fifth distinct approval. | At four, B cannot serve the encounter. At five, B serves the same campaign, epoch and turn. Capture the responding device identity as well as the vote count. |
| Have Mira advance to Ash on turn 5. Let Ash submit a roll twice. | B records Ash’s action once. Orphen’s earlier request remains pending. |
| Power A back on with venue networking unavailable. | Without typing credentials or pairing again, A associates to B’s BSSID, gets a fresh lease and authenticates. Match A’s station identity to B’s client list. A retires its old AP, reports the player role, and sees turn 5 with Ash active. |
| Drop the acknowledgement, reconnect A and replay its original result. Restart B and reopen the encounter. | The ledger contains one result for Ash and one for Orphen under their original request IDs. Their die faces are unchanged. Turn 5 survives restart. A rejects commands addressed to it as the former coordinator. |

Repeat with B’s recovery AP initially unavailable and with an unrelated AP advertising the same SSID. The returning puck must wait for authenticated Lanterns traffic. Record discovery time, association time, time to the fifth vote, time to reconciliation and any manual intervention.

Save the before/after USB diagnostics, BSSID and client observations, vote counts, turn owner and ledger counts. Mark each check passed, failed or untested. Restore temporary test state and verify both dials’ original characters and settings. This run counts as two physical radios even when the voting harness supplies the rest of the roster.

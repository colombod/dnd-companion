# Initiative

Party Mode · design preview

Two knocks come from the other side of a dungeon door. Mira calls for initiative. Orphen’s dial loses its connection just as he’s about to roll.

## Render the short

Open [Initiative.blend](Initiative.blend) in Blender 5.2.2 LTS and choose **Render → Render Animation**, or run `blender -b Initiative.blend -a`. The active scene, **Film • Initiative**, writes a 35-second H.264 film with stereo AAC audio to `renders/`. The portrait frame is 1080 × 1920 at 24 fps. [English captions](captions.vtt) accompany the render.

## Timing

| Time | Action |
| --- | --- |
| 0:00 | The brass knocker sounds twice. Mira calls for initiative. Her request reaches Orphen before his connection drops. |
| 0:07 | Orphen’s dial offers **Spin to roll offline**. He turns the ring once and his screen holds **Initiative 19 · queued**. |
| 0:15 | Both dials share the frame. Mira has Vesper’s 16 and Ember’s 12. Orphen can already see his own 19. |
| 0:20.54 | The connection returns. On the same frame, Orphen’s status changes to sent and Mira’s turn order puts him first. His ring stays still. |
| 0:24 | Mira’s display holds on all three results. Orphen’s portrait transfer is still halfway through when the roll arrives. |
| 0:28 | Mira starts the encounter. “Your turn · round one” appears on Orphen’s sheet. The camera returns to the door for his answer. |

## Inside the scene

**Picture • Initiative at the door** contains both Questwheel models, the tabletop door, the hinged knocker and two animated cameras. Each LCD has its own material. Eleven packed screen textures come from playing the Lanterns Party Mode walkthrough (`docs/prototypes/lanterns.html` in the design workspace) through request, disconnect, roll, reconnect and start. Camera framing and screen spacing are adapted for the film. This depicts the proposed interaction.

**Film • Initiative** holds the mastered stereo track, the full-length design-preview label and two editable text strips between the dials that mark the queued and delivered states. **Sound edit • the knock and the roll** holds separate Orphen, Mira and table-effects stems. Gemini voices Orus and Charon play Orphen and Mira. All images and four audio files are packed. Fixed-seed Cycles lighting uses a warm window and a cool fill. The reference cut used Metal. The Blender scene opens with CPU rendering selected.

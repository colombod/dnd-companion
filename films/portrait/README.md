# Both Horns

Party Mode · design preview

“Did you get my portrait?” Orphen asks. Mira has half when his dial drops offline. She waits for him to reconnect and recognizes the picture when the rest arrives.

## Render

Open [Both-Horns.blend](Both-Horns.blend) in Blender 5.2.2 LTS and choose **Render → Render Animation**, or run `blender -b Both-Horns.blend -a`. The active **Film • Both Horns** scene writes a 28-second, 1080 × 1920 H.264 movie with stereo AAC sound to `renders/` at 24 fps. [English captions](captions.vtt) accompany the film.

## Shots

| Time | Picture |
| --- | --- |
| 0:00 | Start close on the painted, horned Orphen game piece. Travel down the table to Mira’s dial. |
| 0:04 | Mira’s dial receives the first half. The progress bar below the dial advances with the percentage on its glass. |
| 0:06 | Hold on 50%, or 2,304 of 4,608 bytes. Orphen drops offline. The bar turns amber and holds its length. |
| 0:14 | Orphen reconnects. His initiative 19 arrives first. Mira still has the same 50% of the portrait. |
| 0:17 | The transfer picks up at byte 2,304. Hold the camera position as the bar passes 75% and reaches the far end. |
| 0:21 | The finished portrait replaces the percentage on Mira’s dial. Push in and hold for her recognition. |

## Picture and sound

The illustrated Orphen game piece reprises the artwork from *Just You Two*. The receiver gets a 48 × 48 RGB565 crop of that original. The tabletop print, two dial assemblies and camera move are editable in **Picture • Both Horns**. Thirteen screen textures, the original print, the mastered stereo mix and separate Mira, Orphen and effects stems are packed. **Sound edit • Mira and the portrait** holds the stems. Mira is voiced by Charon and Orphen by Orus using Gemini.

The LCD textures come from the Lanterns design walkthrough with that illustration loaded as its sample portrait. The 50%, 75% and finished screens use the walkthrough’s disconnect and resume controls. Intermediate percentages use measured offsets from the portrait transport model in `tools/check_party_portraits.py`. The model sent the same illustration in 128-byte chunks, retained the first 2,304 bytes through the disconnect, and verified the SHA-256 of the completed 4,608-byte payload. The film stages this sequence at dialogue pace. The medallion and percentage type were enlarged for the close-up.

The transfer bar below the dial and the permanent design-preview label are editable Blender sequence strips. Fixed-seed Cycles lighting keeps the shadows steady. The scene opens with CPU rendering selected. The reference cut used Metal.

# The Crooked Hat

![Pip’s drawing in the opening shot](opening.jpg)

Pip’s pointed hat has a kink. When a parent offers to straighten it, the daughter explains how her wizard knows whom to trust. A second portrait slips out from beneath the sketchbook for her answer.

## Render the short

Open [The-Crooked-Hat.blend](The-Crooked-Hat.blend) in Blender 5.2.2 LTS and choose **Render → Render Animation**. The active **Film • The Crooked Hat** scene writes an H.264 movie with stereo AAC sound under `renders/`. From the film directory, run `blender -b The-Crooked-Hat.blend -a`. The film runs 26 seconds at 24 fps, frames 1–624, in vertical 1080 × 1920. Eevee renders the physical tabletop, paper, phone and dial.

**Picture • The Crooked Hat** contains one moving camera. Its point of interest and lens have independent animation. **Sound edit • voices and paper** contains separate lossless tracks for the parent, game master, Pip and practical effects. The Film scene plays the mastered stereo mix. The blend contains all six image textures and five sound files.

| Time | What the camera follows |
| --- | --- |
| 0:00–0:08 | The bend in the turquoise hat, then the whole drawing and Pip’s signature. |
| 0:09–0:14 | The same portrait in Phone setup and the result of saving the crop. |
| 0:15–0:19 | Pip in the offline character picker and on the opened sheet as the game master asks a question. |
| 0:20–0:26 | The camera comes back to the paper. A second drawing slides into view on Pip’s answer. |

To reuse a prop, choose **File → Append → The-Crooked-Hat.blend → Collection**. The sketchbook, visitor’s slip, phone setup and Questwheel each have a named asset collection. Animate **Visitor • reveal beneath the sketchbook** to change the timing of the paper slide.

## Pip’s portrait and character file

The phone insert was captured from the Questwheel Phone setup interface while saving [Pip’s original portrait](Pip.png) through its crop control using a local test transport. The dial inserts use the resulting 128 × 128 portrait. A native host fixture loaded [Pip’s local character file](Pip.questwheel.json) through the firmware character converter, ran the picker and opened the sheet with Wi-Fi disabled. These are host-rendered product screens.

The family anecdote is scripted. Both crayon illustrations were generated for this film. Aoede voices the parent, Charon the game master and Leda plays Pip, using Gemini through Stories. [English captions](captions.vtt) cover the dialogue and the paper slide.

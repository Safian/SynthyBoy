# Your first five minutes with Elephant Walk

Take a drum and bass wobble that follows your MPC tempo, open it up, make it dirty and change its rhythm. Start with the [factory sound](factory-sounds.md#wobble) and headphones or monitors at a low level. SynthyBoy is in [public beta](../VERSIONS.md#presets-and-projects): keep the exact plugin version you used for saved test presets and MPC projects.

The pictures show where to tap. The preset names, values and routes in them may differ from yours.

## 1. Load a bass

[Open SynthyBoy on a Plugin track](INSTALL.md#loading-on-a-plugin-track). Tap **PRESET** in the top bar and select **Elephant Walk**. Release any held keys and play a single note between **C1 and C2**. Hold it for four beats.

![Play page with the preset field in the header](../screens/play.jpg)

**Listen for** one deep swell on every quarter note over a still sub. Try C2 if the lower notes are hard to hear. For silence, check the [track and mixer](en/support.md#no-sound).

## 2. Open the filter

Tap **Play** until you see **Macros**. On Key 61, choose the bank for Macros 1–4 with the **Q-Link** button. On XL, the knobs map directly. You can also drag a dial up or down on screen.

![Macros page with the first four controls at the top left](../screens/macros.jpg)

Hold the note and turn **Q-Link 3 · Open** slowly from 0% towards 100%. Bring it back to about **25%** to leave room for the next steps.

**Listen for** the buzz on top of each swell coming forward as the filter opens. The pitch stays steady.

## 3. Thicken the sound

On the same page, turn **Q-Link 4 · Grit** from 0% to about **50%**. Compare it with 0% while holding the same note.

![Macro dial, editable name and target count](../../components/native/macro_card/img/catalog-macro-card.png)

**Listen for** a rougher, denser swell. **Q-Link 2 · Depth** makes each swell reach further up.

## 4. Change the rhythm

Open **LFO 1**. **WAVEFORM** is **SINE** and **SYNC** is on, so **RATE** shows a note value. Hold C2 and turn it from **1/4** to **1/8**, then to **1/2**.

![LFO page showing the waveform, timing controls and Targets button](../screens/lfo.jpg)

**Listen for** one swell per beat at 1/4, two at 1/8 and one every two beats at 1/2. Now press the held pad harder, or lean on the key: the wobble speeds up while you press.

## 5. Shape the wobble

Tap **TARGETS**. Elephant Walk already connects **LFO 1 → Filter 1 Cutoff** at **30%**. Drag that row's depth to **45%**, leave its polarity as it is and toggle the row **OFF**, then **ON** to compare.

![Target row with depth, polarity and bypass controls](../screens/mod_targets.jpg)

**Listen for** a deeper sweep at the same speed. If the sound stays bright, lower Macro 3. For a softer pulse, reduce the depth. To try the factory version again, reload Elephant Walk. Reloading discards your edits.

**Try your own route.** To move the filter and the grit together, tap **ADD TARGET → Macros → Macro 4** and start at **+20% UNI**. Listen for the drive following the pulse. Switch just this row off to compare.

[Build a Reese from Init](cookbook/reese-bass.md) · [Explore macros](en/play-and-macros.md#macros) · [Save a test sound](en/presets.md#saving-a-project-or-plugin-program) · [User manual](README.md)

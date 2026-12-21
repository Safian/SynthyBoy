# Your first five minutes with Fat Reese

Turn a sustained bass note into a pulse that follows your MPC tempo. Start with the [factory sound](factory-sounds.md#bass-reese) and headphones or monitors at a low level. Use a disposable project during the [alpha](../VERSIONS.md#presets-and-projects).

The pictures show where to tap. The preset names, values and routes in them may differ from yours.

## 1. Load a bass

[Open SynthyBoy on a Plugin track](INSTALL.md#loading-on-a-plugin-track). Tap **PRESET** in the top bar and select **Fat Reese**. Release any held keys and play a single note between **C1 and C2**. Hold it for four beats.

![Play page with the preset field in the header](../screens/play.jpg)

**Listen for** a low, sustained tone with a shifting buzz. Try C2 if the lower notes are hard to hear. For silence, check the [track and mixer](en/support.md#no-sound).

## 2. Open the filter

Tap **Play** until you see **Macros**. On Key 61, choose the bank for Macros 1–4 with the **Q-Link** button. On XL, the knobs map directly. You can also drag a dial up or down on screen.

![Macros page with the first four controls at the top left](../screens/macros.jpg)

Hold the note and turn **Q-Link 1 · Cutoff** slowly from 0% towards 60%. Bring it back to about **15%** to leave room for the next steps.

**Listen for** the upper buzz coming forward as the filter opens. The pitch stays steady.

## 3. Thicken the sound

On the same page, turn **Q-Link 4 · Detune + Chorus** from 0% to about **30%**. Compare it with 0% while holding the same note.

![Macro dial, editable name and target count](../../components/native/macro_card/img/catalog-macro-card.png)

**Listen for** more movement between the stacked voices and a wider sound. The Key 61 plays three of the five requested unison voices, so the [two devices can sound different](quality-and-devices.md#at-a-glance).

## 4. Sync the pulse

Open **LFO 1**. Leave **WAVEFORM** on **SINE** and **MODE** on **Retrigger**. In **TIMING** choose **BPM**. The rate control changes to **DIVISION**. Select **1/4**, hold C2, then change to **1/8**.

![LFO page showing the waveform, timing controls and Targets button](../screens/lfo.jpg)

**Listen for** one sweep per beat at 1/4 and two at 1/8. If the change is subtle, increase the depth in the next step.

## 5. Shape the wobble

Tap **TARGETS**. Fat Reese already connects **LFO 1 → Filter 1 Cutoff** at **+12%**. Drag that row's depth to **+25%**, leave **UNI** selected and toggle the row **OFF**, then **ON** to compare.

![Target row with depth, polarity and bypass controls](../screens/mod_targets.jpg)

**Listen for** a deeper sweep at the same speed. If the sound stays bright, lower Macro 1. For a softer pulse, reduce the depth. To try the factory version again, reload Fat Reese. Reloading discards your edits.

**Try your own route.** To move the filter and detune together, tap **ADD TARGET → Macros → Macro 4** and start at **+10% UNI**. Listen for the stereo movement following the pulse. Switch just this row off to compare.

[Build a Reese from Init](cookbook/reese-bass.md) · [Explore macros](en/play-and-macros.md#macros) · [Save a test sound](en/presets.md#saving-a-project-or-plugin-program) · [User manual](README.md)

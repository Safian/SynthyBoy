# Modulation

Modulation moves a parameter automatically or from your playing. A **route** connects a **source** to a **destination** (a parameter) with a **depth** (-100 .. +100 percent), a polarity (**UNI** or **BI**) and an on/off switch. SynthyBoy holds up to **64 routes** at once; the [Mod matrix](mod-matrix.md) page lists and edits them all.

Open **Mod** to see all routes. To work on one sound parameter, hold its editable knob for half a second. To send a source to several controls, start from its **TARGETS** list.

**Try first** — [Make a route](#making-a-route) or [use LFO 1 to move level and cutoff](#example-with-lfo-1-on-mpc-xl).

## Sources (69)

| Group | Sources |
| :--- | :--- |
| Envelopes (6) | Env 1 .. Env 6 |
| LFOs (18) | LFO 1 .. LFO 10, the four random LFOs (RLFO 1 .. 4 on the board) and their Y outputs (RLFO 1 Y .. 4 Y: the second coordinate of the Lorenz attractor style, the bottom value for the other styles) |
| Macros (16) | Macro 1 .. Macro 16 (see [macro routing](play-and-macros.md#macros)) |
| Player (17) | Velocity, Note, Aftertouch, Pitch Wheel, Mod Wheel, Random per Note, Lift, Slide, Oct Note, Poly Aftertouch, Note-On Alt 1, Note-On Alt 2, Note-On Rand 2, Note-On Rand (Discrete), Release Velocity, Expression X, Fixed |
| Sound (12) | Stereo, Voice Index, Voice Mod 1, Voice Mod 2, Oscillator A .. D, Noise, Filter 1, Filter 2, Active Voices |

## Destinations

Choose the module first, then the parameter you want to move. For instance, **Filter 1 → Filter 1 Cutoff** changes the brightness of sounds passing through that filter.

- **Depth** sets the size and direction of the movement. Try a negative depth to reverse it.
- **UNI** moves to one side of the base setting. **BI** allows movement on both sides.
- **ON/OFF** lets you compare the effect while retaining the settings. For [external MPC destinations](#external-mpc-destinations), turning a route off leaves the last value in place.

## Making a route

**Control reference** · [Modulation Targets](../controls/mod-targets.md) · [Control Modulations](../controls/control-modulations.md)

Pick one way to create a route. Each method edits the same matrix.

- **From a control.** Long-press a knob or number field (0.5 s). The control's modulation page shows its existing routes and their depth, UNI/BI, ON/OFF and remove controls. Tap **ADD SOURCE** (top right) to choose a modulator. A route that is switched off is dimmed; only ON and × work on it.
- **From an envelope or an LFO.** Press **TARGETS** on its page, then **ADD TARGET**, and pick a group and a parameter. The target rows have depth, UNI/BI, ON/OFF and remove.
- **From a macro.** Tap the targets area of the macro card on the Macros page, then ADD TARGET.
- **From the Mod page.** Tap a source chip on the source board, or press **+ ADD**, and set SOURCE and TARGET on the row (see [Mod matrix](mod-matrix.md)).

**Tip** — A knob modulated by the source selected on the Play page has a coloured tab at its top left; drag the tab to change that depth.

## Example with LFO 1 on MPC XL

Load **Init** and choose **Osc A → WAVE → Saw**. Send it to **Filter 1**, switch on Filter 1 and use a low-pass response around **1 kHz**. Set **LFO 1** to a **SINE** at **2 Hz**. Lower the listening level before adding positive volume modulation.

Choose **one** of the following methods. Each creates the same pair of routes. Clear both slots before trying another method.

### By holding a control

![Play with editable LEVEL in the oscillator panel](../../screens/play.jpg)

1. On **Play**, choose **Osc A** in the first panel. Hold its **LEVEL** dial and choose **LFOS → LFO 1**. If the route list opens first, tap **ADD SOURCE** to reach the source picker.
2. If Play returns, hold **LEVEL** again. Drag the depth to about **+50%** and leave it **UNI**.
3. Hold **CUTOFF** on **Filter 1** and choose the same LFO. Drag the depth to about **+25%** and tap **UNI** to switch to **BI**.

### From LFO 1 TARGETS

![LFO page with the TARGETS button](../../screens/lfo.jpg)

1. Open **LFO 1**, tap **TARGETS**, then tap **ADD TARGET**. Select **Osc A → Osc A Level**.
2. Tap **ADD TARGET** again and select **Filter 1 → Filter 1 Cutoff**.
3. Leave the oscillator at **+50% UNI**. Drag the cutoff depth to about **+25%**, then tap **UNI** on that row to switch to **BI**.

### From MOD Matrix ADD

![MOD Matrix with source, target, amount, polarity and state columns](../../screens/mod.jpg)

1. Open **MOD** and tap **ADD**. In the slot editor, select **LFOS → LFO 1** and **Osc A → Osc A Level**. Set **+50% UNI**.
2. Tap **BACK**, add another slot, and select **LFOS → LFO 1** and **Filter 1 → Filter 1 Cutoff**.
3. Set the cutoff route to **+25% BI**, then tap **BACK**.

After each method, check **MOD → ALL**. Both rows should show **LFO 1** and **ON**, with **Osc A Level** and **Filter 1 Cutoff** as their targets. To compare the effect while playing, switch one row **OFF** and back **ON**.

**What you should hear** — The sound swells and brightens twice a second. With the level route off, listen for tone changes alone. If the cutoff movement is hard to hear, lower the base cutoff or check that Osc A feeds Filter 1.

## What a modulated knob shows

On **Play**, the oscillator's **PAN** and **LEVEL** knobs show an arc from the editable setting to the combined modulated value. The dot marks the live end of the arc. On other knobs, use **Control Modulations** to see the assigned sources and edit each source's depth.

## External MPC destinations

In MOD → TARGET choose **EXTERNAL MPC**, select a track, choose PLUGIN, PROGRAM or DRUM PAD (where appropriate), then select the parameter. The MPC track catalog comes from an already running [paramBridge](https://github.com/biomassa/mpc-plugins/tree/main/paramBridge) service. Other live SynthyBoy instances appear in the same list by instance number and preset name, even without paramBridge. If the host service is unavailable, refresh after starting it; SynthyBoy does not install it or restart the MPC.

**Use a test project and keep the track layout fixed.** External modulation runs at control rate and has not been verified on hardware. Switching a route off leaves the last value in place.

- **Source** — Choose a macro, LFO, random LFO or envelope. The newest voice drives the route. Set AMOUNT and UNI / BI polarity. AUX supports the same sources, inversion and a power curve.
- **Timing** — RISE and FALL smooth the change. DELAY counts from the newest note in milliseconds. With DELAY above zero, modulation waits for a sounding note and the end of the delay. Stereo and drawn slot curves are unavailable.
- **Multiple routes** — Routes from one instance add their offsets to the original parameter value, within its range. **EXT BUSY** means another instance owns the target. Disarm its routes first. **EXT CYCLE** means the route feeds back into its source.
- **EXT OFF** — After recalling a project or changing a source or target preset, choose **RE-ARM SAVED TARGET** in the EXTERNAL MPC track list. If the instrument is missing or ambiguous, select it again. A project change or lost bridge connection also disarms the route.

## Related

[Mod matrix](mod-matrix.md) · [Play and Macros](play-and-macros.md) · [Envelopes](envelopes.md) · [LFOs](lfos.md) · [User manual](../README.md)

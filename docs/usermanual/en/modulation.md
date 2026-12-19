# Modulation

Modulation moves a parameter automatically or from your playing. A **route** connects a **source** to a **destination** (a parameter) with a **depth** (-100 .. +100 percent), a polarity (**UNI** or **BI**) and an on/off switch. SynthyBoy holds up to **64 routes** at once; the [Mod matrix](mod-matrix.md) page lists and edits them all.

## Sources (69)

| Group | Sources |
| :--- | :--- |
| Envelopes (6) | Env 1 .. Env 6 |
| LFOs (18) | LFO 1 .. LFO 10, the four random LFOs (RLFO 1 .. 4 on the board) and their Y outputs (RLFO 1 Y .. 4 Y: the second coordinate of the Lorenz attractor style, the bottom value for the other styles) |
| Macros (16) | Macro 1 .. Macro 16 (see [macro routing](play-and-macros.md#macros)) |
| Player (17) | Velocity, Note, Aftertouch, Pitch Wheel, Mod Wheel, Random per Note, Lift, Slide, Oct Note, Poly Aftertouch, Note-On Alt 1, Note-On Alt 2, Note-On Rand 2, Note-On Rand (Discrete), Release Velocity, Expression X, Fixed |
| Sound (12) | Stereo, Voice Index, Voice Mod 1, Voice Mod 2, Oscillator A .. D, Noise, Filter 1, Filter 2, Active Voices |

## Destinations

Every modulatable parameter is a destination. The destination list is grouped: first the groups (modules), then the parameters of a group.

## Making a route

**Control reference** · [Modulation Targets](../controls/mod-targets.md) · [Control Modulations](../controls/control-modulations.md)

1. **From a control.** Long-press a knob or number field (0.6 s). The control's modulation page shows its existing routes and their depth, UNI/BI, ON/OFF and remove controls. Tap **ADD SOURCE** to choose a modulator.
2. **From an envelope or an LFO.** Press **TARGETS** on its page, then **ADD TARGET**, and pick a group and a parameter. The target rows have depth, UNI/BI, ON/OFF and remove.
3. **From a macro.** Tap the targets area of the macro card on the Macros page, then ADD TARGET.
4. **From the Mod page.** Tap a source chip on the source board, or press **+ ADD**, and set SOURCE and TARGET on the row (see [Mod matrix](mod-matrix.md)).
5. **Depth by dragging.** A knob modulated by the source selected on the Play page has a coloured tab at its top left; drag the tab to change that depth.

## Example with LFO 1 on MPC XL

Start from **Init**. The steps below create two routes. Try each method with an empty matrix so the routes do not stack.

### By holding a control

![Osc A with the LEVEL control in OUTPUT](../../screens/osc.jpg)

1. Hold **LEVEL** on **Osc A**, then tap **ADD SOURCE → LFOS → LFO 1**.
2. If the oscillator page returns, hold **LEVEL** again. Drag the depth to about **+50%** and leave it **UNI**.
3. Hold **CUTOFF** on **Filter 1**, then tap **ADD SOURCE → LFO 1**. Drag the depth to about **+25%** and tap **UNI** to switch to **BI**.

### From LFO 1 TARGETS

![LFO page with the TARGETS button](../../screens/lfo.jpg)

1. Open **LFO 1**, tap **TARGETS**, then tap **ADD TARGET**. Select **Osc A → Osc 1 Level**.
2. Tap **ADD TARGET** again and select **Filter 1 → Filter 1 Cutoff**.
3. Leave the oscillator at **+50% UNI**. Drag the cutoff depth to about **+25%**, then tap **UNI** on that row to switch to **BI**.

### From MOD Matrix ADD

![MOD Matrix with source, target, amount, polarity and state columns](../../screens/mod.jpg)

1. Open **MOD** and tap **ADD**. In the slot editor, use the left selector for **LFOS → LFO 1** and the right selector for **Osc A → Osc 1 Level**.
2. Tap **BACK**, add another slot, and select **LFOS → LFO 1** and **Filter 1 → Filter 1 Cutoff**.
3. Set the oscillator to **+50% UNI** and the cutoff to about **+25% BI**, then tap **BACK**.

After each method, check **MOD → ALL**. Both rows should show **LFO 1** and **ON**, with **Osc 1 Level** and **Filter 1 Cutoff** as their targets. To compare the effect while playing, switch one row **OFF** and back **ON**.

## What a modulated knob shows

On **Play**, the oscillator's **PAN** and **LEVEL** knobs show an arc from the editable setting to the combined modulated value. The dot marks the live end of the arc. On other knobs, use **Control Modulations** to see the assigned sources and edit each source's depth.

See also: [Mod matrix](mod-matrix.md) · [Play and Macros](play-and-macros.md) · [Envelopes](envelopes.md) · [LFOs](lfos.md) · [User manual](../README.md)

## External MPC destinations

In MOD → TARGET choose **EXTERNAL MPC**, select a track, choose PLUGIN, PROGRAM or DRUM PAD (where appropriate), then select the parameter. The MPC track catalog comes from an already running [paramBridge](https://github.com/biomassa/mpc-plugins/tree/main/paramBridge) service. Other live SynthyBoy instances appear in the same list by instance number and preset name, even without paramBridge. If the host service is unavailable, refresh after starting it; SynthyBoy does not install it or restart the MPC.

Macro, LFO, random LFO and envelope sources use the newest voice's control-rate readout, AMOUNT and UNI / BI polarity. The bridge reads the external parameter's initial normalized value and adds the modulation, clamped to its range. ON/OFF stops writes; it does not restore the external parameter. The same supported control-rate sources can act as AUX, with inversion, output scale and power curve. The main power curve and RISE / FALL use the elapsed control-poll time; they are not audio-rate. DELAY uses the newest sounding voice’s elapsed age, in milliseconds or tempo-synchronized beats; before that time (or with no sounding voice when delay is nonzero) the route contributes zero to its destination. Stereo and drawn slot curves do not apply to external routes. External targets are saved in the plugin state; recall leaves them disarmed (`EXT OFF`). Select the target again, or choose **RE-ARM SAVED TARGET** in the EXTERNAL MPC track list, to arm it for the current project. Multiple routes in one SynthyBoy instance can modulate the same external parameter: their offsets are summed around one initial baseline, then clamped. A second SynthyBoy instance cannot take ownership of a destination held by another instance. Since the host bridge does not provide a reliable source-instance identity, SynthyBoy-to-SynthyBoy routes use a separate in-process endpoint catalog instead of the host track entries. These connections have a directed instance graph: an edge that reaches its origin, including a self-loop, is rejected (EXT CYCLE); another writer to the same destination is rejected (EXT BUSY). Other plugin and program targets use the same single-writer rule. Disarm or remove the first owner’s routes before assigning it from another instance.

Local endpoints read and write normalized values through the existing parameter mirror and UI-write path. Their project/bank chunk stores a unique identity, not the runtime node number. Re-arm after project recall resolves the saved identity against the open instances; a missing or duplicate identity must be reassigned explicitly. A source or target preset change disarms affected routes until re-armed. The direct bus checks the source generation and the target identity at dispatch; state transitions or contended state locks reject writes instead of delaying the host. The host service is called on a separate worker, not the audio or display callback. A project epoch, track identity, and parameter name are checked before each write and periodically for unchanged active signals; an unavailable service or changed project disarms the route. The upstream socket does not provide an atomic project-guarded write, so use a fixed track layout in a test project. This control-rate integration is not sample-accurate or hardware-qualified.

# Play and Macros

On Play, edit one oscillator or [Noise](../controls/play-noise.md), one envelope and one LFO together. See [Controls](controls.md) for gestures and Q-Links.

Open the **Play** tab. Tap again to step through Play, Macros and the [arpeggiator and step sequencer](arp-seq.md). Select a source at the top of each Play panel. The project remembers these selections, and changes apply directly to the selected modules.

![Play with the oscillator, envelope and LFO panels](../../screens/play.jpg)

- [Play controls](../controls/play.md)
- [Macros controls](../controls/macros.md)
- [Macro Targets](../controls/macro-targets.md) · [target groups](../controls/macro-target-groups.md) · [target parameters](../controls/macro-target-parameters.md) · [Name Macro](../controls/macro-rename.md)

## Noise on Play

[Noise panel controls](../controls/play-noise.md)

Tap the oscillator selector and choose **Noise**. Tap the full-width **SOUND** field to choose a noise source. The **COLOR** dial takes the place of **PAN** and shapes generated noise. With a sample loaded and Sample selected, COLOR sets the playback speed and SOUND is inactive. With no file loaded, Sample falls back to generated noise and SOUND remains available. Record the dial as **Noise Color**. Playback keeps controlling Noise even if Play shows an oscillator. Adjust Noise pan in the [Mixer](mixer.md).

## Macros

Each of the sixteen macros ranges from 0 to 100%. Assign one to several [modulation routes](modulation.md) to change brightness, movement or space with a single gesture. Each route adds an offset to its target’s base setting. Unassigned macros have no effect on the sound. The card count and **Targets** page also include routes where the macro acts as a **VIA** (auxiliary scaling) source.

![One macro controls four independently mapped destinations](images/macro-routing.svg)

### Assign a macro

1. Open **Macros**. Tap the name under a dial and give it a meaningful name, such as **AGGRESSION**.
2. Tap its targets button, then **ADD TARGET**. Choose the destination group and parameter.
3. Set the route's depth, polarity and on/off state. Add further targets using the same button.
4. Play a note and turn the macro using the touch dial or Q-Link. Fine-tune the destination base values and depths until both ends of the macro have the desired sound.
5. To retain the macro names, settings and routes, follow [Saving presets](presets.md#saving-a-project-or-plugin-program). Read the [public beta notes](../../VERSIONS.md#presets-and-projects) first.

### Depth and polarity

Each target has its own signed depth. With **UNI**, 0% on an unmodified macro contributes no modulation and 100% produces the full configured depth. Positive depth raises the destination; negative depth lowers it. With **BI**, the midpoint (50%) is neutral for a linear route; the two ends move on opposite sides of the base value. The destination's range, scaling law and other modulation routes affect the audible result. Advanced curve, auxiliary and timing options in the matrix can change that response.

For example, on a linear 0–100 destination with a base value of 30, a simple +40% UNI route moves it from 30 to 70. A −20% UNI route on another destination with base 60 moves it from 60 to 40. When several routes affect the same destination, their contributions combine and the engine limits the result to the destination's supported range. Depth is not an absolute minimum/maximum in Hz or dB; frequency and time parameters may use nonlinear scales.

### Example: an expressive bass

Start with a bass that passes through **Filter 1** and **Distortion**. Set Osc A to three unison voices and give the stereo spread room to decrease. Use a free Macro 1 and name it **AGGRESSION**. Add four **UNI** targets.

| Target | Depth | Listen for |
| --- | --- | --- |
| Filter 1 Cutoff | +50% | A low-pass filter opens, letting more upper harmonics through. |
| Distortion Drive | +30% | The tone grows rougher. |
| Osc A Unison Detune | +20% | The pitches drift further apart and beat faster. |
| Osc A Unison Stereo Spread | −40% | The detuned voices draw closer to the centre. |

**What you should hear** — At 0% the bass keeps its original tone. Turn the macro towards 100% to brighten and roughen the bass while narrowing it. Watch the output level as drive increases.

**Tip** — Switch one target off at a time to hear its contribution. Other macros can share these destinations. Inspect the combined routes in the [Mod matrix](mod-matrix.md).

### Modulating a macro with an LFO

Macros are also modulation destinations: a route from a supported source such as an LFO can move the macro's effective value, which in turn feeds its assigned targets. The engine applies that incoming modulation at control rate; the dial stores the base value. An enabled MPE XYZ assignment to Macros 1–3 takes priority over its normal value. Feedback routes that create a modulation cycle (including a macro routed to itself) are rejected by the matrix.

![An LFO modulates a macro that controls several targets](images/macro-lfo-routing.svg)

Three destinations are shown; the same chain also feeds the stereo spread route from the bass example.

1. Keep the **AGGRESSION** routes from the bass example. Leave Macro 1 at 0%.
2. Open **LFO 1**. Choose a shape and rate, then tap **TARGETS → ADD TARGET**. Select **Macros → Macro 1**.
3. Set the incoming route to **+100% UNI** for an initial full-range sweep; use a smaller depth if the movement is excessive.
4. Play a note. The LFO now moves the effective macro value, and each target follows its own independent route and depth. Alter the LFO rate to change all those movements together.
5. For a musical variation, change the polarity or depth on only one outgoing route. That parameter can move in the opposite direction while the other routes follow the same LFO.

This arrangement is useful for rhythmic bass movement: a tempo-synchronized LFO can coordinate filter, distortion and oscillator movement without configuring a separate LFO route for every target.

### Performance and automation

Use Q-Links to perform and record automation where supported. On Key 61 choose one of four [macro banks](../controls/macros.md). On XL each of the 16 knobs has its own macro. Each target uses one of the 64 shared modulation slots.

## Related

[Modulation](modulation.md) · [Mod matrix](mod-matrix.md) · [LFOs](lfos.md) · [User manual](../README.md)

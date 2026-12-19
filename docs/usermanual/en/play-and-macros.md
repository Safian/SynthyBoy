# Play and Macros

The Play tab puts one oscillator, one envelope and one LFO on a single page. For touch, Q-Links and the yellow frame, see [Controls](controls.md).

- [Play controls](../controls/play.md)
- [Macros controls](../controls/macros.md)
- [Macro Targets](../controls/macro-targets.md) · [target groups](../controls/macro-target-groups.md) · [target parameters](../controls/macro-target-parameters.md) · [Name Macro](../controls/macro-rename.md)

## Macros

A macro is a performance control, not an oscillator, filter or effect. SynthyBoy provides sixteen macros. Each has a value from 0 to 100 percent and can control several sound parameters through independent routes in the [modulation matrix](modulation.md). A macro without a route to a sound parameter has no direct effect on the sound.

Instead of adjusting several controls in different modules while playing, build a single musical gesture: brightness, movement, aggression or space. The macro is a modulation source; the destination still has its own base setting. The route adds a modulation offset to that setting, rather than replacing it with the macro value.

![One macro controls four independently mapped destinations](images/macro-routing.svg)

### Assign a macro

1. Open **Macros**. Tap the name under a dial and give it a meaningful name, such as **AGGRESSION**.
2. Tap its targets button, then **ADD TARGET**. Choose the destination group and parameter.
3. Set the route's depth, polarity and on/off state. Add further targets using the same button.
4. Play a note and turn the macro using the touch dial or Q-Link. Fine-tune the destination base values and depths until both ends of the macro have the desired sound.
5. Save the preset to retain the macro names, settings and routes.

### Depth and polarity

Each target has its own signed depth. With **UNI**, 0% on an unmodified macro contributes no modulation and 100% produces the full configured depth. Positive depth raises the destination; negative depth lowers it. With **BI**, the midpoint (50%) is neutral for a linear route; the two ends move on opposite sides of the base value. The destination's range, scaling law and other modulation routes affect the audible result. Advanced curve, auxiliary and timing options in the matrix can change that response.

For example, on a linear 0–100 destination with a base value of 30, a simple +40% UNI route moves it from 30 to 70. A −20% UNI route on another destination with base 60 moves it from 60 to 40. When several routes affect the same destination, their contributions combine and the engine limits the result to the destination's supported range. Depth is not an absolute minimum/maximum in Hz or dB; frequency and time parameters may use nonlinear scales.

### Example: an expressive bass

Start with a sounding bass preset with Filter 1 and a Distortion effect in its signal path. Name Macro 1 **AGGRESSION**. Use the four independently mapped destinations and example depths illustrated above, with **UNI** polarity for each. The sound needs active unison for the detune and stereo spread targets to take effect. Adjust the starting values and depths by ear.

At 0%, the simple unipolar routes leave the base sound unchanged. Move the macro towards 100% for a coordinated transition to a more aggressive sound. Other macros can control different musical gestures and may share destinations. Use the existing target list or MOD matrix to inspect and edit the routes.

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

Use the MPC Q-Links for real-time performance and host automation where available. See the [Macros controls](../controls/macros.md) for bank mappings. The macro count does not increase the modulation matrix capacity: each target consumes one of the shared 64 routes.

For advanced mappings and external MPC destinations, see [Modulation](modulation.md).

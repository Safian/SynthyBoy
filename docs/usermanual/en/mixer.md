# Mixer

The Mixer shows ten channel strips, from left to right: **A, B, C, D, NOISE, F1, F2, BUS 1, BUS 2, MAIN**. The first seven strips control the sources and filters; the two buses are effects returns, and MAIN controls the final stereo output.

![Mixer layout preview with illustrative values](images/mixer-layout-preview.png)

*Offline layout preview, not a hardware capture. The filter PAN dials in the illustration are labelled F-PAN on the device UI. A verified photograph is pending.*

## A strip, top to bottom

**Control reference** · [Mixer](../controls/mixer.md)

- **S (Solo)** and **M (Mute)** control the strip without changing its level. MAIN has **FX** instead of S: a lit FX button means the main effect rack is active. The bus rack bypasses are on the [FX screen](fx.md).
- **Destination** opens the routing list:

  | Strip | Choices |
  | :--- | :--- |
  | A, B, C, D, NOISE | Filter 1, Filter 2, Filter 1+2, Effects, Direct Out, Filter blend, None |
  | F1, F2 | Effects only, Direct out, None |
  | BUS 1, BUS 2 | Main, Direct, Other bus |
  | MAIN | OUTPUT (fixed, not editable) |

- **LEVEL** sets the source or return level. Drag the fader up or down; a double tap restores the default.

  | Strip | Range | Default |
  | :--- | :--- | :--- |
  | A, B, C, D | 0 .. 100% | 50% |
  | NOISE | 0 .. 100% | 25% |
  | F1, F2 | -60 .. +12 dB | 0 dB |
  | BUS 1, BUS 2 | -60 .. +6 dB | 0 dB |
  | MAIN | -60 .. +6 dB | -12 dB |

- **Stereo meters** show the left and right peaks independently, with peak hold and clip caps. Green is the normal signal range; amber approaches full scale; red indicates a hot signal. A lit clip cap marks a sample at or above full scale. Source and filter meters show the signal before final routing and mute; bus meters are after bus processing and mute, and MAIN reads the final stereo engine output before the MPC shell make-up gain and limiter. An upstream meter can remain active when the channel is not audible in MAIN.
- **PAN** places oscillator and noise signals left, center or right. **F-PAN** on F1/F2 offsets the filter cutoff between the stereo channels; it is not an output balance control and has no effect while the filter algorithm is bypassed. **B1** and **B2** send a proportion of the signal to the two effect buses. These three controls are on A–D, NOISE, F1 and F2 only. The buses and MAIN have only a level.

A switched-off oscillator or noise source is dimmed: stored settings are visible, but its Mixer controls are disabled. Switch it on from its own editor to restore control. F1 and F2 are different: bypassing the filter algorithm passes its input through, so its Mixer controls, routing and meters stay available. With linear Filter Blend enabled, a bypassed filter has unity level; the stored LEVEL is retained for when filtering resumes.

## Mute and Solo

Mute silences the selected strip's output. Solo isolates a strip while preserving the upstream and downstream paths needed to hear it, including active bus sends. An explicitly soloed strip has a bright S; an explicitly muted strip has a red M. A strip excluded by another solo has dimmed S/M indicators without changing its own mute setting. Multiple strips can be soloed. MAIN is never implicitly muted by a channel solo; its M button independently silences the final output.

For example, route Osc A to F1 and send part of F1 to BUS 1. Soloing BUS 1 keeps the needed feeder path active; independently muting F1 removes that contribution. Solo also follows modulation of the bus send while a note is playing.

Solo and Mute are saved with the preset and project. Loading a preset without them clears the stored Solo/Mute selections.

## Q-Links

Q-Links control LEVEL only; PAN, sends and destination remain touch controls.

- **Key 61:** touch a channel to select its four-knob bank: [A, B, C, D], [NOISE, F1, F2, MAIN] or [BUS 1, BUS 2].
- **XL:** Q1–Q10 are fixed in the visual strip order: A, B, C, D, NOISE, F1, F2, BUS 1, BUS 2, MAIN. Q11–Q16 are unassigned on this screen. Turning a Q-Link for a disabled generator takes no effect.

See also: [FX](fx.md) (racks and buses) · [Controls](controls.md) · [User manual](../README.md)

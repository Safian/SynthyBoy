# Mixer

Set the balance of a patch and choose which filters and effects each sound reaches.

**Open Mix.** The ten strips run left to right from oscillators A–D and NOISE through F1, F2, BUS 1, BUS 2 and MAIN. Each strip has its own meter.

![Mixer with ten strips and stereo meters](../../screens/mixer.jpg)

## A strip, top to bottom

[Numbered controls](../controls/mixer.md) · [Signal path](../signal-flow.md)

- **S (Solo)** and **M (Mute)** control the strip without changing its level. MAIN has **FX** instead of S: a lit FX button means the main effect rack is active. The bus rack bypasses are on the [FX screen](fx.md).
- **Destination** opens the routing list.

  | Strip | Choices |
  | :--- | :--- |
  | A, B, C, D, NOISE | Filter 1, Filter 2, Filter 1+2, Effects, Direct Out, Filter blend, None |
  | F1, F2 | Effects only, Direct out, None |
  | BUS 1, BUS 2 | Main, Direct, Other bus |
  | MAIN | OUTPUT (fixed, not editable) |

  **Filter 1+2** sends the source to both filter inputs. **Filter blend** divides it between them. **None** removes the destination while B1 and B2 still work. If both buses select **Other bus**, BUS 1 feeds BUS 2 and BUS 2 returns to Main.

- **LEVEL** sets the source or return level. Drag the fader vertically. Double-tap to restore its default.

  | Strip | Range | Default |
  | :--- | :--- | :--- |
  | A, B, C, D | 0 .. 100% | 75% |
  | NOISE | 0 .. 100% | 25% |
  | F1, F2 | -120 .. +12 dB | 0 dB |
  | BUS 1, BUS 2 | -60 .. +12 dB | 0 dB |
  | MAIN | -60 .. +6 dB | -9 dB |

- **DIRECT**, under the MAIN fader, sets the level of the Direct Out bus: -60 .. +12 dB, default 0 dB. It is dimmed while nothing is routed there.
- **Stereo meters** show the peak on each side. Amber means little headroom remains. A lit clip indicator means at least one sample reached full scale. Source and filter meters can move even while muted. Bus meters follow processing and mute. MAIN measures the engine output before the final gain compensation and limiter.
- **PAN** moves a source left or right. **F-PAN** on the filter strips offsets cutoff between the two sides. With a bypassed filter it has no effect.
- **B1** and **B2** send a copy to the two effect buses. Drag vertically on a send or pan field. BUS 1, BUS 2 and MAIN have no pan or send fields.

**A dimmed strip** means the oscillator or Noise is off. Switch it on in its editor. A bypassed filter passes its input through. Its LEVEL, F-PAN and destination have no effect and are dimmed.

## Try a delay send

1. Start with **Init**. Route A to Filter 1 and set F1 to **Effects only**. Leave the source sends at zero.
2. On **FX**, add [Delay](../effects/delay.md) to BUS 1. Set MIX to 100%, FEEDBACK to 20% and TIME L to 1/4. Use **Tempo** sync so that TIME L shows note values.
3. On **Mix**, set BUS 1 to **Main**. Play short notes and raise **B1** on F1 from zero to about 25%.

**Listen** — The first note stays clear as quarter-note echoes grow behind it. Lower F1's B1 send to stop new repeats. Existing echoes should fade naturally.

**Tip** — Leave MIX at 100% on this bus so the return adds only echoes. To send several sounds into one delay, raise their sends individually.

## Mute and Solo

Mute silences the selected strip's output. Solo isolates a strip while preserving the upstream and downstream paths needed to hear it, including active bus sends. An explicitly soloed strip has a bright S. A muted strip has a red M. Dim S/M indicators show a strip excluded by another solo. Its stored mute setting stays unchanged. Multiple strips can be soloed. MAIN is never implicitly muted by a channel solo. Its M button independently silences the final output.

For example, route Osc A to F1 and send part of F1 to BUS 1. Soloing BUS 1 keeps the needed feeder path active. Muting F1 removes that contribution. Solo also follows modulation of the bus send while a note is playing.

Solo and Mute are saved with the preset and project. Loading a preset without them clears the stored Solo/Mute selections.

## Q-Links

Q-Links control LEVEL, DIRECT included. Use touch for PAN, sends and destinations.

- **Key 61:** touch a channel to select its bank. The groups are A–D, NOISE/F1/F2/BUS 1 and BUS 2/MAIN/DIRECT.
- **XL:** Q1–Q10 are fixed in the same order as the ten strips and Q11 is DIRECT. Q12–Q16 are unassigned on this screen. Turning a Q-Link for a generator or filter that is off, or for DIRECT while nothing is routed to Direct Out, takes no effect.

[Filters](filters.md) · [Effects and buses](fx.md) · [Controls](controls.md) · [User manual](../README.md)

# Envelopes 1 to 6

An envelope follows a note from the first press through the release. **Env 1** shapes volume by default. Use another envelope to change brightness or pitch independently through [modulation](modulation.md).

Open the **Env** tab and choose **ENV 1–6**. The [Play](play-and-macros.md) panel remembers its own selection in the project.

![The Env page](../../screens/env.jpg)

## Try a pluck and a swell

1. Load **Init**. Open **Env 1**, turn **BEATS** off and set **DELAY** and **HOLD** to **0 ms**.
2. Set **ATTACK 5 ms**, **DECAY 250 ms**, **SUSTAIN -inf dB** (fully down) and **RELEASE 100 ms**. Hold a key for two seconds.
3. Set **ATTACK 600 ms**, **SUSTAIN -4 dB** and **RELEASE 900 ms**. Play the same note, hold it and let go.

**What you should hear** — The pluck fades while the key is still down. The swell grows gradually, holds at a lower level and trails off when you release the key.

**Tip** — Sustain sets a level. Fully up, the peak and sustain level coincide, so changing decay time alone can be hard to hear. Lower sustain first.

## Graph

**Control reference** · [Envelopes](../controls/env.md)

The graph has the whole width, with handles for DELAY, ATTACK, HOLD, DECAY, SUSTAIN and RELEASE on the curve.

- Drag a time handle to change its time. The DECAY handle changes decay time and sustain level together.
- The small handle in the middle of attack, decay and release bends the curve.
- A double tap on a handle sets it to its default. The name and value of the handle you hold are written over the graph.
- Running dots follow the sounding voices (the compact Play graph shows the newest voice). Env 1 lies faintly behind the other envelopes on the same time scale, even when their time units differ.
- **Time ruler:** marks in ms or s under the graph (beats when BEATS is on). A stage of 0 ms takes no width: drag its handle to the right to give it time.
- **Zoom and FIT.** By default the envelope fits the graph, so changing times changes the scale. Drag horizontally along the ruler under the graph to zoom the time axis (right to zoom in, left to zoom out); the scale then stays where you set it. The FIT button in the header (the icon with an arrow between two bars) makes the envelope fit the graph again. Zoomed, the envelope may run past the right edge, where its handles and playing dots are not shown. Switching BEATS preserves the zoom window's duration at the current tempo. The compact graph on the Play page always fits.
- The shaded SUSTAIN band is illustrative, not a timed stage. NOTE OFF marks the beginning of the displayed release. If a key is released before sustain, the actual release starts at the voice's current level.

## Targets

What the envelope modulates is written as small tags in the header: a dot, the name and the signed depth (for example "Filter 1 Cutoff +45%"), up to three tags, then "+n". The **TARGETS** button at the top right opens the list of routes (see [Modulation](modulation.md)). Long-press a dial to open its incoming modulation routes.

## Blocks under the graph

| Block | Controls |
| :--- | :--- |
| ADSR | ATTACK 0 .. 32000 ms (default 1), DECAY 0 .. 32000 ms (1000), SUSTAIN: the level held after decay, in dB on ENV 1 (-inf .. 0 dB) and in percent on ENV 2–6 (0 .. 100), default fully up; the middle of the dial holds a quarter of the peak (-12 dB, 25%), RELEASE 0 .. 32000 ms (14.7) |
| SHAPE | A CURVE, D CURVE, R CURVE: 0 .. 100 percent, default 60. 50 is a straight line, higher values move fast first and lower values slow first |
| LEVEL | START: the level a note begins at, END: the level the release ends at; 0 .. 100 percent, default 0. With END above 0 the volume envelope does not fade out: the note stops at that level |
| TIME | DELAY 0 .. 32000 ms, HOLD 0 .. 32000 ms; **BEATS** (LED switch: times in beats instead of ms; ranges: delay 0 .. 8, attack 0 .. 16, hold 0 .. 8, decay 0 .. 16, release 0 .. 16); **RETRIG** (LED switch: sets whether the envelope restarts when a note starts while another is held; see LEGATO on the [Master page](master-and-voice.md)) |

## Related

[LFOs](lfos.md) · [Play and Macros](play-and-macros.md) · [User manual](../README.md)

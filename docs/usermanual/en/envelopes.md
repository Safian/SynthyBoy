# Envelopes 1 to 6

An envelope shapes a value over the time of a note. Env 1 is on by default and shapes the amplitude; the others are free for the filter, the pitch or anything else you route them to (see [Modulation](modulation.md)).

![The Env page](../../screens/env.jpg)

The page shows one envelope. Use the native **ENV 1–6** sub-tabs to select the envelope you want to edit. The envelope selector on the Play page is independent; it remembers its own selection in the project.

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
| ADSR | ATTACK 0 .. 10000 ms (default 5), DECAY 0 .. 10000 ms (400), SUSTAIN 0 .. 100 percent (100), RELEASE 0 .. 10000 ms (200) |
| SHAPE | A CURVE, D CURVE, R CURVE: -20 .. +20, defaults 0, -3 and -3 |
| TIME | DELAY 0 .. 4000 ms, HOLD 0 .. 4000 ms; **BEATS** (LED switch: times in beats instead of ms; ranges: delay 0 .. 8, attack 0 .. 16, hold 0 .. 8, decay 0 .. 16, release 0 .. 16); **RETRIG** (LED switch: sets whether the envelope restarts when a note starts while another is held; see LEGATO on the [Master page](master-and-voice.md)) |

See also: [LFOs](lfos.md) · [Play and Macros](play-and-macros.md) · [User manual](../README.md)

# Envelopes 1 to 6

An envelope shapes a value over the time of a note. Env 1 is on by default and shapes the amplitude; the others are free for the filter, the pitch or anything else you route them to (see [Modulation](modulation.md)).

![The Env page](../../screens/env.jpg)

The page shows one envelope. The buttons **1 .. 6** at the top show the envelopes in use (routed somewhere, or changed from their defaults) and the one you are editing; a dot under a button marks an envelope in use, and **+** selects the next free one. The Play page shows the same envelope, and the project remembers which one.

## Graph

<!-- numbered-control-links -->

**Control reference** · [Envelopes](../controls/env.md)

<!-- /numbered-control-links -->

The graph has the whole width, with handles for DELAY, ATTACK, HOLD, DECAY, SUSTAIN and RELEASE on the curve.

- Drag a time handle to change its time. The DECAY handle changes decay time and sustain level together.
- The small handle in the middle of attack, decay and release bends the curve.
- A double tap on a handle sets it to its default. The name and value of the handle you hold are written over the graph.
- A dot and a soft line follow the playing voice; Env 1 lies faintly behind the other envelopes on the same time axis.
- **Time ruler:** marks in ms or s under the graph (beats when BEATS is on). A stage of 0 ms takes no width: drag its handle to the right to give it time.
- **LOCKED / FREE** (button at the top left of the graph). LOCKED (default): the envelope always fills the graph, so changing times changes the ruler, not the picture. FREE: a horizontal drag along the ruler zooms the time axis; the envelope may run past the right edge, where its handles cannot be touched. The compact graph on the Play page is always locked.

## Targets

What the envelope modulates is written as small tags between the envelope buttons and TARGETS: a dot, the name and the signed depth (for example "Filter 1 Cutoff +45%"), as many as fit, then "+n". The **TARGETS** button at the top right, with the number of targets, opens the list of routes (see [Modulation](modulation.md)).

## Blocks under the graph

| Block | Controls |
| :--- | :--- |
| ADSR | ATTACK 0 .. 10000 ms (default 5), DECAY 0 .. 10000 ms (400), SUSTAIN 0 .. 100 percent (100), RELEASE 0 .. 10000 ms (200) |
| SHAPE | A CURVE, D CURVE, R CURVE: -20 .. +20, defaults 0, -3 and -3 |
| TIME | DELAY 0 .. 4000 ms, HOLD 0 .. 4000 ms; **BEATS** (LED switch: times in beats instead of ms; ranges: delay 0 .. 8, attack 0 .. 16, hold 0 .. 8, decay 0 .. 16, release 0 .. 16); **RETRIG** (LED switch: sets whether the envelope restarts when a note starts while another is held; see LEGATO on the [Master page](master-and-voice.md)) |

See also: [LFOs](lfos.md) · [Play and Macros](play-and-macros.md) · [User manual](../README.md)
</Content>

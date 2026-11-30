# Envelopes 1 to 6

Chapter 5.8 of the [user guide](../SynthyBoy-MPC-User-Guide.md). Checked against `core/src/param_table.cpp` and `shell-mpc/overlay/env_ui.h`.

The Env page shows one envelope. The buttons **1 .. 6** at the top show the envelopes in use (routed somewhere, or changed from their defaults) and the one you are editing. **+** selects the next free envelope; choosing writes nothing. A dot under a button marks an envelope in use. The Play page shows the same envelope, and a project remembers which one. An envelope shapes a value over the time of a note: Env 1 is switched on by default and shapes the amplitude; the others are free for the filter, the pitch or anything else you route them to (see [Modulation](modulation.md)).

**Graph.** The graph has the whole width. The handles for DELAY, ATTACK, HOLD, DECAY, SUSTAIN and RELEASE sit on the curve. Drag a time handle to change its time; the DECAY handle changes the decay time and the sustain level together; the small handle in the middle of attack, decay and release bends the curve; a double tap on a handle sets it to its default. The name and value of the handle you hold are written over the graph. A dot and a soft line follow the playing voice; Env 1 lies faintly behind the other envelopes on the same time axis.

**LOCKED / FREE** (the button at the top left of the graph). LOCKED is the default: the envelope always fills the graph, so changing the times changes the **time ruler** under the graph, not the picture. FREE: a horizontal drag along the ruler zooms the time axis; the envelope may then run past the right edge, and the handles beyond it cannot be touched. Switching back to LOCKED fits the picture again. The compact graph on the Play page is always locked.

**Time ruler.** Marks in ms or s under the graph (in beats when BEATS is on). A stage of 0 ms takes no width in the graph: drag its handle to the right to give it time.

**Targets.** What the envelope modulates is written as small text tags between the envelope buttons and TARGETS: a dot, the name and the signed depth (for example "Filter 1 Cutoff +45%"), as many as fit, then "+n". The **TARGETS** button at the top right, with the number of targets, opens the list of routes with depth, UNI/BI, ON/OFF, remove and ADD TARGET (see [Modulation](modulation.md)).

**The three blocks under the graph** (one Q group each):

- **ADSR** (Q 1 - 4): ATTACK 0 .. 10000 ms (default 5), DECAY 0 .. 10000 ms (400), SUSTAIN 0 .. 100 percent (100), RELEASE 0 .. 10000 ms (200).
- **SHAPE:** the curve of each stage, A CURVE, D CURVE and R CURVE: -20 .. +20, defaults 0, -3 and -3.
- **TIME:**
  - DELAY 0 .. 4000 ms and HOLD 0 .. 4000 ms.
  - **BEATS** (LED switch): the times are in beats instead of milliseconds. Ranges in beats: delay 0 .. 8, attack 0 .. 16, hold 0 .. 8, decay 0 .. 16, release 0 .. 16.
  - **RETRIG** (LED switch; its parameter is "Legato Inverted"): what an envelope does when a note starts while another is held. Its exact behaviour in combination with the Legato switch of the Master page is to confirm on the device (chapter 11).

To confirm on the device (chapter 11): the RETRIG behaviour, and the Init sound's envelope routing.

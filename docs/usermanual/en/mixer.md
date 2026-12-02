# Mixer

Checked against `shell-mpc/overlay/mixer_ui.h` and `core/src/param_table.cpp`.

Ten channel strips, side by side, from left to right: **A, B, C, D, NOISE, F1, F2, BUS1, BUS2, MASTER**. A tap on a strip selects it.

**Each strip** (top to bottom):

- **Power button.** For the oscillators, Noise and the filters it is the On switch of that source. On BUS1, BUS2 and MASTER it is the FX switch of that rack: lit means the rack's effects are active (the parameters are "Bus 1 FX Bypass", "Bus 2 FX Bypass" and "Main FX Bypass", shown inverted).
- **Destination button** (a tap opens the list):
  - A, B, C, D, NOISE: Filter 1, Filter 2, Filter 1+2, Effects, Direct Out, Filter blend, None (default Filter 1 for the oscillators).
  - F1, F2: Effects only, Direct Out, None.
  - BUS1, BUS2: Main, Direct, Other bus.
  - MASTER: no destination control; the master always goes to the output.
- **LEVEL fader** with a peak meter beside it. Ranges:
  - A, B, C, D: 0 .. 100 percent (default 50).
  - NOISE: 0 .. 100 percent (default 25).
  - F1, F2: -60 .. +12 dB (default 0).
  - BUS1, BUS2: -60 .. +6 dB (default 0).
  - MASTER (Master Volume): -60 .. +6 dB (default -12).
  
  Drag up and down; a double tap sets the default. The meter shows the peak with a slow falling hold line.
- **PAN** (-100 .. +100 percent), and **B1** and **B2**, the sends to bus 1 and bus 2 (0 .. 100 percent). PAN and the sends exist on A, B, C, D, NOISE, F1 and F2 only; the buses and MASTER have only a level.

**Mute and Solo.** The strips have a MUTE and a SOLO button. They are part of the preset and of the project: saving a preset or a project keeps which strips are muted or soloed, and loading a preset or a project replaces them. A preset that was saved with nothing muted clears any mute or solo that was on.

**Q-Link knobs.** The Q-Links turn the LEVEL faders only, not PAN or the sends (those are touch only). On the Key 61 the four knobs follow the banks: [A B C D], [NOISE F1 F2 MASTER], [BUS1 BUS2]. Touching a strip makes its bank the active one. On the XL the strips map to knobs 1 - 4 (A to D), 5 - 8 (NOISE to MASTER) and 9 - 10 (BUS1, BUS2) in strip order, with the active bank on knobs 1 - 4.

To confirm on the device: the meter scale and colours, and the routing text that the old guide described above the strips (it is not in the code).

# Convolve

Apply a cabinet, plate or room sound using an impulse response.

**FX → MAIN → + → Convolve** · [Other racks](../en/fx.md#racks-and-slots)

![FX · Convolve · Main on MPC](../../screens/fx_convolve_main.jpg)

**Numbered controls** · [Main](../controls/fx-convolve-main.md) · [Tail](../controls/fx-convolve-tail.md)

## How it works

- **IMPULSE** selects None or the preset’s impulse response. **SIZE** stretches it and **TONE** changes its colour. **PRE-DELAY** separates it from the attack, or choose **SYNC** and **DIVISION**.
- **SCALING** sets **ATTACK** and **DECAY** relative to the response or in seconds. The graph shows the wet gain envelope over the stretched duration.
- On **TAIL**, **DAMP** shapes the response and **MIN PHASE** selects its minimum-phase version. **IR GAIN** adjusts the response level before **MIX** blends it with the original. **LEVEL** controls the output.

## Try it · Compare a cabinet with a room

1. Load **Dusty Rhodes Keys**. Select its Convolve card and choose Preset IR if needed. Play short notes and compare dry and wet with MIX.
2. Repeat with **Marimba Layer Keys** for a small room or **Glass Ping Pluck** for a plate. Increase PRE-DELAY slightly to separate the attack from the reflections.
3. Shorten DECAY until the end of one note leaves space for the next.

**Listen for** — The short cabinet changes the tone immediately. A small room adds early reflections and the plate leaves a brighter tail.

**Tip** — If the graph reports a missing impulse, the dry signal passes unchanged. Check the preset and installed content.

[All effects](../en/fx.md#the-16-effects) · [Factory impulses](../factory-content.md#impulse-responses) · [User manual](../README.md)

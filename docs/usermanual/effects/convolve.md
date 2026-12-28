# Convolve

Apply a cabinet, plate or room sound using an impulse response.

**FX → MAIN → + → Convolve** · [Other racks](../en/fx.md#racks-and-slots)

![FX · Convolve · Main on MPC](../../screens/fx_convolve_main.jpg)

**Numbered controls** · [Main](../controls/fx-convolve-main.md) · [Tail](../controls/fx-convolve-tail.md)

## How it works

- **IMPULSE** opens a list: None, the impulse responses of the preset by name, and below them the SD card, the plugin’s content and USB drives. Open a folder and tap a WAV file to load it. A preset holds up to four impulses and every Convolve chooses its own; a new file takes a free place first. The first 524,288 samples of a file count, about 11 seconds at 48 kHz.
- **SIZE** shortens or stretches it, from a fifth of its length at 10% to five times at 1000%, and **TONE** limits its band. **PRE-DELAY** separates it from the attack, in milliseconds or, with **SYNC**, as a note value.
- **ATTACK** (up to 3 seconds) fades the response in and **DECAY** (up to 40 seconds) fades it out. At the top position DECAY adds nothing.
- On **TAIL**, **DAMP** shapes the response and **MIN PHASE** selects its minimum-phase version. **IR GAIN** adjusts the response level before **MIX** blends it with the original. **LEVEL** controls the output.

## Try it · Compare a cabinet with a room

1. Load **Sunday Slippers** and add a Convolve card. Choose **cabinet colour** under IMPULSE. Play short notes and compare dry and wet with MIX.
2. Repeat with **small room** and **plate**. Increase PRE-DELAY slightly to separate the attack from the reflections.
3. Shorten DECAY until the end of one note leaves space for the next.

**Listen for** — The short cabinet changes the tone immediately. A small room adds early reflections and the plate leaves a brighter tail.

**Tip** — If the title bar reports a missing impulse, the dry signal passes unchanged. Load the file again with IMPULSE.

[All effects](../en/fx.md#the-16-effects) · [Factory impulses](../factory-content.md#impulse-responses) · [User manual](../README.md)

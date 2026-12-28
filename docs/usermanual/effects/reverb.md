# Reverb

Place a sound in a simulated space with a controllable tail.

**FX → MAIN → + → Reverb** · [Other racks](../en/fx.md#racks-and-slots)

![FX · Reverb · Main on MPC](../../screens/fx_reverb_main.jpg)

**Numbered controls** · [Main](../controls/fx-reverb-main.md) · [Mod](../controls/fx-reverb-mod.md)

## How it works

- **ALGORITHM** picks the space. Plate is dense and still. Hall is wide and gently moving. Vintage is a classic studio tank with every part adjustable. Space is one long loop with audible repeats. Abyss smears the sound into an endless wash.
- **MAIN** has **PRE-DELAY**, **SIZE**, **DECAY**, the two cuts, **MIX** and **LEVEL**. A knob shows only where the algorithm uses it: a Plate gets longer with SIZE alone. In Hall and Space the cuts work on every pass, so the tail loses more the longer it rings.
- **MOD** holds the movement: **RATE** and **DEPTH** (in Plate: **DAMPING** and **WIDTH**). Abyss adds **DIFFUSION** and **PATTERN**, Vintage its diffusion and the sizes of its tank and input. **FORCE ALL** exempts every Reverb in this instrument from the effect budget. This leaves less processing time for voices.

## Try it · Keep a lead clear in a hall

1. Play a short melody. Choose Hall, set DECAY near 35% and MIX near 15%.
2. Increase PRE-DELAY from zero toward 25 ms. Leave a rest after the final note.
3. Turn HIGH CUT up if the tail competes with the next phrase.

**Listen for** — The lead’s first transient comes through before the room blooms. A short pause reveals the length and brightness of the tail.

**Tip** — On Key 61, check the device budget before enabling FORCE ALL.

[All effects](../en/fx.md#the-16-effects) · [Device limits](../quality-and-devices.md#heavy-effects-on-gen-1-mpc-key-61) · [Convolve](convolve.md) · [User manual](../README.md)

# Mixer

The Mixer shows ten channel strips side by side, from left to right: **A, B, C, D, NOISE, F1, F2, BUS1, BUS2, MASTER**. Tap a strip to select it.

![The Mixer](../../screens/mixer.jpg)

## A strip, top to bottom

<!-- numbered-control-links -->

**Control reference** · [Mixer](../controls/mixer.md)

<!-- /numbered-control-links -->

- **Power button.** On the oscillators, Noise and the filters it is the On switch of that source. On BUS1, BUS2 and MASTER it is the FX switch of that effect rack: lit means the rack's effects are active.
- **Destination button** (tap to open the list):

  | Strip | Choices |
  | :--- | :--- |
  | A, B, C, D, NOISE | Filter 1 (default for the oscillators), Filter 2, Filter 1+2, Effects, Direct Out, Filter blend, None |
  | F1, F2 | Effects only, Direct Out, None |
  | BUS1, BUS2 | Main, Direct, Other bus |
  | MASTER | none: the master always goes to the output |

- **LEVEL fader** with a peak meter beside it (the meter shows the peak with a slowly falling hold line). Drag up and down; a double tap sets the default.

  | Strip | Range | Default |
  | :--- | :--- | :--- |
  | A, B, C, D | 0 .. 100 percent | 50 |
  | NOISE | 0 .. 100 percent | 25 |
  | F1, F2 | -60 .. +12 dB | 0 |
  | BUS1, BUS2 | -60 .. +6 dB | 0 |
  | MASTER (Master Volume) | -60 .. +6 dB | -12 |

- **PAN** (-100 .. +100 percent) and the sends **B1** and **B2** to bus 1 and bus 2 (0 .. 100 percent). PAN and the sends exist on A, B, C, D, NOISE, F1 and F2 only; the buses and MASTER have only a level.

## Mute and Solo

Every strip has MUTE and SOLO buttons. They are part of the preset and of the project: saving keeps which strips are muted or soloed, and loading replaces them. A preset saved with nothing muted clears any mute or solo that was on.

## Q-Links

The Q-Link knobs turn the LEVEL faders only; PAN and the sends are touch only.

- **Key 61:** the four knobs follow three banks: [A B C D], [NOISE F1 F2 MASTER] and [BUS1 BUS2]. Touching a strip makes its bank the active one.
- **XL:** knobs 1 - 4 turn A to D, 5 - 8 turn NOISE to MASTER and 9 - 10 turn BUS1 and BUS2, with the active bank on knobs 1 - 4.

See also: [FX](fx.md) (racks and buses) · [Controls](controls.md) · [User manual](../README.md)
</Content>

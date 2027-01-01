# Reverb

`core/engine/fx/fx_reverb.h` (pre-delay, mix, choice), `reverb_cores.h` (the five networks), `vintage_rate.h` (inner sample rate), `core/include/synthyboy/reverb_model.h` (shared numbers, nominal tail). One path. Measured at 48 and 44.1 kHz with single clicks; knobs are positions x = 0 .. 1.

Order: input -> network -> pre-delay of the wet signal (0 .. 2.5 s) -> mix (wet sin^2 a, dry 1 - sin^4 a, a = 0 .. a quarter turn over the knob). Every network takes the mean of both channels but the Hall, which is stereo.

Two shelves serve Low Cut and High Cut of all networks but the Plate: second order, Q 0.3, -24 x^2 dB, at 90 + 270 x Hz and 3333 - 1000 x^2 Hz. They are **inside** the loop of Hall and Space (each round loses again) and **before** the network of Abyss and Vintage.

| Network | Structure | Size | Decay | Rate, Width | Others |
|---|---|---|---|---|---|
| Plate | per side six all-passes (g 0.68), one short stage, five parallel recirculating lines; left and right mixed by Width | s = 1 - (1 - x)^6 moves the lines from 816 .. 1049 to 2011 .. 2586 samples and is the loop gain, 0.97 s | not used | Width is the stereo width | the cuts are pairs of one-poles (tables in `reverb_model.h`); High Cut 100 % closes it |
| Hall | two chains of three all-passes (g 0.625), each fed back into the other side | lengths x 2^(5 x) | loop gain exp(-k 2^(5 size - 10 decay)), k = 1.83 / 1.63 | 2 Rate Hz, Width x 1.95 ms | |
| Vintage | the tank of Dattorro 1997 at 29761 Hz (see `sources.md`) | tank gain | damping one-pole (more is brighter) | (16 rad/s) x^2, Width x 16 samples | Tone, Shape: diffusion; Scale A, B: tank and input lengths |
| Space | input line -> shelves -> two all-passes (g 0.625) -> output and back, at 44.1 kHz | loop 8192 x samples, all-passes 2352 x and 3792 x; at 0 full length | the loop gain itself | 5.5 Hz x, Width x 410 samples of the input tap only | |
| Abyss | per side 24 (two patterns: 12) all-passes, a 60 Hz high pass in the loop; both sides are fed one sample later by the **mean** of both ends | lengths x (1 + 10 x^2) | the loop gain itself | rate 0.0264 + 22300 x^12 Hz (at 0 it stands still), offset 0.8 s x Width^9 of every all-pass, the same on both sides | Shape: five length patterns; Tone around 0.5: g = 0.86 / 0.91 +- a cube, up to 0.96 / 0.98 |

Facts worth keeping:

- An echo whose shape depends on the moment of the click means an inner sample rate. The Space was found that way; at a host rate of 44.1 kHz it is sample exact without conversion. The way in is a 4 point Lagrange interpolation, the way out the sinc table of the Vintage: within 0.8 dB of the measured colour up to 20 kHz. The conversion there and back takes 304 frames at 48 kHz.
- The sweeps of Hall, Space and Abyss move only while the network sounds.
- A figure eight loop (Hall), a loop per side and a loop from the mean of both sides (Abyss) differ only in the late tail; the second round of a click tells them apart.
- Difference to the reference: Abyss -55 dB and below, Space -46 .. -59 dB at whole sample lengths, Plate 0.02 dB in every time window. The 60 reverbs of the sample presets: level 0.01 dB (median), 0.19 dB (largest).
- Not modelled: at 44.1 kHz the Plate of the reference rounds its lengths to other numbers (up to 10 samples from ours). The first 0.4 s of the Hall, while it glides from Size 42 % to its own, follow the reference in level and colour but not in the fine phase ([m-1311](../measurements/README.md#m-1311)). The glide of a changed Size is 65 ms (measured on the Hall only, `HYPOTHESIS` for the others).

- The Plate loses highs in its loop with Rate: one pole per line, coefficient 0.8 rate^2 at 48 kHz ([m-1278](../measurements/README.md#m-1278)). The pre-delay reads linearly between samples, on Vintage with a cubic.
- **Moved settings:** Size of the Abyss glides sample by sample. The pre-delay fades in 30 ms from the old place of its line to the new one, once the line has recorded that: a moving read position would bend the pitch of the wet signal (only steps below 0.5 ms glide). Convolve does the same. A changed Type fades the wet part out in 10 ms, wipes the rings of the old network a slice of 8192 floats per call and fades the new one in; the networks share one storage, so a new one must find silence.

# Granular oscillator

Code: [granular.cpp](../../core/granular/src/granular.cpp), [granular.h](../../core/granular/include/synthyboy/granular/granular.h); the keys are read in [lib_osc.cpp](../../core/engine/osc/lib_osc.cpp).

## Rate and length (`GrainRates::resolve`)

| Mode | Grains per second | Length |
| --- | --- | --- |
| Free | `gran.density` | `gran.length` |
| BPM Sync | one per `gran.density_beat` | `gran.length_beat` |
| Grains / Percent | `gran.density_grains` / length: that many grains sound at the same time | `gran.length_percent` of the time between two grains, 5 to 800 % |

Defaults: Grains 7.5, length 625 ms. The density knob follows a fourth power, the length knob a square.

The period between two grains is a whole number of samples, rounded down ([m-1310](../measurements/README.md#m-1310)).

## Window (`makeWindow`)

- Hann, Welch, Blackman-Harris, Triangle: Window Amount `a` blends the shape into a rectangle.
- Tukey: the two slopes take the share `a` of the grain. Trapezoid: a ramp over the first `a / 2`, then level.
- Gaussian: exp(-1000 a d^2), d the distance from the peak. Sinc: sin(k d) / (k d), k = 0.1 + 10 a.
- Exp Decay: exp(-100 a^2 x). The reversed one is its mirror image.
- Skew moves the peak from the middle to either end. Trapezoid and the Exp shapes ignore it.
- There is no other ramp at the edges: a rectangle starts and ends at once.

Every shape is one table read at c = c0 + c1 u + c2 |u - 0.5|, so the vector kernel has one path.

## Level of a grain

n = grains together in one cloud (length x density, rounded up), U = unison voices. n U is at most `gran.max_grains`:

- U = 1, n = 1: 1
- U = 1: 0.7071 exp(-0.122 sqrt n)
- U > 1: exp(0.351 + 0.0288 U - 0.122 sqrt(n U))

## Random settings

Every grain draws its own value. Gain: lowered by up to the share. Pitch: +- the semitones. Length: +- share^4. Window Amount and Warp: +- half the share. Skew: +- the share. Position: +- 0.135 of the file by share^4, wrapping round its ends. Pan: up to one side, where a grain is 4.4 dB louder than in the middle.

The levels: [m-1289](../measurements/README.md#m-1289).

## Warps

- The Dist warps shape the sample of every grain with the grain's own amount, in front of its window, once. The sum of the grains is not shaped again. A random warp does nothing while the amount is 0.
- The LPF / HPF warps follow the Dist warps, whichever slot they are in, and take no random amount. RM and AM are placed the same way (`HYPOTHESIS`, not measured). `LibOsc::renderType`, `postWarp`.
- Quantize steps the phase of a table: Granular, Sample and Spectral do not read it.

[m-1315](../measurements/README.md#m-1315). Test: `dist_warp_is_in_the_grains_only_and_quantize_does_nothing_to_a_file`.

## Start of a note

- Jump Start (on by default): the cloud sounds as if it had run before the note. A grain of age `a` started where the head was then, |scan speed| x `a` earlier in either direction of the scan, wrapping before the start of the file; a forward grain that has read past the end of the file is not started, unless Loop Grains folds it into the loop (see Loops). Random lengths count grains up to the longest length. Without it the first grain starts at age 0.
- [m-1203](../measurements/README.md#m-1203). Test: `granular_jump_start_continues_a_running_cloud`.

## Loops

- `loopGrains` and its loop crossfade are active only while a loop mode is active (`loopMode != none`, and not `tailed` after `releaseLoop`).
- A looped grain acts only at the marker it runs towards (a forward grain that starts in front of the loop plays the file up to it; a backward one that starts in front of it turns there at once):

  | Loop | forward grain at the end | backward grain at the start |
  | --- | --- | --- |
  | Forward, Tailed | wraps | turns |
  | Reverse | turns | wraps |
  | Ping-pong | turns | turns |

  A turned grain is mirrored at the marker and runs on the other way. Where the crossfade is a fade-in after a wrap (no room on the other side), a grain on its way to that marker takes it too, so that a turn there has no jump (`foldAtMarker`).
- Ping-pong, Jump Start: a forward grain from before the note that is already past the loop end turns only if it started in the last 5 % of the file, else it wraps. Read from single grains of the reference on files of 2, 4 and 8 s at 100 % scan; at scan rates near 0 it turns longer than that.
- Level against the reference, three samples, 250 ms windows, four notes: Forward, Reverse and Ping-pong within 0.2 dB without a crossfade, except the first window of Ping-pong (up to 0.7 dB). With random direction (many grains averaged) within 0.4 dB. With a crossfade of half the loop up to 2.6 dB.
- Tests: `granular_loop_grains_turn_at_the_markers`, `granular_loop_grains_crossfade_boundary`.
- Reverse loop mode starts at `lo` (or `hi` when `scanSpeed < 0`), scans forward into the loop until hitting the loop end, then latches and loops backwards inside `[l0, l1]`.
- Tests: `granular_reverse_mode_scans_forward_to_loop_end_then_loops_backwards`, `granular_loop_grains_is_gated_on_active_loop_mode`, `granular_forward_loop_first_500ms_jump_start_and_loop_grains`.

## The cloud as a modulator

Another oscillator's warp (FM, PD, AM, RM) does not read the cloud but one grain of the last unison voice: the first of the note until it ends, then the next one that starts. It is read with its pan, without the level above and before the oscillator's volume (`GranularVoice::process`, `tapLeft`).
[m-1204](../measurements/README.md#m-1204). Test: `granular_modulator_follows_one_grain`.

## Limits

`gran.max_grains` (128) goes round the unison clouds (the last ones get what is left over), and a cloud has at most 48 grains (`kMaxGrains`). A spawn that finds no free grain is skipped. Limits 2 .. 24 with one and two clouds: [m-1205](../measurements/README.md#m-1205). Test: `granular_level_counts_at_most_the_grains_that_may_sound`.

`Quality::maxGrains` limits the grains of all notes and oscillators of an instance together: 256 at low, none in the tiers above, 1024 in the profiles medium and high of the MPC shell (`HYPOTHESIS`: four times low, the XL is not measured). `SynthEngine::shareGrains` divides it by the clouds that play. A cloud whose share is below length x density starts its grains length / share apart, so it stays even. A pool of a fixed size is the usual practice: [Clouds](https://github.com/pichenettes/eurorack/blob/master/clouds/dsp/granular_sample_player.h) has 32 to 57 grains, drops a grain that finds none free and reads with a cheaper interpolation while many play.

## Mip levels\n\nA grain between two sample levels is rendered once for each, with its share ([anti-aliasing](antialiasing.md#mip-level-blend)).\n\n## Kernel (`plainRun`)

A grain with rate modulation, pointwise warp, phase distortion, loop wrap or crossfade runs four samples at a time with the operations of the loop per sample (same bits, `granular_four_wide_form_gives_the_bits_of_the_per_sample_loop`). The others play through one vector loop:

- the position counts in 2^-24 frames, in integers, from the double of the grain every 32 samples;
- the window is a line between two of its values, 32 samples apart in a grain of at least 16384 samples, 8 apart from 4096 on; the steep shapes (Gaussian, Sinc, Exp) need four times the length. The error against a value per sample is at most -73 dB (Exp at 100 %), -86 dB and less for the others;
- the cubic is Laurent de Soras' form of the Hermite read, two groups of four samples interleaved.

Cost on the Key 61: [m-1181](../measurements/README.md#m-1181) to [m-1184](../measurements/README.md#m-1184).

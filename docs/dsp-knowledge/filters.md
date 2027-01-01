# Filters

## Analog model

- The resonant section (`AnalogLoop` in `core/engine/voice/core_filters.h`) is a state variable section with a fixed loss of 2 (Q 0.5) whose input is `tanh (u + k bp)`. The small-signal loss is `2 - k` with `k = 2.16 sqrt (r) + 0.0304 r` per dB of drive (r = resonance 0 to 1), so the level at the cutoff rises over the whole knob. From k = 2 on (about 86 percent without drive) the section oscillates and the tanh bounds it.
- One tanh per sample and channel bounds both the drive and the resonance: the feedback sum is solved linearly first, then saturated. The denominator stays positive for k < 4.
- The 24 dB styles put a linear section with Q 1 in front. It has no saturator of its own.
- The input gain is `drive / (2 r + 1)`, the output gain `1 / sqrt (drive)` in the plain styles.
- Tests: `filter_response_analog_resonance_rises_over_the_whole_knob`, `filter_unit_clean_keeps_the_small_signal_level_and_saturates_less`.

## Dirty model

The laws of this and the next model are fitted to measured responses.

- The resonant section (`DirtyLoop`) is the Sallen-Key form with the saturator inside the loop: `V = (N (s) u + k s tanh (V)) / (s + 1)^2`, output `tanh (V)`. In observer form it needs two states and one tanh for every blend. The loss is fixed at 2, so the section stays bounded for every feedback.
- Small-signal laws: `k = 0.105 + 2.055 sqrt (r) + 0.0013` per dB of drive; input gain `a (r) + (d - 0.45) h (r)` with `h` between a raw and a resonance-compensated form by style. The output gain is constant: the drive raises the level until the tanh holds it.
- The 24 dB styles put a linear section with loss 2 in front.

## Diode model

- Linear part: four stages with the couplings 1, 1/2 1/2, 1/2 1/2, 1, that is `x^4 + 4 x^3 + 4.75 x^2 + 1.5 x` with `x = s / wc`, plus a small damping from stage 4 (0.172 on this scale). A 27 Hz high pass sits behind the feedback sum.
- The loop feedback is `0.7 + 16.3 r^3` (in eighths of the scale above), the input gain follows `0.5 k + 1`, so the level falls while the peak grows.
- Saturators: tanh at the feedback sum, before the 27 Hz high pass, and at the states of stages 1 to 3. Stage 4 is a plain one pole.
- The front high pass is a two pole section with Q 1. 12 dB style: corner at half the cutoff, mixed in by the square of the blend. 24 dB style: the corner moves from cutoff 2^-9 to 2^-1.
- The feedback sum is solved without delay. The stage saturators enter as `tanh (y) - y` of the old states, so the elimination keeps constant coefficients.
- Test for both models: `filter_response_dirty_and_diode_resonance_rises_against_a_falling_passband`.

## ARM filter comparisons

The moving and settled filter paths are measured on the Key 61 and the XL (isolated: [m-1090](../measurements/README.md#m-1090), [m-1091](../measurements/README.md#m-1091); transitions: [m-1092](../measurements/README.md#m-1092), [m-1093](../measurements/README.md#m-1093); full sweeps: [m-1094](../measurements/README.md#m-1094), [m-1095](../measurements/README.md#m-1095); loop forms: [m-1082](../measurements/README.md#m-1082), [m-1084](../measurements/README.md#m-1084), [m-1086](../measurements/README.md#m-1086), [m-1088](../measurements/README.md#m-1088)), and the dynamic loop stays separate from the fixed path.

## Preparing voice filters

[Voice resource batches](../../core/engine/synth_engine_voice_resources.cpp) allocate stereo storage only for requested payloads. The delay lines of a filter are one block for both sides. Oscillator storage is independent. A mixed request can allocate several smaller vectors on the worker. Pending batches arrive in dependency order after stack reversal. The audio thread moves ownership, then retires the emptied batch. A subsequent worker pass or shutdown reclaims the container. Prepared filter capacity stays available for later switches.

The [allocation probe](../measurements/README.md#m-1104) separates the first process-wide footprint from steady switching and engine shutdown. Its C++ counters do not cover every allocator. [Failure injection](../measurements/README.md#m-1105) checks unwinding and a bounded retry for allocation failure. A persistent failure leaves the mask outstanding until the next service call. The audio thread never waits for the worker. The [handoff trace](measurement.md#paced-sweep-and-resource-readiness) distinguishes waiting for a resource from the cost of adopting it.

## Facts

- `filters::filterUses (model, style, control)` says which controls a style reads; the Filter page and the FX Filter dim the others. `tools/filter-control-map` renders every style with each control at two settings and compares the result with that table; run it after changing a filter.
- `CoreFilter::phaserPair` interleaves adjacent stereo state pairs on load and reverses the layout on store. Every all-pass stage advances even when its output tap has zero weight. A later blend change can expose its history.

- The EMS Ladder runs in `StageFilter` (`core/filters-extra/src/stage_filter.cpp`): a linear loop, Drive is gain only.
- The core Phaser packs both channels once per ramp. Identical trajectories share each setup and copy the final memo to the right channel. When both sides move independently each keeps its own setup. Two consecutive all-pass stages flush their states together after computing the signal in stage order.

- In the two-stage Analog filter, the full-period NEON path packs both stereo stages into one vector. The second stage consumes the first stage’s output four samples later inside the same call. Priming and draining preserve sample indices and both stage states across calls. Short blocks, scalar mode and feedback saturation keep the general path.
- Full control periods use fixed-length stereo bus mixing. The first contribution initializes the bus and subsequent contributions add to it. Two active sends with the same accumulation state share one source read. With no auxiliary gates or declick, NEON adds the scaled target directly to the destination and retains its final sample. Partial blocks retain the variable-length path.

- The core Diode (model 4) is a separate implementation (`core/engine/voice/core_filters.h`,
  tridiagonal trapezoidal solve, see [Diode model](#diode-model)). Cost on the Key 61:
  [m-063](../measurements/README.md#m-063), [platform-key61.md](platform-key61.md).
- Key tracking follows the note with its glide, one octave per octave at 100 % from key 32: [m-1218](../measurements/README.md#m-1218). `test: filter_keytrack_glides_with_the_note`
- PZ SVF (`core/filters-extra/src/pole_zero.cpp`, run by `SpaceFilter`): four drawn graphs, the corners A (0, 0), B (1, 0), C (0, 1), D (1, 1) of the X / Y pad (`filterN.formant.x / .y`), each with eight sections in series and a gain; stored as `StateContent::filterDrawings` (`filter_drawings`), no drawing = the input as it is. The laws are fits to measured responses (one graph: at most 0.02 dB, mostly 0.002 dB; a blend of four different graphs: at most 0.07 dB):
  - frequency of a pole or zero `514.5 Hz 2^(11.287 (position - 0.5 + cutoff knob - 0.5))`, the poles held to 8 Hz .. 20 kHz; bilinear at the double rate;
  - `Q = 0.5 + 52.983 u^4`, `u = clamp (position + 2 resonance - 1)`, for poles and zeros;
  - kinds: 0 high pass, 1 low pass, 2 off, 3 all pass, 4 band cut (a double real zero pair, scaled by half the damping and a measured correction of at most 6 %, `kBandCutMore`), 5 notch, 6 soft notch (zero damping `1.6568 u^4`), 7 zeros (a free zero pair, scaled by the DC value of the poles); only kind 7 reads the zero pair;
  - gain `(2 g)^2`, `g` weighted between the corners;
  - between the corners the radius of the poles, the cosine of their angle and the numerator coefficients are weighted linearly (an off section has its poles at the origin), not the frequencies;
  - drive `(1 + d)^4` in front of the sections, saturation behind them: straight up to 0.3258 of the limit of the common cubic, then a parabola that ends level at twice that. The dry part of the mix is the input before the drive. On a full drive saw the harmonics still differ by up to 6.6 dB (rms 2.7 dB), at 50 % by up to 1.0 dB (rms 0.3 dB): the source reaches the saturation band limited to the host rate.

## Voice starts

- The fresh voice tick sets both filter targets and resets the histories before rendering, including disabled filters. The zero-output shortcut excludes fresh voices. A legato continuation keeps its filter history.
- A retrigger reuses the voice’s oscillator and LFO settings under their existing snapshot and modulation checks. Preparation invalidates them. Each envelope still advances normally. Only envelopes read by matrix routes or custom LFO points need a separate preview at note start.
- Wavetable lanes keep identical ramp endpoints across steady ticks. A changed tick, a phase modulation increment or a silent pitch update requires a fresh ramp comparison. Fixed start phases still consume every lane’s random draw.

- The single-lane double-rate path uses the same FIR history when only one wavetable cycle is available. It keeps the gain ramp and advances by a constant integer step only at fixed pitch. For a power-of-two cycle, the integer core extracts sample addresses from that phase while NEON uses its remaining high-24-bit fraction for Hermite interpolation. The gain ramp keeps the same multiply and add order in four lanes. A pending edge correction, table transition or forced shared ramp uses the general renderer.

## Stage filters

`StageFilter::set ()` returns at once for unchanged arguments, except after a block whose cutoff was read per sample. The loop computes everything that depends on the coefficients alone (ladder inputs, damping limits) only when a coefficient moves (`derive ()`), and the four ladder stages in closed form. Cost with one oscillator: [m-1188](../measurements/README.md#m-1188).

- **State variable stages with a loud signal** ([m-1300](../measurements/README.md#m-1300)):
  - the damping that grows with the square of the band pass state is lost inside the integrator of that state: the high pass output (and so a notch) is `in - low - k band` with the plain `k`;
  - the gain `(1 + 4 r var) / (1 + 4 r)` stands in front of the stage;
  - a second stage saturates its input with the same cubic; at the cutoff its damping does not grow, at the frequency of Var it does;
  - in the 18 dB types the one pole stage comes first, and the gain stands in front of the second saturation.
- **Cutoff 100 %, loud** ([m-1324](../measurements/README.md#m-1324)): with a saw the high pass types and Add Bass differ from the reference at about -50 dB, because its oscillator has content above 24 kHz. Not a fault of the filters.
- **Add Bass** ([m-1301](../measurements/README.md#m-1301)): the output is `var / 2` times the saturated input minus the low pass. The low pass gets that input folded back (`kBassFold`), and its damping grows four times as fast as in the other types.
- **German LP** ([m-1302](../measurements/README.md#m-1302)): the transistor ladder of Huovilainen, `y' = w (T tanh (in / T) - T tanh (y / T))` in each of four equal stages with the feedback inside the first `tanh`, `T^2 = 0.4` in units of the common cubic.
- **Exp MM, Exp BPF:** a linear trapezoidal state variable stage; the driven input is cut hard at one level ([m-1246](../measurements/README.md#m-1246)).
- **Phase 48 with a low and / or high pass:** the pass filters stand in front of the feedback loop, the loop itself is all pass stages and the clip only ([m-1306](../measurements/README.md#m-1306)). A quiet signal cannot tell this order from the filters behind the loop; a loud one can.
- **New Wsp:** the input is cut hard too, at a level that falls with the cutoff (`wspCut`), and both integrators read their input through a `tanh` ([m-1247](../measurements/README.md#m-1247)). A loud signal so pulls the resonance down and holds its peak. The gain `tanh (u) / u` is taken at the solution of the linear stage, then the delay-free loop is solved with it. The stages are not symmetric: small products of the high, band and low outputs on top of the three sums give the second harmonic ([m-1320](../measurements/README.md#m-1320)).

## Filters as an effect

- The effect runs at the rate of the host, without the delay of the doubled rate. The types sound as in a voice, with two exceptions (`SpaceFilter`, `effect_`):
- **Allpasses:** the low cut of each section lies at 77 Hz instead of 154 Hz ([m-1211](../measurements/README.md#m-1211)).
- **Ring Mod:** the carrier grows and turns only while the input or a unit behind it sounds, and 32 ms longer ([m-1212](../measurements/README.md#m-1212)). In a voice it starts with the note. x2 multiplies by a second carrier, 256 semitones wide on Var around the first, at half the level ([m-1227](../measurements/README.md#m-1227)).
- **The top of the cutoff** is the same 22.1 kHz as in a voice ([m-1322](../measurements/README.md#m-1322)). At the rate of the host some laws reach their end there:
  - State variable stages: the damping is held at `2 / g - g / 2`. The high pass output counts only the part of the damping that the signal adds on top of the held one.
  - Phase types: the all pass coefficient stops at `1 - pi / 2`; at -1 the chain would grow by itself and fall silent.
  - German LP: the step stops at 1. New Wsp: at 12.9 kHz, as in a voice.
- **Ladders with two steps** (MG, EMS, Acid): three taps give back what the trapezoidal stages lose at the top, the less the higher the cutoff (`kTaps`, `kTapsFall`).
- **Formant-I to III are linear** at every level; Drive is gain alone, `(1 + d)^4 + 0.0198` ([m-1297](../measurements/README.md#m-1297)).
- **Formant-III:** four band passes at measured frequencies of six vowels; Var moves all of them by one factor, 0.064 to 1 ([m-1226](../measurements/README.md#m-1226)).
- **SampHold:** a value every half period of the cutoff, in steps of `2^-(1.29 + 6.11 u + 15.3 u^2)`, `u` = 1 - resonance ([m-1228](../measurements/README.md#m-1228)).
- **Delays of the Combs, Reverb, Comb 2 and Dist.Comb** ([m-1325](../measurements/README.md#m-1325)): the period of the lowest cutoff or Var is cut to whole ticks. A line longer than 8192 ticks of 96 kHz, or 4096 in the effect, is that much shorter. The second delay of the Comb 2 is a tick longer than the period of Var.
- **Dist.Comb:** `q` is the delay of Var, `96000 / (8.1758 * 2^(128 Var / 12))` ticks rounded, plus one (at the rate of the host in the effect). `A = (q - k) / (1 - k q)`.
  - Type 1: `P = (A - k) / (1 - k q A)`, `k` = 0.99 resonance, gain `a = 1 + 4.8 drive^2` ([m-1224](../measurements/README.md#m-1224)).
  - Type 2: `P = A^2`, `k` = 1 - 0.99 resonance, `a = 4 + 12 drive^2`; its `q` has a 154 Hz high pass and a one pole low pass, `s += g (late - s)`, `g` = the note of the cutoff / 128: above one at the top of the knob, where it lifts the highs ([m-1225](../measurements/README.md#m-1225), [m-1321](../measurements/README.md#m-1321)).
  - The input of `P` is `a (x + a / 36 y)`, `y` = its output one tick before, behind a hard limit and a 4 Hz high pass. The output is a third of `y` through a Chamberlin filter of two steps per tick (input on a straight line, output averaged) with the damping `2 - 2 (0.148 r)^(1/4)`.
  - The low pass of type 2 has its high pass at 8.5 Hz, half open in the loop, and adds what lies below to the output, inverted and 3.7 times, past the output filter.
  - The all passes of type 2 grow by themselves above a loop gain of one, which the lift reaches below 13 % resonance: `g` is held just below that.
- **French LP** ([m-1229](../measurements/README.md#m-1229), [m-1230](../measurements/README.md#m-1230)): `y = LP (sat (G (G x / 4 + h L (sat (y late)))))`, `G = (1 + d)^4`, `h` = Var, at least 20 %.
  - `LP` is the common 12 dB low pass; `L` is two high passes at 154 Hz (77 Hz in the effect) and two one pole low passes with the step of `LP`; the delay is `2.06 + 0.723 rate / cutoff` ticks, rounded down.
  - It saturates 12 dB earlier than the other types: the knee is 0.8 instead of 0.2.
  - Its cutoff stops at 0.3014 of the rate (14.5 kHz in the effect at 48 kHz).
- **Scream** ([m-1231](../measurements/README.md#m-1231), [m-1232](../measurements/README.md#m-1232), [m-1233](../measurements/README.md#m-1233)): `y = g H (clip (A (m a (x + 0.603 a y late))))`, then a 12 dB low or band pass at half the resonance, `k = 2 - 2 (r / 2)^0.25`.
  - `a = 1 + 7/3 (1 - (1 - d)^3)`; `g` = 0.1945 (LP), 0.187 (BP); `H` is a 3.97 Hz high pass; "late" is one tick of 96 kHz.
  - `A` is two first order all passes at the note `128 Var - 31.8`; they stand in front of the hard limit (2.232).
  - From a loop gain of one on it oscillates by itself: 44 % Drive (LP), 47 % (BP).
  - `m = min (1, least + more |x|)`: a quiet input is 4.3 dB (LP) or 7.9 dB (BP) weaker.
  - Clean lifts the limit and the level that `m` sees by 24 dB. The dry part has no drive.
- **K35** ([m-1234](../measurements/README.md#m-1234), [m-1235](../measurements/README.md#m-1235), [m-1236](../measurements/README.md#m-1236), [m-1319](../measurements/README.md#m-1319)): a Sallen-Key filter, `y = D ((1 - Var) L L x + Var H x + K H L (1 + s / 192000) y)`, gain 0.632.
  - `L` and `H` are one pole low and high passes; the `H` of the input stands at 0.935 of the cutoff.
  - `D` is a pair of diodes across the output: `y + 2.19e-5 sinh (y / 0.0843) = v`, in units of 5.16; Clean raises the unit by 24 dB. `diodes ()` solves it together with the delay-free loop through the Wright omega function (`w + ln w = u`, a table on straight lines), without a `tanh` or an iteration.
  - The signal pulls the cutoff of both low passes down: the first by `0.149 output + 0.117 input`, the second by `0.157 output + 0.086 input`. This gives the even harmonics; there is no bias.
  - `K` rises from -0.67 over 1.26 (30 %) to 2 (80 % resonance): from there on it oscillates by itself, equally loud at every Var.
  - The way back is half a tick of 96 kHz early, as a time: at 48 kHz it is a quarter of a tick.
  - The cutoff stops at 8.9 kHz (8.45 kHz in the effect).
- **Band EQ 6** is the Band EQ 12 with the damping held at 1; the resonance does nothing.
- **Response curve of the Sample Hold types:** one impulse mostly falls between two holds, so `FilterResponse` draws the known response of the hold, a box as long as it (`holdResponse`).
- **A section that moves** (Diffusor, Formant, PZ SVF) gets its inverse from the g of the sample. A straight line between two inverses makes it no all pass.

## LFO jumps on the cutoff

A vertical step in the shape of an LFO reaches the cutoff at its own sample ([m-1195](../measurements/README.md#m-1195)). `Voice::traceLfoJump`
finds a period whose middle is not on the line between its ends and keeps the value at every sample; `runFilter` then gives the filter a cutoff per sample. It costs something only in such a period.
Not for a slot with rise or fall, nor for an LFO that is smoothed, fading in or has a stereo offset. `test: voice_lfo_jump_reaches_the_filter_cutoff_at_its_own_sample`.

With a cutoff per sample the models Analog .. Phaser keep MIX and CLEAN, and their resonance, drive and blend move in steps of 8 samples. `test: a_cutoff_per_sample_keeps_the_mix_and_the_clean_mode_of_the_core_models`.

## Savings

Each shared or vector path is tested against the plain per channel path of the same code, bit for bit or within a bound with its measurement row (`test: core/tests/test_filter_savings.cpp`).

- **Twin channels (bit identical).** The right channel of a filter with equal parameters adopts the memo the left one just computed (`CoreFilter::adoptMemo`, `processTwin`): Diode, Formant and the exact SVF / Ladder pieces compute their setup once per piece for both channels. See the Comb and Phaser memo below.
- **sameParams once (bit identical).** `FilterUnit::set` keeps the answers as booleans; the clean gain's `dbToGain` is remembered for its last argument (`GainMemo`), so it runs once per block, not per sample. `test: filter_unit_clean_keeps_the_small_signal_level_and_saturates_less` (CLEAN changes nothing but rounding in the linear region, leaves fewer harmonics on a loud input; MIX 0 is the dry input).
- **Integer compares (bit identical).** `flushDenormal`, the `fastmath::tanh` clamp and the `hardtanh` knee compare the magnitude bits. `test: filter_savings_integer_compares_*`: all 2^32 patterns (NaN payload included), plus the denormal range with flush-to-zero on.
- **Diode ramp, tier low (not bit identical).** The front high pass always runs, also at amount 0: it holds the input history a blend switch needs. Setup at both ends of the control period, interpolated per 8 sample piece. Bound against the generic piece loop: `m-140` for up to 4 semitones of cutoff per period (criterion 0.5 dB, half of the about 1 dB level change a listener notices). At 8 and 12 semitones per period single bins differ by up to 1 dB, the peak by up to 0.17 dB. `test: filter_savings_diode_ramp_*` (`SB_TEST_FULL=1` lists the larger steps).
- **SVF, Ladder, and Diode reciprocals, all tiers (not bit identical on `> low`).** `svfRun`, `svfPairLoopScalar`, `svfPairLoopDigitalNeon<true>`, `ladderRun`, `ladderPairLoop`, and `diodeRun` (`core/engine/voice/core_filters.h`) multiply by precomputed per-call setup reciprocals on all tiers, so the loops have no per-sample setup division. Measured tolerances against exact per-sample division: SVF `m-137` (`filter_savings_svf_reciprocal_stays_within_the_stated_bound`); Ladder `m-138` and Diode `m-139` (`filter_savings_ladder_and_diode_reciprocals_stay_within_bound`, plus bit-identical `ladderPairLoop`). The NEON Digital pair loop (`svfPairLoopDigitalNeon<true>`) multiplies by the same per-call scalar reciprocals as the scalar loops, so the NEON and scalar paths are bit equal. `test: svf_pair_loop_equals_the_single_channel_loop` (`core/tests/test_filter_savings.cpp`).
- **Steady stereo Phaser.** On NEON, `CoreFilter::processPairSteady` runs the two Phaser channels in separate lanes. Each keeps its own coefficients, feedback, all-pass stages and low-pass states. A single moving side, sample-wise external cutoff arrays and scalar-only processing use separate channel loops. See the [local sweep](../measurements/README.md#m-860) and [output comparison](../measurements/README.md#m-861).
- **Model-specific inputs.** [Filter metadata](../../core/filters-extra/src/filter_types.cpp) supplies the Drive and Var predicates for both voice and FX controls. The core Formant and Comb and the unity Digital shelf bypass Drive. The core models have no Var input. Extra styles without Var have a null Var label. Inactive inputs retain their stored values but have no native edit or Q-Link binding. Voice dials without a target read N/A and the FX panel omits unused inputs.
- **Comb storage.** Both direct preparation and background voice preparation allocate the ring through `DelayLine::storageSize`. The masked write index requires a power of two, including when a voice adopts a prepared buffer.
- **Comb and Phaser memo (bit identical).** The setups of the Comb (plain and the five styled forms: polar / atan2 / exp2 / `OnePole::coefficient`, the phase delay of the loop filter) and of the phaser (`tan`, two `exp`, tap weights) are `CombSetup` / `PhaserSetup`, made when `remember ()` sees new parameters (not per call) and copied by `adoptMemo ()` to the right channel, in the steady path and in every 8 sample piece of `processTwin`. `test: filter_savings_twin_channels_*` (models 6 and 7 included: the twin pass against two separate passes).
- **SpaceFilter (bit identical).** `SpaceFilter::set ()` returns at once when type and bit-identical parameters repeat after a settled block without per-sample cutoff (`reset ()`, `prepare ()`, active ramps, per-sample cutoff blocks and PZ SVF graph changes invalidate the cache). Delay-line filters hoist the `filled >= maxDelay` check outside the sample loop and read/write interleaved stereo pairs via `vld1_f32` / `vst1_f32` on NEON when stereo delay lengths match (`d[i][0] == d[i][1]`).

- **Block by block (bit identical).** `SpaceFilter::blockwise` makes the input and the coefficients of all ticks of a block first, then runs the delay lines or sections over them, then the way down (Diffusor, Reverb, Allpasses). Reverb runs its combs four side by side and then the four all passes, so no tick waits for the all pass chain of the tick before. Combs run two combs per register, and the delays of a moving cutoff are worked out four lines at a time ([m-1328](../measurements/README.md#m-1328)). The French LP stays in the loop tick by tick: block by block it took longer on the Key 61 ([m-1317](../measurements/README.md#m-1317)).
- **Diffusor chain (bit identical).** The sections run four at a time (`diffusorSections`): section j is one tick behind section j - 1, the signal between them stays in registers, and the four have no result of each other to wait for. A chain run tick by tick waits for the whole latency of one section after the other.
- **Diode pair (bit identical on AArch64).** At tier low `CoreFilter::diodePair` runs the two channels of the Diode in the two NEON lanes: settled parameters (equal or not) and the shared ramp. On 32 bit ARM its quotients are reciprocal estimates with two Newton steps, as in `WtOsc::div4`; against the scalar loop the difference is below -120 dB. Moving parameters that differ between the sides, and the tiers with `std::tanh`, use the scalar loop per channel.

## Reusing stereo filter work

A cutoff change preserves the drive gain when its input is unchanged. Phaser reuses frequency terms across weight changes at fixed cutoff and sample rate. Moving core ramps compute one per-period cutoff step ratio (`PieceRamp`) and multiply across the 8-sample pieces without a `std::pow` call per piece, keeping the exact endpoint at the final piece. Each Phaser all-pass stage uses the algebraically equivalent form `x' = k1 * x + k2 * ap`, `ap' = a2 * x + k1 * ap` (`k1 = 1 - 2a`, `k2 = -2(1 - a)`, `a2 = 2a`) in both NEON and scalar loops so the state update leaves the serial `x` dependency chain. The full stereo NEON path combines the runaway check and clamp while preserving the original reset and whole-period silence on invalid output. Partial periods retain their separate path.

Each lane computes its own moving EMS pole. The isolated [Key](../measurements/README.md#m-1119) and [XL](../measurements/README.md#m-1120) tests cover transitions and scalar agreement.

## Delay of the voice filters

The voice filters of the reference add no delay. Ours that run at the double rate add the 2.46 samples of the half-band pair, so every path that is summed with a filtered one goes through the same round trip (`FilterUnit::matchLatency`): the other filter in parallel, a source that enters the second filter directly in series, and what goes past the filters: Main, Direct and the sends of the sources, in series through the round trips of both filters ([m-1290](../measurements/README.md#m-1290)).

## Acid ladder

Four trapezoidal one poles at 0.1091, 0.8630, 2.0829 and 2.6472 times the tangent of the cutoff step, with a delay-free feedback of 16.895 at full resonance. A tanh bounds the output in front of the drive; behind the drive the output is cut hard at 3.31 ([m-1291](../measurements/README.md#m-1291)).

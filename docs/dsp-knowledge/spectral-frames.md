# Spectral oscillator

Code: [spectral.cpp](../../core/spectral/src/spectral.cpp), [spectral.h](../../core/spectral/include/synthyboy/spectral/spectral.h), [kernels.cpp](../../core/spectral/src/kernels.cpp); played by [lib_osc.cpp](../../core/engine/osc/lib_osc.cpp).

## Frames

- Every frame is cut from the sample at the exact place of the play head (`Analysis::read`), at the rate of the file, and analysed when it is needed. Frames are 4096 samples with a hop of 1024 output samples, with the window 0.5 (1 - 1.4387 cos + 0.508 cos 2 - 0.0677 cos 3) in the analysis and a Hann window in the output, evened out so that the product of the two sums up to a constant (`kernels::analysisWindow`, `outputWindow`). The product was read from frames of the reference; the split between the two from how neighbouring partials act on each other. A file of another rate than the host is therefore shifted (by file rate / host rate) even at its own key, and beats like any other shifted sound.
- **The bins lie at k + 1/2** ([m-1333](../measurements/README.md#m-1333)): the transform is the one of a frame turned by half a bin, so the lowest bin stands at half a bin (5.9 Hz at 48 kHz) and no bin at 0 Hz or at half the rate. Every rule below that names the place of a bin counts from there: partials, frequency shift, warps, band, drawn filter, display. It costs one complex transform of 2048 (`RealIfft`, `analyse`).
- Low and High at the end of their range (20 Hz, 20 kHz) cut nothing: the two lowest bins play. A cut at 20 Hz took up to 2.6 dB from or gave it to low notes.
- The frequency of a bin comes from its phases now and 1024 file samples before, whatever the speed of the scan. When the head moves by exactly that much (100 %, the rate of the host), the phases of the last frame are reused.
- **Direction and loop** ([m-1238](../measurements/README.md#m-1238)): a negative scan starts at End and is the reversed sample: the window lies behind the head, its samples are read last to first, and the 1024 samples "before" are later in the file. The same holds while a loop runs back.
  - The loop takes the head at the end it moves towards. Reverse turns there once and runs back from then on; Ping-pong turns at both ends.
  - Start and End do not limit a loop that is reached. A head that starts past the loop, or whose region ends in front of it, plays to the end of the region and stops.
- A frame begins at the play head. `kPreFrames` = 3 more frames lie before the first one; only Transients reads them.
- **Pitch without Phase Lock** (`kernels::partials`, `readBack`): every output bin k reads the spectrum back at `x = k - S(k)`, read from steady tones and single frames of the reference.
  - Partials: runs of bins whose power is above the mean of the powers around them (weights 0.75^distance to both sides). The place is the centre of the powers of the run, no phase is needed.
  - `S` is place (r - 1) plus the frequency shift at the output place of each partial, and eases from one partial to the next (3u^2 - 2u^3).
  - Magnitude: the two bins around x share in power by their distance, times the slope of x. The slope keeps the power where the partials move together or apart; without it noise is 6 dB too quiet two octaves down.
  - Phase: a bin advances by the angle of the sum of the two bins, each turned by its own advance over the hop and by a quarter turn per bin of displacement. Shifted partials beat slowly because of this sum, no further rule is needed. The first frame takes the angle of the sum itself, about the middle of the frame.
  - Without a shift every bin plays as it is.
- Pitch with Phase Lock: a peak region moves by the rounded displacement of its measured partial, and the phase advances by the scaled instantaneous frequency.
- A region moved by an odd number of bins takes half a turn more than its analysis phase (`kernels::regionTurn`): the window is centred in the frame, so a partial keeps its phase at the middle of the frame at every move. An octave down, single voices then correlate with the reference at the note start at every detune; without it the sign flips with the parity of the move, and unison voices cancel.
- At ratio 1 (key and rate of the file) a moving head plays steady partials without any beating, at every speed.
- Known difference: a sweep of 2000 Hz per second is 3.4 dB louder than the reference at exactly 50 % scan speed. At 49, 50.5, 60, 75 and 100 % the difference is 0.8 dB at most.
- A frozen frame at the pitch of the sample drifts slower: every bin is pulled by 0.0225 of its distance towards its own centre (`kFrozenPull`; 3.3 s from peak to peak).
- Phase Lock keeps a region together: one steady line per partial. Ours stands at the scaled frequency; the reference lies up to 2 Hz beside it on a shifted tone ([m-1248](../measurements/README.md#m-1248), steady tones [m-1250](../measurements/README.md#m-1250)). The published peak shift ([sources](sources.md#phase-vocoder-pitch-shift)) turns a region by the frequency shift times the hop and has no such error; what the reference adds depends on the fraction of the displacement, on the ratio and on the place in the file together, and is not known as a formula.
- Level: with Phase Lock a steady partial is 12.4 dB above the Sample type (`kSpectralGain`).
- The drawn filter is a gain of (2y)^3 with y from 0 at the bottom to 1 at the top: the middle line is 0 dB.

## Note start

- The first frame begins with the note, so without Transients the sound fades in with the window: about -75 dB after 7 ms, -34 dB after 17 ms, -12 dB after 27 ms, full level after 40 ms.
- Transients: at the note start the three frames before the first one are made too, from the sample before the play head. They lie at the speed of the sample, not of the scan, so the attack is the one of the sample.

## Transients inside the sound

- A loud new sound is not smeared over the frames that already see it at the end of their window. It waits, then enters with one frame.
- What decides is the centre of the energy of the windowed frame, in samples behind the middle of the window (`Analysis::energyCentre`, both channels together), against the way the head moves in a hop (`step`). Above 0.63 `step` the sound waits; below `step` (256 at most) it enters. After an entry the centre must fall below 0.3 `step` before another sound can wait.
- While it waits, no output bin is louder than before the new sound. The rest of the sound plays on.
- At the entry the phases restart from the analysis, and the bins that grew by more than a factor of 1.2 are 1.6 times as loud for that frame (`kEntryGain`): the frames before it are missing in the overlap.
- The rule and its numbers are fitted to measured tones, level steps and decays at 10, 25 and 50 % scan speed. At 10 and 25 % the entry is the frame of the reference or lies up to three frames beside it, and its peak is within 0.8 dB. Known difference: at 50 % a level step or a second tone enters a frame early or late, with up to 3 dB less.
- Two tones or a weaker new tone make no entry.

## Note end

- Without a loop the voice stops where the play head reaches the end of the sample (length / speed, measured at 100, 44 and 20 %), with 1 ms of fade (`kEndFade`); the overlap buffer does not ring out.

## Cost

- One frame per hop and channel; four at a note start with Transients. A frame is two forward transforms (one when the last phases are reused) and one inverse. Transients adds one pass over the window per hop.
- The analysis takes no memory of its own: it reads the decoded sample.
- The voices of a chord and of the unison make their frames up to 7 blocks of 128 samples early, each at its own point of the hop, so that the work spreads over the blocks. This does not change the sound of steady settings.
- At tier low the first frame may be made up to 3 blocks late (`Quality::spectralStart`): the samples left out lie where the window is below 1 %, and with Transients the voice starts up to 9 ms (at 44.1 kHz) later instead.
- Cost of a frame on a Mac: [m-1334](../measurements/README.md#m-1334). The device cost of the 4096 frame has not been measured yet.
- **Prefetch:** the voice uses demand loads. An explicit next-frame prefetch did not help [on the devices](../measurements/README.md#m-147) or [on Mac](../measurements/README.md#m-115).

## External spectra of the Mask / Vocode warps

- **Law** ([m-1193](../measurements/README.md#m-1193)): both work on the played bins, after the pitch placement and before the band (`applyExternalWarp`). `E` = the source's magnitude spectrum, before its volume and pan.
  - Mask: `m = max (0, m - c a^2 E)`, `a` = the amount; `kMaskDepth` for an oscillator, `kNoiseMaskDepth` for Noise, whose amount arrives squared.
  - Vocode: `m E / max (E)` times `kVocodeGain`, the same at every amount. A silent source gives silence.
  - `test: spectral_mask_and_vocode_follow_the_played_spectrum`.
- **Who reads them:** the Mask and Vocode warps (`spectral::isExternalWarp`) shape a frame by the magnitude spectrum of another oscillator or of the noise (`SpectralParams::external`, read in `applyExternalWarp` when a frame is shaped). A voice makes a frame once per hop (`kHop` = 1024 samples) in `SpectralVoice::process`, and the frames of a note start in `noteOn` and at multiples of `kStartStep` in its first hop. The unison voices of an oscillator sit at consecutive eighths of the hop (`kStartSteps`, the `step` of `noteOn`), so with U unison voices at most min (U, 8) of the eight places in a hop have a frame.
- A spectrum is computed when a frame is about to read it (`LibOsc::ensureExternalSpectra` before a `process` call for which `SpectralVoice::frameDueWithin` says a frame is due). It is the spectrum of the ring as it was at the refresh point: the samples the ring loses after that point are kept behind it (`kExtKeep` = 160 per source; without room, which needs renders without `update` in between, the transform runs before the write). Each frame reads the input at its refresh point.
- **Device cost** ([m-154](../measurements/README.md#m-154)): the timed load uses a Mask warp with four unison voices. The path that computes before a write for lack of room is not reached by the engine (it calls `update` before every render of at most 32 samples) and has no test of its own.

## Unison

A Spectral oscillator plays at most seven unison voices ([m-1283](../measurements/README.md#m-1283)).

Against the reference (seven samples, keys 41 to 72, one, three and seven voices, Mac): level within 0.35 dB and ratio within 0.45 dB for brass, synths, pluck and bow ([m-1333](../measurements/README.md#m-1333)); noise [m-1330](../measurements/README.md#m-1330).

Open: the phases of a voice with vibrato run away from those of the reference within a few frames when it is shifted by more than a few semitones, so its beats fall at other moments: up to 1.0 dB in the level of a note of 2 s. A kick 19 semitones down is 0.6 dB too loud.

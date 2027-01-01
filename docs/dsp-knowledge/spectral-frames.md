# Spectral oscillator

Code: [spectral.cpp](../../core/spectral/src/spectral.cpp), [spectral.h](../../core/spectral/include/synthyboy/spectral/spectral.h), [kernels.cpp](../../core/spectral/src/kernels.cpp); played by [lib_osc.cpp](../../core/engine/osc/lib_osc.cpp).

## Frames

- Every frame is cut from the sample at the exact place of the play head (`Analysis::read`), at the rate of the file, and analysed when it is needed. Frames are 4096 samples with a hop of 1024 output samples, a Hann window in the analysis and the square of it in the output. A file of another rate than the host is therefore shifted (by file rate / host rate) even at its own key, and beats like any other shifted sound.
- The frequency of a bin comes from its phases now and 1024 file samples before, whatever the speed of the scan. When the head moves by exactly that much (100 %, the rate of the host), the phases of the last frame are reused.
- **Direction and loop** ([m-1238](../measurements/README.md#m-1238)): a negative scan starts at End and is the reversed sample: the window lies behind the head, its samples are read last to first, and the 1024 samples "before" are later in the file. The same holds while a loop runs back.
  - The loop takes the head at the end it moves towards. Reverse turns there once and runs back from then on; Ping-pong turns at both ends.
  - Start and End do not limit a loop that is reached. A head that starts past the loop, or whose region ends in front of it, plays to the end of the region and stops.
- A frame begins at the play head. `kPreFrames` = 3 more frames lie before the first one; only Transients reads them.
- Pitch: a peak region moves by the rounded displacement of its measured partial, and the phase advances by the scaled instantaneous frequency.
- A region moved by an odd number of bins takes half a turn more than its analysis phase (`kernels::regionTurn`): the window is centred in the frame, so a partial keeps its phase at the middle of the frame at every move. An octave down, single voices then correlate with the reference at the note start at every detune; without it the sign flips with the parity of the move, and unison voices cancel.
- At ratio 1 (key and rate of the file) a moving head plays steady partials without any beating, at every speed.
- Shifted partials beat slowly without Phase Lock (`SpreadTable`). Read from the lines of 80 steady tones (12 s, keys 55 and 64, all places of the partial between two bins): what counts is the part q of the displacement over a whole number of bins (-0.5 .. 0.5). At q = 0 the partial stands still, at 0.5 every bin runs 0.21 bins off per bin of distance from the partial, in between the errors are uneven (the table). Below ratio 1 they shrink with the ratio. The strengths of the bins always add up to the level of the still partial, so a note starts at full level and beats afterwards.
- `kMaxGain` = 1.7 limits how far a bin beside the partial is raised to reach its measured strength. Without a limit noise gets 4 to 18 dB too loud; 1.7 has the smallest level and band errors over 32 factory samples (mean -0.3 dB, bands 1.4 dB).
- Known difference: a sweep of 2000 Hz per second is 3.4 dB louder than the reference at exactly 50 % scan speed. At 49, 50.5, 60, 75 and 100 % the difference is 0.8 dB at most.
- A frozen frame at the pitch of the sample drifts slower: every bin is pulled by 0.0225 of its distance towards its own centre (`kFrozenPull`; 3.3 s from peak to peak).
- Phase Lock keeps a region together: one steady line per partial. Ours stands at the scaled frequency; the reference lies up to 2 Hz beside it on a shifted tone ([m-1248](../measurements/README.md#m-1248), steady tones [m-1250](../measurements/README.md#m-1250)). The published peak shift ([sources](sources.md#phase-vocoder-pitch-shift)) turns a region by the frequency shift times the hop and has no such error; what the reference adds depends on the fraction of the displacement, on the ratio and on the place in the file together, and is not known as a formula.
- Level: with Phase Lock a steady partial is 12.4 dB above the Sample type (`kSpectralGain`).
- The drawn filter is a gain of (2y)^3 with y from 0 at the bottom to 1 at the top: the middle line is 0 dB.

## Note start

- The first frame begins with the note, so without Transients the sound fades in with the window: about -70 dB after 7 ms, -30 dB after 17 ms, -12 dB after 27 ms, full level after 40 ms (the shape that shows the square of the Hann window in the output).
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
- The device cost of the 4096 frame has not been measured yet.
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

Level and side / mid ratio, ours against the reference (Detune 25 %, keys 48, 55, 60 and 67, stereo or mono file, Mac):

| Sample | 3 voices | 7 voices |
| --- | --- | --- |
| Short kick | level -0.4 to -1.3 dB, ratio within 1.2 dB | level -0.2 to -1.4 dB, ratio within 2.2 dB |
| Voice | level within 0.6 dB, ratio within 0.5 dB | level within 0.7 dB, ratio within 0.9 dB |
| Bowed, sustained | level within 0.9 dB, ratio within 0.3 dB | level within 0.8 dB, ratio within 0.8 dB |

Open: one single shifted voice already differs from the reference by up to 1.5 dB in a note (the kick an octave down drifts against the reference by about 1 Hz after the start), so the differences left are in the pitch shift of a voice, not in the unison levels. Tried and worse or no better over eight samples and seven keys: phases accumulated per analysis bin, the parity term outside the accumulated phase, and a region shifted by one frequency difference (Laroche / Dolson).

# Wavetable pack: quality report

Hand-maintained (numbers measured on the rendered files). Status: **measured, NOT HEARD** (the author cannot hear): the numbers say the tables are clean and even, not that they are beautiful. The owner's ears decide.

## Format

16 bit mono lossless FLAC (`fLaC`, RFC 9639, block size 2048 = one frame, 44.1 kHz STREAMINFO, 2048 samples per frame), 64 frames unless the table is by nature shorter (the first 16 tables keep their 31, 32 and 48 frame lengths). `core/engine-own/osc/content_set.cpp` reads it via `parseWavetableWav` (which accepts both `"fLaC"` and RIFF/WAVE), then `frames = samples / 2048` (at most 257), `makeWavetableFromSamples` (per frame: the mean is removed and kept as DC, FFT, the engine builds its own mip levels). Existing presets that reference `<Category>/<slug>.wav` with the WAV SHA-256 keep working unchanged: `IContentStore` (`DirectoryContentStore` / `MemoryContentStore`) reconstructs the canonical 44-byte PCM WAV bytes from `<Category>/<slug>.flac` and verifies the SHA-256 against those bytes. User `.wav` files continue to work directly (their reader walks RIFF chunks and skips unknown ones such as `clm `).

## What is measured

- **Peak**: largest absolute sample of the table (full scale 1.0). The new tables are levelled to an RMS of 0.35 per frame with a peak limit of 0.9, so every table has headroom; the first 16 are peak-normalised per frame to 0.9 (their original convention).
- **Level spread**: highest minus lowest per-frame RMS in dB: how much the level jumps while scanning (0 = even).
- **Highest harmonic**: the highest harmonic whose amplitude is within 60 dB of the table's strongest harmonic, over all frames (the band limit that matters; the writer cuts every frame at its `limit`, 250 to 700).
- **DC**: largest absolute mean of a frame (written frames have no DC; values around 1e-17 are rounding).

## Size

Wavetables (`content/factory-wavetables/`): **4,484,498 bytes (4.48 MB)** FLAC audio (**4,501,407 bytes** with `contentpack.json`, 24.27 % of the previous 18,480,224 bytes WAV / 18,497,119 bytes with manifest), vs 3,800,674 bytes (3.8 MB) for the earlier 16-table WAV pack. With `factory-samples` (7.69 MB) and `presets` (9.37 MB), those three content folders total **21,561,788 bytes (21.56 MB, 20.56 MiB)** instead of 34.3 MB (32.7 MiB). On the 56-table 256-frame candidate set, FLAC compresses 58,722,720 bytes WAV to **13,887,021 bytes (13.89 MB, 23.65 %)**.

## The tables

| Category | Title | Frames | What the scan does | Peak | Level spread dB | Highest harmonic | DC |
|---|---|---|---|---|---|---|---|
| Analog | Octave Saw Stack | 64 | A saw to which a saw an octave up and one two octaves up are added (the 2x weight 0 to 1, the 4x weight 0 to 0.8): the layered octaves of an organ-like analog stack; transpose down for a sub-octave blend. | 0.77 | 0.0 | 332 | 3e-17 |
| Analog | Pulse Width Sweep | 64 | A plain pulse whose width narrows from 50 % (square) to 5 % (thin reedy pulse). | 0.90 | 4.8 | 323 | 6e-17 |
| Analog | PWM Dual Phase | 64 | Two opposite saws, the second a variable distance behind: the distance breathes 8 % to 50 % to 8 %, pulse to thin comb. | 0.90 | 9.5 | 600 | 6e-17 |
| Analog | PWM Saw Blend | 64 | A pulse whose width sweeps 50 % to 4 % while a saw fades in under it: the width modulated saw of string machines. | 0.90 | 6.4 | 600 | 6e-17 |
| Analog | PWM Triple Stack | 64 | Three pulse waves stacked, their widths walking apart from 50 % towards 6 % and 94 %: a PWM unison in one table. | 0.90 | 6.9 | 600 | 6e-17 |
| Analog | Saw Filter Sweep | 64 | A saw through a resonant 4 pole low pass: the cutoff opens from the 2nd to the 150th harmonic (slow start, fast end), resonance peak riding on it. | 0.90 | 0.3 | 197 | 6e-17 |
| Analog | Saw Soft Clip | 64 | A saw driven into a tanh soft clipper, the drive rising 0.5 to 14: saw to a rounded square-like overdrive. | 0.59 | 0.0 | 244 | 6e-17 |
| Analog | Saw Stack Spread | 64 | Seven saws whose phases fan out from together to +-0.45 cycle: a single saw thins into a staircase and a comb, the supersaw look frozen in one cycle. | 0.80 | 0.0 | 268 | 3e-17 |
| Analog | Sync Saw Sweep | 64 | Hard sync with a saw slave, ratio 1 to 7: a rougher, brighter sweep than the sine slave. | 0.76 | 0.0 | 287 | 2e-17 |
| Analog | Sync Sine Sweep | 64 | Hard sync: a sine slave resets every cycle and its ratio rises 1 to 9; the classic searing formant sweep. | 0.63 | 0.0 | 173 | 3e-17 |
| Analog | Triangle Fold | 64 | A triangle through a folder, the gain 1 to 7.5: triangle, then folded humps appear (the west coast fold on a smooth source). | 0.65 | 0.0 | 185 | 0e+00 |
| Analog | Triangle To Saw | 64 | A cross fade, level matched, from a pure triangle (frame 0) to a saw (frame 63): the odd-only soft tone grows the even partials. | 0.61 | 0.0 | 202 | 3e-17 |
| Digital | Bit Reduced Sine | 64 | A sine with a little saw, quantised to fewer and fewer bits (about 10 down to 1.8): smooth tone to a stepped, gritty one. | 0.58 | 0.0 | 239 | 3e-17 |
| Digital | FM Chain 1-2-3 | 64 | A three operator chain: carrier 1, modulator 2 (index 0 to 3) itself modulated by an operator at 3 (index 0 to 2.5): the sweep passes through brass-like and bell-like colours. | 0.54 | 0.0 | 64 | 3e-17 |
| Digital | FM Feedback Saw | 64 | One operator with feedback 0 to 1.9: sine, saw, noisy saw. | 0.90 | 3.3 | 592 | 1e-16 |
| Digital | FM Index Sweep | 64 | 2:1 FM, the index rising 0 to 9: sine, brass, metal. | 0.90 | 3.8 | 29 | 1e-16 |
| Digital | FM Ratio Ladder | 64 | Modulator ratios 1 to 8, eight frames each, the index rising 1 to 5 inside each step: the character jumps at every step and sweeps inside it. | 0.90 | 4.9 | 81 | 6e-17 |
| Digital | FM 3 To 1 Index | 64 | FM with the modulator at 3 times the carrier, the index rising 0 to 8 (slow start): sine, hollow odd-ish tone, bright glassy FM. | 0.50 | 0.0 | 43 | 3e-17 |
| Digital | Gauss Formant Sweep | 64 | A gaussian windowed cosine burst once per cycle (a digital formant), its centre frequency swept 1.5 to 26 harmonics: a hard, nasal, vowel-less formant sweep. | 0.90 | 0.9 | 30 | 2e-17 |
| Digital | Phase Distortion Knee | 64 | A cosine whose phase has a knee moved from the middle (0.5) to 0.04 of the cycle: sine to a pulse-like pinched wave. | 0.50 | 0.0 | 42 | 3e-17 |
| Digital | Phase Distortion Resonance | 64 | A sine with a falling window whose frequency is swept 1 to 16 cycles per period: the resonant filter sweep of phase distortion synthesis. | 0.84 | 0.0 | 89 | 3e-17 |
| Digital | Sine Fold Sweep | 64 | A sine through a wave folder, the gain 0.4 to 14: sine, triangle, dense folded metal. | 0.90 | 3.0 | 21 | 6e-17 |
| Digital | Sine To Square Shaper | 64 | A sine pushed through a power-law shaper, the exponent falling 1.0 to 0.06: sine, rounded square, hard square. | 0.49 | 0.0 | 217 | 0e+00 |
| Digital | Step Sequence Morph | 64 | Eight levels per cycle read like a step sequencer pattern that morphs through five random patterns (slewed corners): wave sequencing staircases. | 0.79 | 0.0 | 23 | 4e-17 |
| Metallic | Bell Pitch Walk | 64 | A church-bell family of twelve partials (hum 0.5, prime, tierce 1.18, quint 1.5, nominal 2 ...) whose prime walks from the 2nd to the 12th harmonic: the bell grows from a dull clang to a bright shimmer. | 0.90 | 0.9 | 99 | 3e-17 |
| Metallic | Bowl Beating Pairs | 64 | Singing bowl modes (1, 2.7, 5.2, 8.4 ...) each split into a close pair whose spacing opens from 0 to 1.4 harmonics: the slow beating of a rubbed bowl becomes a wide chorus. | 0.90 | 1.8 | 52 | 1e-17 |
| Metallic | Cymbal Cloud | 64 | Thirty-six partials scattered between the 6th and the 160th harmonic (seeded), each wobbling by up to 6 harmonics once over the scan: a shimmering, never repeating metal cloud. | 0.90 | 4.8 | 125 | 7e-18 |
| Metallic | Drum Membrane Modes | 64 | The modes of an ideal circular membrane (1, 1.59, 2.14, 2.30, 2.65 ...) with the fundamental walking from harmonic 2 to 10: a tom to a metallic tambourine-like drum. | 0.90 | 2.2 | 42 | 1e-17 |
| Metallic | Free Bar Modes | 64 | The modes of a free bar (1, 2.756, 5.404, 8.933, 13.34, 18.64 ...) with the fundamental walking from harmonic 1 to 6: vibraphone and marimba bar colours from soft to bright. | 0.90 | 1.8 | 193 | 2e-17 |
| Metallic | Gong Modes Swell | 64 | The thirteen modes of the factory gong sample around the 3rd harmonic; the upper modes swell from 45 % to full weight (bright^n): the bloom of a struck gong. | 0.90 | 0.5 | 36 | 2e-17 |
| Metallic | Metal Comb Sweep | 64 | A comb sweeps through a saw's spectrum (spacing 3 to 16 harmonics): ringing metal. | 0.90 | 3.8 | 399 | 3e-17 |
| Metallic | Random Metal Morph | 64 | Six seeded random sets of 14 inharmonic partials (5th to 150th harmonic) cross faded one into the next: an anvil, a pipe, a can, each blending into the following. | 0.90 | 2.4 | 148 | 8e-18 |
| Metallic | Resonant Comb Metal | 64 | A falling saw spectrum through a resonant (feedback) comb, delay 0.03 to 0.4 of the cycle, feedback 0.9, phases scattered: sharp ringing peaks that drift like a flanged cymbal. | 0.90 | 3.5 | 297 | 3e-17 |
| Metallic | Ring Mod Glide | 64 | A sine with its octave, ring modulated by a sine whose ratio glides continuously from 1 to 9.5: the sum and difference lines slide through the spectrum (non-integer ratios give inharmonic clang). | 0.86 | 0.0 | 12 | 3e-17 |
| Metallic | Ring Mod Ladder | 64 | Ring modulation of two sines at the integer ratios 2 to 17, four frames each, the depth rising inside a step. | 0.90 | 2.9 | 18 | 3e-17 |
| Metallic | Ring Mod Saw Glide | 64 | A 24 harmonic saw ring modulated by a sine gliding 0.5 to 12.5 harmonics (with a quarter of the dry saw kept): dense, inharmonic metal that resolves at the integer ratios. | 0.90 | 2.5 | 37 | 3e-17 |
| Noise | Breath Air Bumps | 64 | Noise through two broad resonances (like the chiff and tube of a flute): the lower rises from the 18th to the 60th harmonic, the upper from the 70th to the 190th. | 0.90 | 1.6 | 300 | 2e-18 |
| Noise | Colour Tilt Sweep | 64 | One frozen noise spectrum whose tilt moves from -1 (blue, hissy) through white and pink to 2.2 (brown, rumbling): the colour of noise as a scan. | 0.90 | 4.1 | 300 | 3e-17 |
| Noise | Crackle Pulses | 64 | Three clicks per cycle growing to 64 clicks (seeded positions, signs and a short decay tail): a few ticks become a crackling, then a dense rattle. (frames hold 3 to 64 clicks: the level evens out only as far as the peak limit allows) | 0.90 | 3.3 | 316 | 3e-18 |
| Noise | Frozen Noise Variations | 64 | Four different frozen noises (seeds 11 to 14) cross faded one into the next: the texture changes character while the colour stays the same. | 0.90 | 2.6 | 300 | 3e-17 |
| Noise | Noise Band Sweep | 64 | Frozen white noise with one narrow band (a quarter octave) lifted 30 dB, its centre rising from the 3rd to the 300th harmonic: whistling wind sweeping up. | 0.90 | 3.6 | 300 | 1e-17 |
| Noise | Noise Burst Widening | 64 | A gaussian burst of noise once per cycle that widens from 6 % to the whole cycle: a click, a puff, a steady noise (the scan is the duty cycle of a noise gate). (a narrow burst has a high crest factor: the peak limit stops the level evening) | 0.90 | 4.6 | 319 | 7e-18 |
| Noise | Noise Notch Sweep | 64 | Frozen noise (slightly dark) with a deep notch (34 dB) sweeping from the 4th to the 250th harmonic: the phaser-on-noise sound. | 0.90 | 2.5 | 300 | 1e-17 |
| Noise | Noise To Saw | 64 | A level matched cross fade from frozen noise to a 200 harmonic saw: noise that gathers into a buzzing tone. | 0.90 | 2.6 | 300 | 3e-17 |
| Noise | Noise To Sine | 64 | A level matched cross fade from frozen noise to a pure sine: a breath that condenses into a tone. | 0.90 | 3.6 | 300 | 3e-17 |
| Noise | Pink Lowpass Sweep | 64 | Frozen pink noise through a resonant 4 pole low pass whose cutoff falls from the 300th to the 2nd harmonic (quickly at first): a filter closing on noise. | 0.73 | 0.0 | 290 | 2e-17 |
| Noise | Rumble To Hiss | 64 | A cross fade, level matched, from low rumble (noise below the 14th harmonic) to bright hiss (noise above the 120th): the energy moves from the bottom to the top. | 0.90 | 2.8 | 300 | 1e-17 |
| Noise | Sparse Spectrum Fill | 64 | A noise spectrum with only 2 % of the harmonics present, filling to 100 %: a few ringing lines, a crackling comb, then full noise. | 0.90 | 2.2 | 300 | 1e-17 |
| Spectral | Bell Strike | 64 | Additive bell partials (a hum, a prime, a tierce, a nominal cluster) whose high members fade as the frames go on. | 0.90 | 0.4 | 24 | 6e-17 |
| Spectral | Glass Harmonica | 48 | A sparse set of partials (1 3 5 7 ...) that opens one by one and closes again. | 0.90 | 5.0 | 21 | 3e-17 |
| Spectral | Bore Odd To Even | 64 | A cross fade from odd harmonics only (a cylindrical reed) to the full series (a conical bore), level matched: clarinet colour to saxophone colour. | 0.70 | 0.0 | 40 | 3e-17 |
| Spectral | Comb Spectrum Slide | 64 | A comb of period 6 harmonics, depth 90 %, slides across the spectrum of a gently falling series by one full period: the notches walk through the partials. | 0.90 | 2.9 | 200 | 3e-17 |
| Spectral | Dispersion Sweep | 64 | A flat 1/n spectrum whose partial phases rotate with n squared: the magnitudes never change, the waveform sweeps from a saw through chirps to noise-like ripples (a phase-only scan). | 0.90 | 1.4 | 80 | 3e-17 |
| Spectral | Even Harmonic Ladder | 64 | The fundamental plus even harmonics only (octave, 4th, 6th ...) up to the 60th: a sine grows an octave-stacked, reedy tone. | 0.58 | 0.0 | 60 | 3e-17 |
| Spectral | Harmonic Band Sweep | 64 | A 1/n series with one band of harmonics lifted 24 dB, its centre rising from the 1.5th to the 120th partial (accelerating): a swept bandpass written into the cycle. | 0.90 | 6.3 | 247 | 3e-17 |
| Spectral | Harmonic Sieve | 32 | A saw with only every n-th harmonic kept, n = 1 to 16, two frames each: octaves, fifths, ghost chords. | 0.90 | 2.0 | 299 | 3e-17 |
| Spectral | Odd Harmonic Ladder | 64 | Odd harmonics (1/n) are added one after the other, 1 up to the 60th: a pure sine grows into a hollow square-like tone. | 0.49 | 0.0 | 59 | 0e+00 |
| Spectral | Organ Drawbars | 31 | Sixteen drawbar registrations of a tonewheel organ with an interpolated frame between each (31 frames); the cycle is the 16 foot fundamental: transpose +12. | 0.90 | 6.1 | 16 | 3e-17 |
| Spectral | Prime Harmonics | 64 | Only prime-numbered harmonics (2 3 5 7 11 ...) plus the fundamental, more of them as the frames go on: an irregular, bell-ish spectrum that is still a pitch. | 0.64 | 0.0 | 113 | 3e-17 |
| Spectral | Spectral Tilt Sweep | 64 | The harmonic roll-off steepens from 0.3 (buzzy) to 2.6 (almost a sine): the brightness control as a table. | 0.90 | 3.9 | 200 | 6e-17 |
| Vocal | Breathy To Pressed | 64 | One vowel (ah, men, 150 Hz) with the voice source changing: steep tilt, boosted fundamental and noise (breathy) to a flat tilt (pressed, shouted). | 0.90 | 0.0 | 45 | 4e-17 |
| Vocal | Choir Blend | 64 | Men, women and children sing the vowel sequence ah, aw, oo, eh, ee, ah together (scattered phases, level matched mix) at 175 Hz. | 0.88 | 0.0 | 45 | 3e-17 |
| Vocal | Choir Singers Shift | 48 | The vowels A, O, U through a male, a female and a child's vocal tract and back: a choir whose singers change (48 frames). | 0.90 | 3.6 | 55 | 3e-17 |
| Vocal | Diphthong Series | 64 | Eight diphthongs of eight frames each (ah-ih, ah-oo, aw-ih, eh-ih, ee-oo, oo-ah, ae-aw, eh-ah), each gliding from its first to its second vowel; a stepped table, the jump between diphthongs is intended. | 0.88 | 0.0 | 53 | 3e-17 |
| Vocal | Vowel Sweep AEIOU | 64 | The vowels A E I O U in turn through the formants of a voice at 220 Hz (best range A2 to A4). | 0.90 | 3.4 | 40 | 6e-17 |
| Vocal | Overtone Duet | 64 | Two narrow resonances over the same drone cross in opposite directions: one climbs from the 4th to the 20th partial while the other falls from the 20th to the 4th. | 0.68 | 0.0 | 162 | 3e-17 |
| Vocal | Overtone Throat Sweep | 64 | A narrow resonance walks up the harmonic series from the 4th to the 20th partial and back over a fixed drone. | 0.90 | 0.5 | 185 | 3e-17 |
| Vocal | Tract Length Sweep | 64 | The vowel ah with all formants scaled 0.6 to 1.7: a giant to a chipmunk (the vocal tract length), pitch fixed at 150 Hz. | 0.90 | 0.4 | 63 | 6e-17 |
| Vocal | Vowel Cycle Children | 64 | The vowel triangle walked in eight steps (ee, ih, eh, ae, ah, aw, uh-oo, oo) with the average formants of children (Peterson and Barney 1952), voice at 262 Hz; best range about an octave around that pitch. | 0.84 | 0.0 | 40 | 3e-17 |
| Vocal | Vowel Cycle Men | 64 | The vowel triangle walked in eight steps (ee, ih, eh, ae, ah, aw, uh-oo, oo) with the average formants of men (Peterson and Barney 1952), voice at 130 Hz; best range about an octave around that pitch. | 0.88 | 0.0 | 56 | 6e-17 |
| Vocal | Vowel Cycle Women | 64 | The vowel triangle walked in eight steps (ee, ih, eh, ae, ah, aw, uh-oo, oo) with the average formants of women (Peterson and Barney 1952), voice at 220 Hz; best range about an octave around that pitch. | 0.84 | 0.0 | 41 | 3e-17 |
| Vocal | Whisper To Voiced | 64 | The vowel ah (men, 150 Hz): frame 0 is a whisper (formant shaped noise: random phases and amplitudes), the last frame the voiced pulse train; a level matched cross fade. | 0.90 | 0.3 | 45 | 3e-17 |

Largest level spreads: PWM Dual Phase 9.5 dB, PWM Triple Stack 6.9 dB, PWM Saw Blend 6.4 dB, Harmonic Band Sweep 6.3 dB, Organ Drawbars 6.1 dB, Glass Harmonica 5.0 dB. Where the spread is over 4 dB the peak limit stops the evening (a very peaky frame: a click, a narrow pulse, a bright buzzy saw); the first 16 tables, normalised by peak, have larger RMS spreads by construction.

## Twelve suggestions for the sound-set work

1. **Analog / Saw Filter Sweep**: bass and lead presets that need a built-in filter sweep driven by one macro or the mod wheel (frame = cutoff); cheap alternative to a filter envelope.
2. **Analog / Saw Stack Spread**: supersaw-like pads and trance leads: frame position on an LFO or on velocity widens the stack without unison cost.
3. **Analog / Sync Sine Sweep and Sync Saw Sweep**: screaming mono leads and bass: frame on the pitch envelope or velocity gives the classic sync sweep.
4. **Digital / FM Chain 1-2-3**: electric piano, bell and mallet presets: frame on a decaying envelope (key down 0, tail 63) for the index decay; set Osc B to a sine one octave down.
5. **Digital / Phase Distortion Resonance**: acid-style basses and squelchy plucks: frame on an envelope with fast decay.
6. **Spectral / Bore Odd To Even**: reed, clarinet and sax-like leads: frame on breath or aftertouch.
7. **Spectral / Harmonic Band Sweep**: wah and talking basses with the frame on an LFO or an envelope follower; also good as a spectral filter table.
8. **Vocal / Vowel Cycle Women and Vowel Cycle Men**: vocal pads and talk-box leads: frame on slow LFO or mod wheel; keep the played range within an octave around 130 Hz (men) or 220 Hz (women).
9. **Vocal / Choir Blend**: choir pads with a long attack: Osc A on the table, a second oscillator one octave up at low level, chorus and reverb.
10. **Metallic / Bell Pitch Walk and Free Bar Modes**: mallet, vibraphone and bell presets where the frame follows velocity (harder = brighter): the partials shift as the frame moves.
11. **Metallic / Gong Modes Swell and Cymbal Cloud**: reverse-swell pads, cymbal-like risers and impacts: frame on a slow rising envelope.
12. **Noise / Noise Band Sweep and Breath Air Bumps**: wind, riser and breath layers (Osc B at low level under a tonal oscillator); frame on a rising envelope for sweeps.

## What is not certain

- Nothing here was listened to. Vowel tables use harmonic positions of one pitch (see each table's pitch in its description): at other pitches the formants move with the pitch.
- The inharmonic metallic tables put real-valued partial positions on the integer harmonic grid by splitting each partial between two neighbours: a movement of the partials is a cross fade of two harmonics, which sounds a little like a chorus on slow scans.
- The oscillator cuts at its own mip levels: tables that are bright up to 300 to 400 harmonics are filtered at high notes by the engine; check the top octave by ear.

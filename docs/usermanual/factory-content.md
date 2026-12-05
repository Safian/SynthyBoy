# Factory content

The wavetables, samples, multisample instruments and impulse responses that come with SynthyBoy, how to load them on the oscillator screens, and how to add your own.

## What is included

About 25 MB of sound material, installed with the plugin (folder layout: [Installation](INSTALL.md)).

| Content | What you get |
|---|---|
| **Wavetables** | 86 tables in six categories: Analog (26), Digital, Spectral, Vocal, Metallic and Noise (12 each). |
| **Samples** | 12 mono or stereo WAV recordings and textures (44.1 kHz, 16-bit). |
| **Multisample instruments** | 3 key-mapped SFZ instruments with several key zones and velocity layers. |
| **Impulse responses** | 3 stereo 24-bit impulse responses for the Convolve effect: a guitar cabinet, a studio plate and a small room. |

### License

Everything in the pack, the presets included, was synthesised from scratch with maths and physical modelling. There is no third-party audio. It is released under **CC0 1.0** (public domain): use it in commercial music, film, broadcast, sound design and live performances, with no royalties and no attribution required.

## Factory wavetables

Every table is a *scan*. Move the frame position (**WT POS**) with an LFO, an envelope, velocity or a macro to explore the changes in timbre. The tables work in the Wavetable oscillators (Osc A, B and C) and as spectral filter tables in the Spectral oscillator. See [How SynthyBoy wavetables are made](wavetable-generation.md) for the synthesis methods and how scans are checked.

- Each frame is one 2048-sample cycle. Most tables have 256 frames; 16 shorter ones have 31 to 64 (see the Frames column).
- Vocal tables are tuned to one pitch, given in the description. Play within about an octave of it.
- Metallic tables with non-integer partials can sound slightly chorused on slow scans.
- High notes are band-limited automatically.


### Analog (26 tables)

| Table | Frames | What the scan does |
|---|---:|---|
| Octave Saw Stack | 256 | A saw to which a saw an octave up and one two octaves up are added (the 2x weight 0 to 1, the 4x weight 0 to 0.8): the layered octaves of an organ-like analog stack; transpose down for a sub-octave blend. |
| Pulse Hard Sync | 256 | A synced square slave from 1 to 10 times the master: a pulse that grows a bright edge. |
| Pulse Stack Spread | 256 | Three stacked pulses whose widths spread apart from one 40 % pulse to a wide fan. |
| Pulse Width Narrow | 256 | A pulse narrowing from a 50 % square to a thin 3 % pulse. |
| Pulse Width Sweep | 256 | A plain pulse whose width narrows from 50 % (square) to 5 % (thin reedy pulse). |
| PWM Dual Phase | 64 | Two opposite saws, the second a variable distance behind: the distance breathes 8 % to 50 % to 8 %, pulse to thin comb. |
| PWM Saw Blend | 64 | A pulse whose width sweeps 50 % to 4 % while a saw fades in under it: the width modulated saw of string machines. |
| PWM Triple Stack | 64 | Three pulse waves stacked, their widths walking apart from 50 % towards 6 % and 94 %: a PWM unison in one table. |
| Saw Filter Sweep | 256 | A saw through a resonant 4 pole low pass: the cutoff opens from the 2nd to the 150th harmonic (slow start, fast end), resonance peak riding on it. |
| Saw Hard Sync | 256 | A synced saw slave from 1 to 12 times the master, with a fade window. |
| Saw Harmonic Build | 256 | A saw built up harmonic by harmonic: from the fundamental alone to 300 harmonics, each new one fading in. |
| Saw Lowpass Sweep | 256 | A saw through a resonant low pass whose cutoff opens from harmonic 2 to 360. |
| Saw Soft Clip | 256 | A saw driven into a tanh soft clipper, the drive rising 0.5 to 14: saw to a rounded square-like overdrive. |
| Saw Stack Spread | 256 | Seven saws whose phases fan out from together to +-0.45 cycle: a single saw thins into a staircase and a comb, the supersaw look frozen in one cycle. |
| Saw To Square | 256 | A saw morphs into a square: the saw weight falls as the square weight rises. |
| Sine Hard Sync | 256 | A hard synced sine whose slave runs from 1 to 8 times the master, with a fade window against clicks. |
| Sine Shape Walk | 256 | Sine, triangle, saw and square in turn, cross faded smoothly. |
| Sine Wavefolder | 256 | A sine through a wave folder whose drive rises from 1 to 8: more and more folds. |
| Square Hard Sync | 256 | A synced square slave from 1 to 12 times the master, with a Hann window for a smooth bright sweep. |
| Square Odd Build | 256 | A square built from its odd harmonics: from the fundamental alone to 300 harmonics. |
| Sync Saw Sweep | 256 | Hard sync with a saw slave, ratio 1 to 7: a rougher, brighter sweep than the sine slave. |
| Sync Sine Sweep | 256 | Hard sync: a sine slave resets every cycle and its ratio rises 1 to 9; the classic searing formant sweep. |
| Triangle Fold | 256 | A triangle through a folder, the gain 1 to 7.5: triangle, then folded humps appear (the west coast fold on a smooth source). |
| Triangle Skew | 256 | A triangle whose peak leans from the middle to the start: triangle to a soft saw. |
| Triangle To Saw | 256 | A cross fade, level matched, from a pure triangle (frame 0) to a saw (frame 255): the odd-only soft tone grows the even partials. |
| Triangle Wavefolder | 256 | A triangle through a wave folder with drive 1 to 7: from smooth to many sharp folds. |

### Digital (12 tables)

| Table | Frames | What the scan does |
|---|---:|---|
| Bit Reduced Sine | 256 | A sine with a little saw, quantised to fewer and fewer bits (about 10 down to 1.8): smooth tone to a stepped, gritty one. |
| FM Chain 1-2-3 | 256 | A three operator chain: carrier 1, modulator 2 (index 0 to 3) itself modulated by an operator at 3 (index 0 to 2.5): the sweep passes through brass-like and bell-like colours. |
| FM Feedback Saw | 64 | One operator with feedback 0 to 1.9: sine, saw, noisy saw. |
| FM Index Sweep | 64 | 2:1 FM, the index rising 0 to 9: sine, brass, metal. |
| FM Ratio Ladder | 64 | Modulator ratios 1 to 8, eight frames each, the index rising 1 to 5 inside each step: the character jumps at every step and sweeps inside it. |
| FM 3 To 1 Index | 256 | FM with the modulator at 3 times the carrier, the index rising 0 to 8 (slow start): sine, hollow odd-ish tone, bright glassy FM. |
| Gauss Formant Sweep | 256 | A gaussian windowed cosine burst once per cycle (a digital formant), its centre frequency swept 1.5 to 26 harmonics: a hard, nasal, vowel-less formant sweep. |
| Phase Distortion Knee | 256 | A cosine whose phase has a knee moved from the middle (0.5) to 0.04 of the cycle: sine to a pulse-like pinched wave. |
| Phase Distortion Resonance | 256 | A sine with a falling window whose frequency is swept 1 to 16 cycles per period: the resonant filter sweep of phase distortion synthesis. |
| Sine Fold Sweep | 64 | A sine through a wave folder, the gain 0.4 to 14: sine, triangle, dense folded metal. |
| Sine To Square Shaper | 256 | A sine pushed through a power-law shaper, the exponent falling 1.0 to 0.06: sine, rounded square, hard square. |
| Step Sequence Morph | 256 | Eight levels per cycle read like a step sequencer pattern that morphs through five random patterns (slewed corners): wave sequencing staircases. |

### Spectral (12 tables)

| Table | Frames | What the scan does |
|---|---:|---|
| Bell Strike | 64 | Additive bell partials (a hum, a prime, a tierce, a nominal cluster) whose high members fade as the frames go on. |
| Glass Harmonica | 48 | A sparse set of partials (1 3 5 7 ...) that opens one by one and closes again. |
| Bore Odd To Even | 256 | A cross fade from odd harmonics only (a cylindrical reed) to the full series (a conical bore), level matched: clarinet colour to saxophone colour. |
| Comb Spectrum Slide | 256 | A comb of period 6 harmonics, depth 90 %, slides across the spectrum of a gently falling series by one full period: the notches walk through the partials. |
| Dispersion Sweep | 256 | A flat 1/n spectrum whose partial phases rotate with n squared: the magnitudes never change, the waveform sweeps from a saw through chirps to noise-like ripples (a phase-only scan). |
| Even Harmonic Ladder | 256 | The fundamental plus even harmonics only (octave, 4th, 6th ...) up to the 60th: a sine grows an octave-stacked, reedy tone. |
| Harmonic Band Sweep | 256 | A 1/n series with one band of harmonics lifted 24 dB, its centre rising from the 1.5th to the 120th partial (accelerating): a swept bandpass written into the cycle. |
| Harmonic Sieve | 32 | A saw with only every n-th harmonic kept, n = 1 to 16, two frames each: octaves, fifths, ghost chords. |
| Odd Harmonic Ladder | 256 | Odd harmonics (1/n) are added one after the other, 1 up to the 60th: a pure sine grows into a hollow square-like tone. |
| Organ Drawbars | 31 | Sixteen drawbar registrations of a tonewheel organ with an interpolated frame between each (31 frames); the cycle is the 16 foot fundamental: transpose +12. |
| Prime Harmonics | 256 | Only prime-numbered harmonics (2 3 5 7 11 ...) plus the fundamental, more of them as the frames go on: an irregular, bell-ish spectrum that is still a pitch. |
| Spectral Tilt Sweep | 256 | The harmonic roll-off steepens from 0.3 (buzzy) to 2.6 (almost a sine): the brightness control as a table. |

### Vocal (12 tables)

| Table | Frames | What the scan does |
|---|---:|---|
| Breathy To Pressed | 256 | One vowel (ah, men, 150 Hz) with the voice source changing: steep tilt, boosted fundamental and noise (breathy) to a flat tilt (pressed, shouted). |
| Choir Blend | 256 | Men, women and children sing the vowel sequence ah, aw, oo, eh, ee, ah together (scattered phases, level matched mix) at 175 Hz. |
| Choir Singers Shift | 48 | The vowels A, O, U through a male, a female and a child's vocal tract and back: a choir whose singers change (48 frames). |
| Diphthong Series | 256 | Eight diphthongs of 32 frames each (ah-ih, ah-oo, aw-ih, eh-ih, ee-oo, oo-ah, ae-aw, eh-ah), each gliding from its first to its second vowel; a stepped table, the jump between diphthongs is intended. |
| Vowel Sweep AEIOU | 64 | The vowels A E I O U in turn through the formants of a voice at 220 Hz (best range A2 to A4). |
| Overtone Duet | 256 | Two narrow resonances over the same drone cross in opposite directions: one climbs from the 4th to the 20th partial while the other falls from the 20th to the 4th. |
| Overtone Throat Sweep | 64 | A narrow resonance walks up the harmonic series from the 4th to the 20th partial and back over a fixed drone. |
| Tract Length Sweep | 256 | The vowel ah with all formants scaled 0.6 to 1.7: a giant to a chipmunk (the vocal tract length), pitch fixed at 150 Hz. |
| Vowel Cycle Children | 256 | The vowel triangle walked in eight steps (ee, ih, eh, ae, ah, aw, uh-oo, oo) with the average formants of children (Peterson and Barney 1952), voice at 262 Hz; best range about an octave around that pitch. |
| Vowel Cycle Men | 256 | The vowel triangle walked in eight steps (ee, ih, eh, ae, ah, aw, uh-oo, oo) with the average formants of men (Peterson and Barney 1952), voice at 130 Hz; best range about an octave around that pitch. |
| Vowel Cycle Women | 256 | The vowel triangle walked in eight steps (ee, ih, eh, ae, ah, aw, uh-oo, oo) with the average formants of women (Peterson and Barney 1952), voice at 220 Hz; best range about an octave around that pitch. |
| Whisper To Voiced | 256 | The vowel ah (men, 150 Hz): frame 0 is a whisper (formant shaped noise: random phases and amplitudes), the last frame the voiced pulse train; a level matched cross fade. |

### Metallic (12 tables)

| Table | Frames | What the scan does |
|---|---:|---|
| Bell Pitch Walk | 256 | A church-bell family of twelve partials (hum 0.5, prime, tierce 1.18, quint 1.5, nominal 2 ...) whose prime walks from the 2nd to the 12th harmonic: the bell grows from a dull clang to a bright shimmer. |
| Bowl Beating Pairs | 256 | Singing bowl modes (1, 2.7, 5.2, 8.4 ...) each split into a close pair whose spacing opens from 0 to 1.4 harmonics: the slow beating of a rubbed bowl becomes a wide chorus. |
| Cymbal Cloud | 256 | Thirty-six partials scattered between the 6th and the 160th harmonic (seeded), each wobbling by up to 6 harmonics once over the scan: a shimmering, never repeating metal cloud. |
| Drum Membrane Modes | 256 | The modes of an ideal circular membrane (1, 1.59, 2.14, 2.30, 2.65 ...) with the fundamental walking from harmonic 2 to 10: a tom to a metallic tambourine-like drum. |
| Free Bar Modes | 256 | The modes of a free bar (1, 2.756, 5.404, 8.933, 13.34, 18.64 ...) with the fundamental walking from harmonic 1 to 6: vibraphone and marimba bar colours from soft to bright. |
| Gong Modes Swell | 256 | The thirteen modes of the factory gong sample around the 3rd harmonic; the upper modes swell from 45 % to full weight (bright^n): the bloom of a struck gong. |
| Metal Comb Sweep | 64 | A comb sweeps through a saw's spectrum (spacing 3 to 16 harmonics): ringing metal. |
| Random Metal Morph | 256 | Six seeded random sets of 14 inharmonic partials (5th to 150th harmonic) cross faded one into the next: an anvil, a pipe, a can, each blending into the following. |
| Resonant Comb Metal | 256 | A falling saw spectrum through a resonant (feedback) comb, delay 0.03 to 0.4 of the cycle, feedback 0.9, phases scattered: sharp ringing peaks that drift like a flanged cymbal. |
| Ring Mod Glide | 256 | A sine with its octave, ring modulated by a sine whose ratio glides continuously from 1 to 9.5: the sum and difference lines slide through the spectrum (non-integer ratios give inharmonic clang). |
| Ring Mod Ladder | 64 | Ring modulation of two sines at the integer ratios 2 to 17, four frames each, the depth rising inside a step. |
| Ring Mod Saw Glide | 256 | A 24 harmonic saw ring modulated by a sine gliding 0.5 to 12.5 harmonics (with a quarter of the dry saw kept): dense, inharmonic metal that resolves at the integer ratios. |

### Noise (12 tables)

| Table | Frames | What the scan does |
|---|---:|---|
| Breath Air Bumps | 256 | Noise through two broad resonances (like the chiff and tube of a flute): the lower rises from the 18th to the 60th harmonic, the upper from the 70th to the 190th. |
| Colour Tilt Sweep | 256 | One frozen noise spectrum whose tilt moves from -1 (blue, hissy) through white and pink to 2.2 (brown, rumbling): the colour of noise as a scan. |
| Crackle Pulses | 256 | Three clicks per cycle growing to 64 clicks (seeded positions, signs and a short decay tail): a few ticks become a crackling, then a dense rattle. |
| Frozen Noise Variations | 256 | Four different frozen noises (seeds 11 to 14) cross faded one into the next: the texture changes character while the colour stays the same. |
| Noise Band Sweep | 256 | Frozen white noise with one narrow band (a quarter octave) lifted 30 dB, its centre rising from the 3rd to the 300th harmonic: whistling wind sweeping up. |
| Noise Burst Widening | 256 | A gaussian burst of noise once per cycle that widens from 6 % to the whole cycle: a click, a puff, a steady noise (the scan is the duty cycle of a noise gate). |
| Noise Notch Sweep | 256 | Frozen noise (slightly dark) with a deep notch (34 dB) sweeping from the 4th to the 250th harmonic: the phaser-on-noise sound. |
| Noise To Saw | 256 | A level matched cross fade from frozen noise to a 200 harmonic saw: noise that gathers into a buzzing tone. |
| Noise To Sine | 256 | A level matched cross fade from frozen noise to a pure sine: a breath that condenses into a tone. |
| Pink Lowpass Sweep | 256 | Frozen pink noise through a resonant 4 pole low pass whose cutoff falls from the 300th to the 2nd harmonic (quickly at first): a filter closing on noise. |
| Rumble To Hiss | 256 | A cross fade, level matched, from low rumble (noise below the 14th harmonic) to bright hiss (noise above the 120th): the energy moves from the bottom to the top. |
| Sparse Spectrum Fill | 256 | A noise spectrum with only 2 % of the harmonics present, filling to 100 %: a few ringing lines, a crackling comb, then full noise. |

## Factory samples

For the Sample, Granular and Spectral oscillators. The samples are 44.1 kHz WAV files, peak-normalised to -1 dBFS. Pitch and loop metadata are included where the sample defines them. See [How SynthyBoy factory samples are made](../../scripts/gen-content-pack.KNOWLEDGE.md) for the synthesis methods.

| Sample | Length | Channels | Best with | Sound |
|---|---|:---:|---|---|
| `bowed_tone.wav` | 3.15 s | 1 | Sample, Granular, Spectral | Bowed string at middle C (MIDI 60) with 5 Hz vibrato and seamless loop points. Expressive solo strings and sustained pads. |
| `breath_noise_burst.wav` | 1.20 s | 1 | Sample, Granular | Three resonant bands of breath noise. Flute chiffs and organ air on note attacks. |
| `chord_pad_sections.wav` | 8.00 s | 1 | Granular, Spectral | Four crossfaded chords (Cmaj7, Amin7, Fmaj7, G6), 2 s each. Ambient clouds and spectral morphs. |
| `drum_loop_120bpm.wav` | 4.00 s | 1 | Sample (slice), Granular | Two-bar acoustic drum break at 120 BPM: kick, snare, ghost snares, closed and open hats. Slice it across 32 keys or glitch it with grains. |
| `glass_ping.wav` | 3.00 s | 1 | Sample, Granular, Spectral | Struck crystal wine glass at C5 (MIDI 72), six inharmonic partials, natural beating. Glass harps and crystalline plucks. |
| `gong_metal.wav` | 4.00 s | 1 | Sample, Granular, Spectral | Deep metal gong at C2 (MIDI 36), 13 inharmonic modes and a high sizzle. Reverse swells and metal grain swarms. |
| `mallet_marimba.wav` | 1.80 s | 1 | Sample, Granular | One struck marimba bar at middle C. Round wooden plucks. |
| `pluck_string.wav` | 2.50 s | 1 | Sample, Granular | Plucked string at middle C with a natural high-frequency decay. Harp plucks and frozen string drones. |
| `rising_texture.wav` | 6.00 s | 1 | Granular, Sample | Tension riser: a noise band climbing from 250 Hz to 7 kHz over a two-octave gliding harmonic stack. |
| `vinyl_noise_bed.wav` | 4.00 s | 2 | Sample | Stereo vinyl noise: hiss, rumble, 50 Hz hum, crackles and pops. Vintage warmth under keys and pads. |
| `voice_sweep_aeiou.wav` | 5.00 s | 1 | Granular, Spectral | A sung A, E, I, O, U at C3 (MIDI 48) with vibrato and breath. Scrub it with the mod wheel or the grain playhead. |
| `vowel_pad.wav` | 4.10 s | 1 | Spectral, Granular, Sample | Three voices singing sustained A and O at middle C, with a seamless vibrato loop. Choirs and spectral freezes. |

### Multisample instruments

For the Multisample oscillator. Each instrument is an `.sfz` file with its WAV recordings.

| Instrument | Key zones | Velocity layers | Sound |
|---|:---:|:---:|---|
| `pluck_nylon` | 6 | 1 | Nylon-string guitar recorded in six zones (roots MIDI 36, 45, 54, 63, 72, 81). |
| `mallet_marimba` | 5 | 2 | Marimba. Soft playing (velocity 1 to 84) gives round, dark bars; hard strikes (85 to 127) add a sharp mallet knock. |
| `glass_bells` | 4 | 1 | Struck wine glasses in four octave registers (roots MIDI 48, 60, 72, 84). |

### Impulse responses

For the Convolve effect (zero latency). All are stereo, 24-bit, 44.1 kHz and level-matched, so the wet signal is as loud as the dry signal at an IR gain of 0 dB.

| Impulse response | Length | Sound |
|---|---|---|
| `cabinet_colour.wav` | 90 ms | Open-back guitar cabinet: low roll-off below 70 Hz, a thump at 95 Hz, presence peaks at 2.5 and 3.3 kHz, lowpass at 5.2 kHz. Warms electric pianos and basses. |
| `plate.wav` | 1.45 s | Bright studio plate, RT60 1.25 s, with a high-frequency sheen that fades in 0.35 s. Space for vocals, strings and bells. |
| `small_room.wav` | 0.70 s | Intimate room: eight early reflections in the first 46 ms and a smooth, darkening 0.42 s tail. Glues drum breaks and mallets together. |

## Which presets use which files

Presets marked † in [Factory sounds](factory-sounds.md) use these files. Wavetables are listed by their browser name.

| Preset | Files |
|---|---|
| Acoustic Bore Reed | Bore Odd To Even (wavetable) |
| Air Chiff Flute | Breath Air Bumps (wavetable) |
| Analog Sweep Bass | Saw Filter Sweep (wavetable) |
| Bowed MPE Strings | `bowed_tone.wav` |
| Breakbeat Slice Keys | `small_room.wav`, `drum_loop_120bpm.wav` |
| Breath Flute Lead | `breath_noise_burst.wav` |
| Cathedral Bell Ring | Bell Strike (wavetable) |
| Choir Swell Ensemble | Choir Blend (wavetable) |
| Chord Cloud Pad | `chord_pad_sections.wav` |
| Cymbal Cloud Riser | Cymbal Cloud (wavetable) |
| Diphthong Morph Vox | Diphthong Series (wavetable) |
| Dispersion Phase Pad | Dispersion Sweep (wavetable) |
| Drawbar Organ Keys | Organ Drawbars (wavetable) |
| Dusty Rhodes Keys | FM Index Sweep (wavetable), `cabinet_colour.wav`, `vinyl_noise_bed.wav` |
| FM Chain Tine Keys | FM Chain 1-2-3 (wavetable) |
| Free Bar Vibraphone | Free Bar Modes (wavetable) |
| Frozen Pluck Drone | `plate.wav`, `pluck_string.wav` |
| Glass Ping Pluck | `plate.wav`, `glass_ping.wav` |
| Glass Zone Bells | `plate.wav`, `glass_bells` (instrument) |
| Gong Bloom Pad | Gong Modes Swell (wavetable) |
| Gong Grain Swarm | `gong_metal.wav` |
| Harmonic Wah Bass | Harmonic Band Sweep (wavetable) |
| Ladder FM Bass | FM Ratio Ladder (wavetable) |
| Marimba Layer Keys | `small_room.wav`, `mallet_marimba` (instrument) |
| Nylon Zone Pluck | `pluck_nylon` (instrument) |
| PD Reso Acid Bass | Phase Distortion Resonance (wavetable) |
| Pink Noise Sub | Pink Lowpass Sweep (wavetable) |
| Reese Dual Phase Bass | PWM Dual Phase (wavetable), `cabinet_colour.wav` |
| Reverse Gong Swell | `plate.wav`, `gong_metal.wav` |
| Rising Grain Riser | `rising_texture.wav` |
| Shimmer Bell Walk | Bell Pitch Walk (wavetable) |
| Soprano Vowel Pad | Vowel Cycle Women (wavetable) |
| Spectral Bowed Glass | Glass Harmonica (wavetable), `bowed_tone.wav` |
| Spectral Chord Morph | `chord_pad_sections.wav` |
| Spectral Gong Pad | `gong_metal.wav` |
| Spectral Vowel Freeze | `vowel_pad.wav` |
| Step Morph Pluck | Step Sequence Morph (wavetable) |
| Stutter Grain Kit | `drum_loop_120bpm.wav` |
| Sync Saw Raw Bass | Sync Saw Sweep (wavetable) |
| Sync Sine Screamer | Sync Sine Sweep (wavetable) |
| Talk Box Baritone | Vowel Cycle Men (wavetable) |
| Throat Singer Drone | Overtone Throat Sweep (wavetable) |
| Trance Stack Lead | Saw Stack Spread (wavetable) |
| Vinyl Crackle Bed | Crackle Pulses (wavetable) |
| Vowel Scrub Choir | Vowel Sweep AEIOU (wavetable), `plate.wav`, `voice_sweep_aeiou.wav` |
| Vowel Table Lead | Vowel Sweep AEIOU (wavetable) |
| West Coast Wavefold | Sine Fold Sweep (wavetable) |
| Wind Sweep Riser | Noise Band Sweep (wavetable) |

## Load content on the oscillator screens

### Wavetables

1. On **Osc A**, **Osc B** or **Osc C** (or the oscillator part of the Play page), set the type to **WAVE**.
2. Tap the table name (or its list button). The wavetable browser opens as a list. It starts in the category of the table you are playing, with that table marked.
3. Tap the category bar at the top (it shows a back arrow) to see all categories: **Basic**, **Morph**, the categories of the installed packs (Analog, Vocal and so on), your own folders and **User**. Tap a category to see its tables.
4. Tap a table to play it. Built-in tables load at once. A table from a pack or from your own files is read from the card or drive while the amber bar shows at the top of the page. The old table keeps playing until the new one is ready.
5. Scan the frames with **WT POS**. A table with one frame is a single cycle.

**Stepping.** With a built-in table, the selector arrows (and the Q knob on it) step through the 15 built-in tables. With a table from a file they step to the previous or next table of the same category, so you can audition a whole category with the knob. They stop at the first and last table (no wrap). To get back to the built-in tables, open the browser.

A file that cannot be used (too large, empty, not a table) says why in its row ("not a wavetable file: ...") and on the display for a few seconds. The sound does not change.

### Your own wavetables

Copy WAV files into `SynthyBoy/Wavetables/` at the top of the **SD card**, a **USB drive**, or the plugin's own `Content` folder (`Content/SynthyBoy/Wavetables/`, for machines without a card). Create the folders if they are missing. No index and no restart: the browser lists what is there each time it opens.

- A file directly in `SynthyBoy/Wavetables/` appears in the category **User**.
- A folder inside it is a **category** with the folder's name, and its WAV files are its tables. One folder level only; deeper folders are not listed. The same folder name on the card and on a drive is one category.
- Add-on wavetable packs in the plugin's `Content/packs` folder are listed too, grouped by the category set in the pack.

**Which files work:**

- WAV, mono (a stereo file uses its left channel), 16, 24 or 32 bit integer or 32 bit float, up to **16 MB**.
- The usual wavetable WAV is **N frames of 2048 samples** one after the other. Up to 256 frames are used; more are cut off.
- A file with a `clm` chunk (the `<!>1024 ...` chunk that wavetable editors write) uses the frame size in the chunk. Sizes such as 1024 or 4096 are resampled to 2048.
- A file of 16 to 4096 samples whose length is not a multiple of 2048 is a **single cycle** and is stretched to one frame.
- Anything else (a long recording, 8 bit, compressed WAV, FLAC, MP3) is not a table and is refused with a reason.

A preset that uses one of your files remembers it by folder, name and a checksum. On another device the same file in the same folder makes it sound the same.

### Samples, grains and spectra

1. Set the oscillator type to **SAMPLE**, **GRAIN** or **SPEC**.
2. Tap **LOAD SAMPLE** (shown while no file is loaded), or the source name when one is.
3. The content browser opens. The header shows the current folder, and the up arrow (`..`) goes to the parent. The top-level roots are:
   - **PLUGIN CONTENT**: the factory packs.
   - **SD CARD**.
   - **USB <NAME>**: any USB drive or stick.
4. Tap a file to load it. Only `.wav` files are listed. Loading happens in the background, so playback never glitches.
5. The display then shows the waveform, loop points and a live playhead.

### Multisample instruments

1. Set the oscillator type to **MULTI**.
2. Tap **LOAD INSTRUMENT** and open the `instruments` folder in **PLUGIN CONTENT** or on your drive.
3. Pick an `.sfz` file. Key zones, root notes and velocity ranges are read from it.
4. Picking a single `.wav` file instead makes a one-zone instrument across all 128 notes.

## When files are missing

For example when you open a project on a machine that lacks the content, or after moving files.

| Missing | What happens |
|---|---|
| Wavetable (factory or your own, or it no longer matches the preset's checksum) | A clean **saw** plays, and the display says "content missing: <name>". |
| Sample, grain, spectral or multisample file | That oscillator stays **silent**. |
| Impulse response | The Convolve effect passes the **dry signal** through unchanged. |

Factory presets that use sample oscillators also carry a quiet synth layer (10 to 30 % of the oscillator level), so they still play without the pack, at a lower level (about -18 to -32 dBFS) instead of staying silent.

---

[User manual](README.md) · [Factory sounds](factory-sounds.md) · [Oscillators](en/oscillators.md) · [Installation](INSTALL.md)

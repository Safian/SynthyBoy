# FX: effects, racks and splitters

Block and row names are checked against `shell-mpc/ui/fx_layout.h`; ranges, defaults and choice lists against `core/src/param_table.cpp`; device limits against `core/include/synthyboy/quality.h`.

## Racks and slots

**Control reference** · [FX rack](../controls/fx-rack.md) · [FX · Splitter L/M/H](../controls/fx-splitter.md)

There are **ten racks**: MAIN, BUS 1, BUS 2 and seven band racks inside the splitters. The three top-level racks share a pool of **16 slots** for ordinary effects; you can add more than one instance of a type while slots remain. The three splitters and the fixed effect modules used by their bands are separate from that pool.

- **MAIN** processes the sound from the filters and the Mixer's "Effects only" routes.
- **BUS 1** and **BUS 2** are side paths fed by the B1 and B2 sends of the Mixer strips (see [Mixer](mixer.md)). Each has its own chain and goes to the destination set on its strip (Main, Direct, or the other bus).

**The chain bar** shows the processing order of the selected rack. Tap a card to select its effect. Use the header power button to bypass it, the left and right arrows to move it earlier or later, and the trash button to remove it. Removing an ordinary pool effect also clears its modulation routes; bypassing or reordering it preserves them. When the chain is longer than eight cards, the header shows the visible range and total (for example FX 2-9 / 12). Select the outermost card to reveal the next card. Tap **+** to open the effect list and add an available type to the end of the current rack. The list depends on available slots and the rack.

**Splitters and band racks.** A splitter (L/H, L/M/H or M/S) divides the sound into bands, each with its own chain. The splitter page shows one lane per band, with the band's range, status and visible effect cards. Tap a lane or its **+ ADD** tile to open the band, then use the chain's **+** to choose an effect. Tap **< SPLITTER** to return to the splitter. The header path identifies the band even when it is empty. Band racks use the thirteen fixed ordinary modules shared between all seven bands; an already occupied fixed module cannot be added again. Pool effects cannot be moved into a band.

## Effect pages

**Control reference** · [FX Distortion](../controls/fx.md)

The effect panel shows the selected effect's title, its choices, graph, dials and value fields. Larger effects have named sub-tabs such as MAIN, TONE and MOD. **RACK** moves the selected effect to another permitted rack; the view follows it.

- Choice dropdowns open lists of the available choices. Controls that do not apply to the current mode are hidden; for example, RATE and DIVISION are alternatives depending on SYNC.
- The power-off panel is dimmed; its controls and Q-Link parameter targets are disabled. The header still allows power, removal, ordering and rack changes.
- Q-Link groups follow the effect's parameter blocks, including blocks on other sub-tabs. See [Controls](controls.md).
- All thirteen ordinary effects have a graph. These are parameter-driven visualizations, not an audio analyzer. Distortion also has a live input-level indication. Splitters show their band lanes instead of a graph.
- A CPU badge and CPU LIMIT - BYPASSED notice identify an effect skipped by the device budget. See the device limits below.

## FX lists and band navigation

- **Add an effect:** tap the chain's + tile, then tap an available effect type. Use the list pager for additional types. Closing the list without selecting a type changes nothing. If the pool is full, only other available choices, such as an unused splitter, are offered.
- **Move an effect:** open RACK in the editor and select the destination. Ordinary pool effects and splitters can move between MAIN, BUS 1 and BUS 2. Fixed ordinary modules can also move to splitter bands. Moving preserves parameter values and modulation routes.
- **Choose a parameter option:** tap a dropdown in the effect header, select a row, and the list closes. The available controls and Q-Link names follow the selected option. Tap outside the popup to cancel without a write.
- **Edit a band:** select a splitter card, tap a band lane, and edit that band's chain. The header shows the selected band's path, even if it is empty. Use the splitter back button to return. The band effect list only offers unoccupied fixed modules.
- **Modulation:** see [Modulation](modulation.md) for assigning an available continuous FX parameter. When deleting a pool effect, its Matrix assignments are removed; when disabling or moving it, they are retained.

The numbered control pages below use the verified hardware photos where available; the other pages describe the editor layout. A hardware capture is needed to add a numbered plate of each missing or newly changed view, including the lists.

## Device limits

See [effect limits by device](../quality-and-devices.md#heavy-effects-on-gen-1-mpc-key-61).

## The 16 effects

**Control reference** · [FX · Chorus](../controls/fx-chorus.md) · [FX · Compressor · Main](../controls/fx-compressor-main.md) · [FX · Compressor · Bands](../controls/fx-compressor-bands.md) · [FX · Compressor · Upward](../controls/fx-compressor-upward.md) · [FX · Delay · Main](../controls/fx-delay-main.md) · [FX · Delay · Output](../controls/fx-delay-output.md) · [FX · Distortion · Filter enabled](../controls/fx-distortion-filter.md) · [FX · EQ · Main](../controls/fx-eq-main.md) · [FX · EQ · Tone](../controls/fx-eq-tone.md) · [FX · EQ · Mid 2](../controls/fx-eq-mid-2.md) · [FX · FX Filter · Main](../controls/fx-fx-filter-main.md) · [FX · FX Filter · Formant](../controls/fx-fx-filter-formant.md) · [FX · FX Filter · Shape](../controls/fx-fx-filter-shape.md) · [FX · Flanger](../controls/fx-flanger.md) · [FX · Phaser](../controls/fx-phaser.md) · [FX · Reverb · Main](../controls/fx-reverb-main.md) · [FX · Reverb · Tone](../controls/fx-reverb-tone.md) · [FX · Reverb · Mod](../controls/fx-reverb-mod.md) · [FX · Hyper/Dimension](../controls/fx-hyper-dimension.md) · [FX · Utility](../controls/fx-utility.md) · [FX · Bode · Shift](../controls/fx-bode-shift.md) · [FX · Bode · Delay](../controls/fx-bode-delay.md) · [FX · Convolve · Main](../controls/fx-convolve-main.md) · [FX · Convolve · Tail](../controls/fx-convolve-tail.md) · [FX · Splitter L/H](../controls/fx-splitter-l-h.md) · [FX · Splitter L/M/H · Bypass](../controls/fx-splitter-bypass.md) · [FX · Splitter M/S](../controls/fx-splitter-m-s.md)

Block names below identify Q-Link groups; the named effect sub-tabs and individual controls are in the control reference.

1. **Chorus** thickens the sound with delayed copies whose delay is moved by a slow modulation. Blocks: MODULATION (RATE 0.02 .. 8 Hz, or DIVISION with SYNC; DEPTH; FEEDBACK -95 .. +95), VOICES & MIX (VOICES 1 .. 4, DELAY 1 and DELAY 2 1 .. 20 ms, MIX), FILTER & OUT (CUTOFF, SPREAD, LEVEL).
2. **Compressor** evens out loud and quiet parts. Modes: Compress, Limit and Peak. Bands: Multiband, Low band, High band or Single band. Blocks: COMPRESSOR (MIX, ATTACK, RELEASE, BANDS); BAND (a band selector, then MODE, THRESH, RATIO, LEVEL of that band); GAINS & XOVER (the gains and the crossover frequencies); UPWARD (the low and mid thresholds and ratios). LIMITER LATENCY COMP is shown in Limit mode.
3. **Delay** repeats the sound as echoes. Blocks: TIME (SYNC: Free (Hz), Tempo, Tempo dotted, Tempo triplet; TIME or DIVISION; a second time only for the styles that use two times; STYLE: Mono, Stereo, Ping pong, Mid ping pong, Tap->Delay); FEEDBACK & MIX (FEEDBACK, CUTOFF, SPREAD, MIX); OUTPUT (OFFSET L, OFFSET R, LEVEL, HQ = high quality).
4. **Distortion** adds harmonics by clipping, folding or reducing the signal. Blocks: DISTORTION (TYPE, DRIVE -30 .. +30 dB, MIX, LEVEL); FILTER (FILTER ORDER: None, Pre, Post; CUTOFF, RESONANCE, and BLEND while the filter is on); TRACK (the key tracking of the filter).
5. **EQ** is a tone control with three bands and an optional second middle band. Blocks: LOW & MID (the low band's MODE, CUTOFF and GAIN -24 .. +24 dB, and the mid band); HIGH & OUT (the high band and LEVEL); RESONANCE; MID 2 (Off, Peak, Notch). **BAND SHAPE** chooses State variable or Biquad, the two ways the bands are calculated.
6. **FX Filter** is a filter on the whole signal, with the same models as the voice filters. Blocks: FILTER (STYLE, CUTOFF, RESONANCE); DRIVE & SHAPE (DRIVE, MIX, BLEND, KEY TRACK); OUTPUT (LEVEL, PAN, VAR, CLEAN); the formant model shows only what it reads on the MAIN page: FORMANT X, FORMANT Y, F. TRANS, MIX, F. SPREAD and F. RESO (CUTOFF, RESO, DRIVE, BLEND, KEY TRACK and VAR are hidden).
7. **Flanger** sweeps a very short delay with feedback. Blocks: MODULATION (RATE 0.04 .. 4 Hz or DIVISION, SYNC, DEPTH, CENTER 20 .. 16000 Hz); FEEDBACK & OUT (FEEDBACK -100 .. +100, PHASE, MIX, LEVEL).
8. **Phaser** sweeps notches through the sound. Blocks: MODULATION (RATE 0.04 .. 4 Hz or DIVISION, SYNC, DEPTH, CENTER); FEEDBACK & OUT (FEEDBACK, PHASE, MIX, LEVEL); SWEEP (DEPTH 2, BLEND).
9. **Reverb** adds the space of a room or hall. Its table page has four rows: REVERB (MIX, SIZE, DECAY 20 .. 30000 ms, PRE-DELAY, and the ALGORITHM choice: Dense, Plate, Hall, Vintage, Nitrous, Basin); MIX & SPACE; INPUT & LOW; DIFFUSION & MOD. ROOM is shown only in Nitrous, FEEDBACK only in Nitrous and Basin. **FORCE ON** (tone panel) controls [budget exemption](../quality-and-devices.md#heavy-effects-on-gen-1-mpc-key-61). To confirm on the device: which of the diffusion and damping controls each algorithm shows.
10. **Hyper/Dimension.** Hyper thickens the sound with detuned copies (RATE 0.05 .. 10 Hz, UNISON 0 .. 7). Dimension widens the stereo picture. Blocks: HYPER (RATE, UNISON, DETUNE, RETRIGGER); DIMENSION (DIM SIZE, DIM MIX, HYPER MIX, LEVEL).
11. **Utility** holds the housekeeping: polarity, stereo width, pan and filters. Blocks: STEREO & FILTERS (WIDTH 0 .. 200 percent, the low and high filters HPF and LPF, MONO BASS with its FREQUENCY 20 .. 500 Hz); MONO & MIX; POLARITY (L, R).
12. **Bode** shifts all frequencies of the sound by a fixed amount, a frequency shifter, with delay and feedback. Blocks: SHIFT (SHIFT, RANGE, DIRECTION, BALANCE); FEEDBACK & MIX; DELAY (DELAY or DIVISION, SYNC); STEREO (WIDTH, MONO INPUT, RETRIGGER).
13. **Convolve** gives the sound the character of a recorded space by convolving it with an impulse response. Blocks: IMPULSE (IR: None or Preset IR; SIZE; TONE; PRE-DELAY); ENVELOPE (ATTACK, DECAY, MIX, SCALING); TAIL (SYNC, MIN PHASE, DAMP, IR GAIN); OUTPUT (LEVEL). **SCALING** is Relative (size and decay relative to the impulse) or Seconds (absolute times).
14. **Splitter L/H**, 15. **Splitter L/M/H**, 16. **Splitter M/S** divide the sound into bands. L/H has SPLIT FREQUENCY and a bypass switch per band; L/M/H has LOW and HIGH SPLIT and the bypass switches of its three bands; M/S splits into the middle (what both channels share) and the sides, with its own bypass and LEVEL.

The effect graphs illustrate the current settings, not measured audio. Reverb shows the nominal wet decay in dB over time and the early reflections. Chorus shows the left/right delay motion and a frequency response at a fixed representative LFO phase. Hyper/Dimension shows the actual nominal stereo delay taps, the dry signal and the Hyper detune range; it does not show the live LFO trajectory. Convolve shows the attack/decay wet gain over the selected impulse’s actual stretched duration, including free or synced pre-delay and IR gain, not the measured waveform. If no impulse is selected or available, the graph says so. Imported variants without a supported model display a notice. The hardware verification covers graph visibility, responsiveness and presentation.

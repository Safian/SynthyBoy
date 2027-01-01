# Mixer screen

**Tab:** Mix (`mixer`, function key Mix): one tab body of ten channel strips; no peek tab bar. See the [manual](../../usermanual/en/mixer.md) and [screen capture](../../screens/mixer.jpg).

## What it shows

Ten strips left to right: A, B, C, D, NOISE, F1, F2, BUS 1, BUS 2 and MAIN. Each strip has a group-coloured name header, native Solo/Mute buttons with independent visual states (MAIN: FX enable and master mute), a destination field, calibrated LEVEL fader with independent left/right peak meters and clip indicators, and two bus sends on sources and filters. Source PAN sets stereo position; filter F-PAN offsets cutoff between channels and has no effect when filtering is bypassed. Under the shorter MAIN fader, in the row of B2, DIRECT sets `direct.level` (the Direct Out bus); it is dimmed while no source, filter or bus is routed to Direct Out. Generators switched off retain read-only dimmed controls; a bypassed filter passes audio and keeps its sends, Solo and Mute, while its LEVEL, F-PAN and destination are dimmed. The native strip frames and touch/aperture geometry use matching 115 × 612 rectangles, spread evenly from x=8 to x=1272 and starting at y=8 relative to the tab.

PAN, F-PAN and both sends use one SDK 6.2 `ValueSlider` recipe. Three full vertical dials would displace the fader and stereo meters. Each slot accepts vertical drags over its full area. The disabled source retains two passive labels. Q-Link assignment stays on LEVEL.

## Definitions

`skin/defs_mixer.json`: the four strip frames, pan/send controls, destination label and calibrated source/return faders with read-only inactive variants. Group accents, dial and meter geometry come from `components/sizes.json` and the shared palette. The decorative frame is passive, has no hardware focus or wheel edit, and only its Data handle is mapped; the sibling controls own their own handles.

## Data

Blocks of `shell-mpc/native_ui_params.h`: `kMixerControl` (`mixer::kSolo`, `kMute`), `kMixerSoloVisual`, `kMixerMuteVisual`, `kMixerStereoBase` (PeakL, PeakR, HoldL, HoldR, ClipL, ClipR per strip). Faders, pans, sends and destinations bind engine parameters directly. The shell checks generator power again at each Mixer native edit and Q-Link write, rather than relying on the last painted control. Mixer-owned destination lists retain their opener provenance and disallow a selection after the generator is switched off. Direct parameter writes share the VST setParameter path with automation; the inactive-generator guard applies while the Mixer is active, and ordinary off-page writes remain available. The display owner formats direct native values with units and PAN direction. Solo/Mute controls write engine masks, persisted in `ParamValues::mixerMute` / `mixerSolo`; a state without either mask clears it. The shared C++ routing helper is the only owner of derived Solo/Mute visual states. Live routing telemetry describes the effective audio paths of active voices; the authored routing is the fallback before matching telemetry arrives. See [FX modulation](../../dsp-knowledge/fx-modulation.md).

## Stereo meter readout

Each strip has two native Meter widgets with independent peak and hold, plus two passive clip caps. There is no RMS signal or binding. Source and filter taps sum stereo voice contributions after level and pan, before level-envelope and routing processing. Bus taps include upstream input and are post rack, level and mute but before destination routing. Main reads the final stereo engine output before mono fold, the shell make-up gain and limiter. Reading a meter does not modify the audio or voice state. The route snapshot is read directly from the engine by the host presentation, not duplicated in the meter readout.

Each side displays −60…0 dBFS with a 300 ms release. Peaks hold for one second. A raw sample with magnitude at least 1 turns on that side's clip for two seconds. Reset clears telemetry. Native strips allocate 91 px to the fader, 2 px to its gap and 22 px to the stereo block (two 10 px meters with a 2 px gap). Signal artwork is green, amber at −6…−1 dBFS and red at −1…0 dBFS.

`mixer_stereo_host` checks signal sides, hold and clip, unaffected audio and read-only parameter behavior. `mixer_binding_host` checks bypass behavior, geometry, Q mapping and Solo/Mute presentation. `test_native_mixer_components.py` verifies the meter geometry, passive controls and visual frame contract.

## Tab exit and page loading

On layout entry (`MixerUi::update`), `inst.setUiFullOpen(!nativeBase())` keeps the ordinary Overlay Instance frame for native root operation. On leaving the tab (`MixerUi::leftTab`), the native meter reporting is stopped and meters are zeroed, the Solo/Mute visual bank remains cached, and `inst.setUiFullOpen(false)` restores the ordinary root frame.

## Q groups

Q1–Q10 are fixed in strip order on both devices: A, B, C, D, NOISE, F1, F2, BUS 1, BUS 2, MAIN; Q11 is DIRECT. The Key 61 reaches them in banks: [A, B, C, D], [NOISE, F1, F2, BUS 1], [BUS 2, MAIN, DIRECT]. A generator or filter that is off, or DIRECT with nothing routed to it, leaves its Q-Link empty. PAN, sends and destinations are touch only.

## C++ owners

`shell-mpc/overlay/mixer_ui.h` owns LEVEL Q banks, aperture geometry and meter publication; direct touch bindings are owned by the native skin. The plugin publishes Solo/Mute visuals from one cached bank even while hidden. Native definitions and artwork are generated by the component recipes, and the ten strip instances are generated by one Mixer tab builder in `components/native/tabs/tabs.py`. The builder reuses the panel, fader, button, Solo/Mute and meter recipes, resolves actual host handles, and uses the aperture geometry of `MixerUi`.

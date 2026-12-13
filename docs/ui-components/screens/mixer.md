# Mixer screen

**Tab:** Mix (`mixer`, function key Mix): one tab body of ten channel strips; no peek tab bar. **Picture:** `../../screens/mixer.jpg`.

## What it shows

Ten strips left to right: A, B, C, D, NOISE (`mixerStripSourceFrame`), F1, F2 (`mixerStripFilterFrame`), BUS 1, BUS 2 (`mixerStripBusFrame`, level fader 470 high) and MAIN (`mixerStripMasterFrame`). Each strip (115 x 606) has: the name label, solo and mute buttons with their visual knobs (MAIN: FX enable and master mute), the destination field (`mixerDestination56LabelStyle`), the level fader (`mixerSliderLEVEL254LabelStyle`, 470 for buses and MAIN) with stereo peak meters and clip indicators, and (sources, filters) the pan and the two sends (`mixerSliderPAN56`, `mixerSliderB156`, `mixerSliderB256`, each with an `Inactive` twin).

## Definitions

`skin/defs_mixer.json` (13): the four strip frames, the pan and send sliders with their inactive twins, and the three label styles (destination, level 254, level 470).

## Data

Blocks of `shell-mpc/native_ui_params.h`: `kMixerControl` (`mixer::kSolo`, `kMute`), `kMixerSoloVisual`, `kMixerMuteVisual`, `kMixerStereoBase` (PeakL, PeakR, HoldL, HoldR, ClipL, ClipR per strip). The faders, pans, sends and destinations bind engine parameters directly. The Solo / Mute handles write the engine's masks (`IEngine::setMixerSolo` / `setMixerMute`, bit i = strip i); the masks are part of the state (`ParamValues::mixerMute` / `mixerSolo`, the `"mixer":{"mute":N,"solo":N}` block, omitted when both are 0): `buildStateChunk` reads them from the engine, `applyState` sets them with `setMixerMasks` (a state without the block clears them).

## Stereo meter readout

Each strip has two native Meter widgets with independent peak and hold, plus two passive clip caps. There is no RMS signal or binding. Source and filter taps sum stereo voice contributions after level and pan, before level-envelope and routing processing. Bus taps include upstream input and are post rack, level and mute but before destination routing. Main reads final stereo output before mono fold. Reading a meter does not modify the audio.

Each side displays −60…0 dBFS with a 300 ms release. Peaks hold for one second. A raw sample with magnitude at least 1 turns on that side's clip for two seconds. Reset clears the telemetry. Native strips allocate 95 px to the fader, 2 px to its gap and 18 px to the stereo block. Signal artwork is green, amber at −6…−1 dBFS and red at −1…0 dBFS.

`mixer_stereo_host` checks signal sides, hold and clip, unaffected audio and read-only parameter behavior. `UiScreenMixerTests.test_true_stereo_meter_contract` verifies the generated Meter, cap and binding counts. `render_mixer_preview.py --meter-readout` uses that test fixture for an offline preview.

## Tab exit and page loading

On layout entry (`MixerUi::update`), `inst.setUiFullOpen(!nativeBase())` keeps the ordinary Overlay Instance frame for native root operation. On leaving the tab (`MixerUi::leftTab`, `shell-mpc/overlay/mixer_ui.h:242-251`), `inst.setNativeMixerActive(false)` is set, meters are zeroed, and `inst.setUiFullOpen(false)` is explicitly called to eliminate the Frame-24 exit leak into destination tabs (`d49bca22`).

## Q groups

On the XL Q 1 .. Q 10 follow the ten LEVEL faders; the four-knob banks are [A, B, C, D], [NOISE, F1, F2, MAIN], [BUS 1, BUS 2]. PAN, sends and destinations are touch only.

## C++ owners

`shell-mpc/overlay/mixer_ui.h` (rows, Q banks, meters). In `skin/defs_mixer.json` the strip frames (`panel.skin_picture_frames`), the destination label (`selector.skin_list_cells`) and the two level faders (`fader.skin_level_faders`; `fader.render_strip_ground` draws the four `mixer_strip_*_bg.png` strip grounds with the fader scale) are generated; the pan and send sliders are hand-kept.

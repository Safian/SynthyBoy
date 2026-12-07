# Preset Parity Suite

`scripts/serum-parity.py` compares imported or native SynthyBoy presets against reference WAVs or a local reference runner from a JSON manifest.

## CLI

Build the workstation tools with:

```sh
cmake --preset dev
cmake --build --preset dev --target synthyboy_ref_render synthyboy_serum_import synthyboy_vital_import
```

```sh
python3 scripts/serum-parity.py MANIFEST \
  --out OUT_DIR \
  --importer IMPORTER_BIN \
  --native REF_RENDER_BIN \
  [--vital-importer VITAL_IMPORTER_BIN] \
  [--reference-runner RUNNER_BIN] \
  [--serum-root SERUM_ROOT] \
  [--tier low|medium|high] \
  [--rate 48000]
```

- Use `--importer` for Serum cases and `--vital-importer` for Vital cases. Each receives `--in <preset> --out <dir> --content-dir <dir> --report`. The built-in Vital adapter handles standalone preset files. Supply `--serum-root` when presets depend on external content such as named samples.
- Use an empty output directory for each run. Presets, MIDI, reference WAVs and generated files stay outside the repository.
- A reference runner receives `--preset`, `--out`, `--id`, `--notes`, `--length`, and `--timeout`. It can select the installed plugin and set its transport using `AB_FORMAT`, `AB_SAMPLE_RATE`, `AB_BPM`, and `AB_TRANSPORT_PLAYING`. Document the setup when using a saved WAV.

## Manifest Schema

Top-level JSON object:
- `default_thresholds` (optional): default threshold map merged under each case's `thresholds`.
- `cases`: non-empty list of case objects with distinct `id` values.

Per-case fields:
- `id`: `[a-zA-Z0-9][a-zA-Z0-9_-]*`
- `preset`: path relative to the manifest (`.SerumPreset`, `.vital`, or `.sbpreset`)
- `format` (optional): `"serum"`, `"vital"`, or `"native"` (inferred from extension when omitted)
- `duration`: render length in seconds (`0.1` to `600`)
- `midi` or `notes`: exactly one; `notes` is `"key:vel:start:hold,..."`
- `reference` (optional): reference WAV path relative to the manifest
- `native_overrides` (optional): parameter override string passed as the 6th TSV field to `synthyboy_ref_render`
- `bpm` (optional): constant host tempo. By default the runner uses the initial MIDI tempo or 120 BPM. An explicit BPM must agree with constant-tempo MIDI. Set `allow_tempo_changes` only for note-only replays. In that mode the MIDI tempo map governs note timing while the host stays at one tempo, so the case cannot verify tempo-synced behavior across tempo changes.
- `transport_playing` (optional): passes `--playing` to `synthyboy_ref_render`
- `single_note_probe` / `pitch_check` (optional): enables F0 pitch error estimation (`pitch.error_cents`, `pitch.abs_error_cents`) for single-note cases
- `embedded_midi` (optional): verifies `<stem>.clip-1.mid` matches `midi`
- `ab` (optional): writes `ab.wav` (reference, 1s silence, native)
- `thresholds` (optional): per-case pass/fail limits (`max_spectrum_db`, `max_envelope_db`, `max_envelope_p95_db`, `max_abs_level_delta_db`, `max_relative_rms_percent`, `max_dropout_ratio`, `max_spurious_ratio`, `max_release_envelope_db`, `max_pitch_error_cents`, `max_abs_side_mid_delta_db`, `forbid_lr_swap`). Any failure exits with status `1`. Cases without thresholds report `BASELINE`.

## Import Report

When the importer writes `<stem>.report.json`, `<stem>.json`, or `report.json` in the per-case `presets/` directory (or valid JSON to stdout/log), it is parsed and surfaced as `import_report` in `<out>/<id>/result.json` and `results.json`.

## Measurement workflow

Put the imported case and a hand-authored SynthyBoy preset in the same manifest as separate cases with identical MIDI and reference WAV. Use `format: "native"` for the manual case. For a stage diagnosis, obtain matching renders at the rack input and output, then compare the effect on the same captured input. The oscillator and filter scripts in `scripts/` can analyze isolated oscillator stems and fixed-carrier filter captures.

Use the absolute level delta as well as the normalized spectrum and envelope. Dropout and spurious ratios use 20 ms RMS windows with activity above −50 dBFS and absence below −70 dBFS. Reserve sample-wise residual thresholds for deterministic, phase-aligned probes. A high-tier and low-tier run compare host approximations of the two device profiles. The actual MPC hosts require their own playback checks.

The shared replay is checked against an initialized single-oscillator preset ([m-254](../../docs/measurements/README.md#m-254)), an isolated dry oscillator probe ([m-255](../../docs/measurements/README.md#m-255)), and the two fuller presets from [m-247](../../docs/measurements/README.md#m-247).

Run `python3 scripts/serum-reverb-parity.py CAPTURE_DIR` on the stereo chain-probe WAVs for the plate reverb case. It compares dry and wet gain, note-off decay, stereo width and octave-band transfer ([m-262](../../docs/measurements/README.md#m-262)).

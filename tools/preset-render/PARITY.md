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
  [--serum-root SERUM_ROOT] [--preset-root PRESET_ROOT] \
  [--tier low|medium|high|both] [--cohort calibration|holdout] \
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

Put the imported case and a hand-authored SynthyBoy preset in the same manifest as separate cases with identical MIDI and reference WAV. Use `format: "native"` for the manual case. For a native preset with external content, keep `content/` beside the preset or place the preset in a sibling `presets/` directory. For a stage diagnosis, obtain matching renders at the rack input and output, then compare the effect on the same captured input. The oscillator and filter scripts in `scripts/` can analyze isolated oscillator stems and fixed-carrier filter captures.

Use the absolute level delta as well as the normalized spectrum and envelope. Dropout and spurious ratios use 20 ms RMS windows with activity above −50 dBFS and absence below −70 dBFS. Reserve sample-wise residual thresholds for deterministic, phase-aligned probes. A high-tier and low-tier run compare host approximations of the two device profiles. The actual MPC hosts require their own playback checks.

The shared replay is checked against an initialized single-oscillator preset ([m-254](../../docs/measurements/README.md#m-254)), an isolated dry oscillator probe ([m-255](../../docs/measurements/README.md#m-255)), and the two fuller presets from [m-247](../../docs/measurements/README.md#m-247).

Run `python3 scripts/serum-reverb-parity.py CAPTURE_DIR` on the stereo chain-probe WAVs for the plate reverb case. It compares dry and wet gain, note-off decay, stereo width and octave-band transfer ([m-262](../../docs/measurements/README.md#m-262)).

## Frozen Serum factory experiment

The manifest [serum-factory-holdout.json](serum-factory-holdout.json) names eighteen calibration patches (two measured first, sixteen diagnosed holdouts that became regression cases, `h-bass`, `h-bell`, `h-pad`, `h-lead`, `h-brass`, `h-keys`, `h2-bell` and `h2-pad` among them) and seven holdout patches: `h-pluck` and `h-chord` (the alphabetically last factory preset of their category), `h2-lead` and `h3-bell`, `h3-brass`, `h3-pad`, `h3-keys` (the last preset of Lead, Bell, Brass, Pad and E Piano that no case names yet, drawn with `scripts/serum-manifest-holdout.py --unused`). The Bass category has no fresh holdout. It pins each source by SHA-256. Use the calibration cohort while fitting a parameter law. Run the holdout cohort after freezing the change. A holdout used for further tuning becomes a regression case and calls for a fresh holdout before another claim of generalization.

```sh
python3 scripts/serum-parity.py tools/preset-render/serum-factory-holdout.json \
  --preset-root "$SERUM_ROOT/Presets/Factory" --serum-root "$SERUM_ROOT" \
  --native build-dev/tools/preset-render/synthyboy_ref_render \
  --importer build-dev/tools/serum-import/synthyboy_serum_import \
  --reference-runner "$SERUM_REFERENCE_RUNNER" --tier both --out "$OUT"
```

Set `SERUM_ROOT` to the installed Serum 2 content directory, `SERUM_REFERENCE_RUNNER` to a local runner for the installed licensed instrument and `OUT` to an empty directory. Use `--cohort calibration` or `--cohort holdout` for one subset. The default runs both. `--preset-root` affects only preset paths. MIDI and reference WAVs stay relative to the manifest. Each take uses one source capture for both native tiers. The factory threshold flags every 20 ms window where the reference is above −50 dBFS and SynthyBoy is below −70 dBFS. This continuity gate is evaluated separately for each take. The `fidelity_targets_db` object sets engineering acceptance targets of 1 dB for normalized spectrum error, 1 dB for normalized envelope error, 1 dB for absolute level error and 2 dB for absolute side/mid-width error. These are project targets, without a claim about a perceptual threshold. For each preset and tier, all four empirical 90th-percentile errors over the matched takes must meet the targets. The CLI reports `CONTINUITY` and `FIDELITY` separately and exits with status 1 when either gate fails. `scores.dropout_windows` separates windows overlapping a held note from gaps and release tails.

For an experiment, set top-level `repeats` (2–32) and give every case a `cohort` (`calibration` or `holdout`) and a `phase` measurement policy:

- `fixed` compares the recorded waveform and a stereo-aligned waveform using a single lag bounded to ±5 ms. Positive lag means native audio arrives later. `max_aligned_rms_percent` gates that residual. Independent launches must produce identical PCM on each side.
- `stochastic` measures each engine's level, band spectrum, 50 ms envelope and side/mid ratio. Sample-wise gates require fixed phase. This policy also suits complete factory patches whose phase behavior has not been isolated.
- Optional top-level `lead_ins` supplies a common preroll duration and one note script per stochastic take. The factory experiment uses silence, one detached note and overlapping notes to exercise voice and random-generator history. The main note script is shifted equally on both engines. Scores exclude the preroll. A release feeding into the scored phrase remains part of that particular history. The three histories describe observed variability, not a population confidence interval.
- Instead of a runner, each experiment case may specify `references`, a list of separate full-length WAV paths in take order, including its preroll. Record the same notes, sample rate, tempo, transport and controller state. One stored WAV cannot substitute for independent takes.

`ensemble.json` contains the manifest and executable hashes, the number of distinct scored PCM captures for each engine, per-case median errors and the median of those case scores per cohort and tier. Repeated identical PCM counts as one distinct capture. Each engine has a minimum, median and maximum by feature across takes. Envelope arrays follow the scored phrase in 50 ms steps. Spectrum arrays use mean stereo STFT power in bands starting at 0, 125, 250, 450, 750, 1200, 1850, 2850, 4500, 7200 and 11700 Hz, stopping at Nyquist. Each case is imported once into `imports/<id>/`, so both tiers and all takes use identical content. Per-take audio and scores live in `<tier>/take-<n>/<id>/`. The output WAVs retain their preroll.

The factory phrase covers velocity changes, simultaneous notes, legato, gaps and release. The archived Serum 2.1.5 note-list runner renders at 48 kHz and does not expose host transport or controller ramps. The experiment uses its default conditions. Use the separate [performance probe](performance_probe.cpp) for macro 1, modulation wheel, channel aftertouch, pitch bend, sustain and legato gestures against the installed VST3. MPE, tempo changes and a running transport need their own matched host captures. Physical Key 61/XL CPU use and audio-device dropouts require measurements on those hosts.

The held-out factory ensemble, fixed-phase control and release-tail diagnosis are recorded in [m-269](../../docs/measurements/README.md#m-269).

### Factory survey

[serum-factory-survey.json](serum-factory-survey.json) is a measurement-only draw of 40 factory presets that no case of the frozen manifest names (cohort `survey`). `scripts/serum-manifest-survey.py` writes it without a random seed: every m/n-th preset in the alphabetical order of each category, the count per category proportional to its size and at least one per category (`--check` verifies the file against the draw). It answers two questions over the whole factory set: how the errors of the unmodified import are distributed, and which source features the importer does not map. Nothing is tuned on it; a survey case that is diagnosed becomes a calibration case and the survey is drawn again.

```sh
scripts/serum-cohort-run.sh survey "$OUT" --tier high --manifest tools/preset-render/serum-factory-survey.json
python3 scripts/serum-fxoff-cases.py "$OUT/fxoff" --ids ID,ID,... --manifest tools/preset-render/serum-factory-survey.json
python3 scripts/serum-feature-census.py --serum-root "$SERUM_ROOT" --importer build-dev/tools/serum-import/synthyboy_serum_import --out "$OUT/census.json"
python3 scripts/serum-survey-report.py "$OUT/survey" --fxoff "$OUT/fxoff" --census "$OUT/census.json" --report REPORT.md
```

The report holds the score table (FX on, three takes, and the FX-off take 1 spectrum so that a rack-only failure is visible), the share of cases within the gate, within 2 dB and within 4 dB, the census of every feature value over all source presets with the values the importer reports as unmapped (`--report-unmapped`), and the rank correlation between the number of unmapped values and the spectrum error.


### Comparing individual rack stages

Capture the stereo output immediately before and after the effect in the source instrument, using identical MIDI, phase history and master level. Replay the first WAV through the matching enabled pool slot. For a modulated parameter held at a fixed value during capture, pass its effective source-coordinate value explicitly. Compare the output WAV with the source after the slot. Free-running modulation requires a separate performance render.

```sh
synthyboy_fx_replay ladder.sbpreset 5 before-delay.wav native-delay.wav --bpm 120 delay.mix=32.84
```

Slot numbers follow the imported pool (1–16). The input is a stereo PCM or float WAV at the capture sample rate. The output is a new float WAV. The tool compensates for the imported master gain on entry and restores it on exit. Convolution requires content loading and is outside this isolated algorithmic-FX replay.

## First note after load (agent recommendation)

The source capture is quieter at the start of the first note after the plug-in loads: -0.33 / -0.13 / -0.04 / 0 dB at a note start of 0.1 / 0.2 / 0.3 / 0.5 s (time constant about 0.1 s), also with every FX unit off, and not at later notes (m-333). The native render has no such ramp (m-337). It is not modelled: it is a property of the reference capture, not of a preset parameter, and at most 0.33 dB on the first note of a case. Where a level has to be compared to better than 0.3 dB, start the first note at 0.5 s or later (a `lead_in` history note works too); the frozen cohort keeps its note starts.

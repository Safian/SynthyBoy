# Capture a Serum preset as a SynthyBoy instrument

Use this optional workstation tool when capturing the sound of one patch is more important than retaining its editable synth parameters. It needs a local Serum installation, its source assets, the compatible reference runner used by `scripts/serum-parity.py`, and the native packer. Playback needs only SynthyBoy and the generated content.

```sh
cmake -S . -B build-dev -DSYNTHYBOY_BUILD_TESTS=ON
cmake --build build-dev --target synthyboy_capture_pack
python3 scripts/serum-capture.py "/path/to/Patch.SerumPreset" \
    --reference-runner /path/to/synthyboy_serum_reference \
    --packer build-dev/tools/serum-import/synthyboy_capture_pack \
    --out /tmp/patch-capture --keys 48,52,55,60,64,67,72 \
    --velocities 32,80,120 --hold 2 --tail 3
```

The new output directory contains `capture.sbpreset` and `content/instruments/<hash>/` with its SFZ and stereo WAV files. Copy the hash-named directory into `content/instruments/` in SynthyBoy's user data directory, then open `capture.sbpreset`. For offline playback, use the output directory directly as the preset renderer's `--user-dir`. An interrupted capture can be rerun using the same output path. Each successfully published package needs its own output path.

Each note and velocity is recorded once at 48 kHz with the source patch's filters, stereo image and FX. Keys between roots transpose the nearest recording. The playable range runs from the first to the last specified key. Velocity layers cover 1–127; midpoint ties choose the lower layer. Choose one root per semitone and more velocities for closer matching. `--bpm` sets the reference tempo (default 120), and `--playing` requests a running host transport for tempo-synchronised material. For these controls, use a runner that implements `AB_BPM` and `AB_TRANSPORT_PLAYING`. Older fixed-tempo runners can ignore both settings. The engine allows 24 million decoded frames per instrument, equivalent to 500 seconds of stereo capture at this rate.

Note-off triggers the recorded tail at the actual key release. Its timbre corresponds to a note held for `--hold` seconds. Longer sustained notes reach the end of their held sample. Transposition changes playback speed, and the engine's release window is at most 10 seconds. Choose a long enough hold and tail for the music. Each key/layer repeats a single captured performance, so variation, legato, shared nonlinear chord effects, responsive macros, MPE and changing transport require the original synth or editable parameter import. Distribute captured audio only under the applicable source-content terms.

## Library-wide import coverage map

To scan a directory of `.SerumPreset` files with `synthyboy_serum_import` and summarize active signal-path gaps (`coverage.json` and `coverage.md`), run:

```sh
python3 scripts/serum-import-coverage.py "/path/to/Presets/Factory" \
    --importer build-dev/tools/serum-import/synthyboy_serum_import \
    --serum-root "/path/to/Serum 2 Presets" \
    --out /path/to/coverage-out --jobs 4
```

The script is resumable (presets already imported in `--out` are skipped on re-run) and reports library-wide and per-category gap counts over the active signal path (`impact == "signal"`).


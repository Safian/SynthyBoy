# Sine Fold Sweep — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Digital/sine_fold_sweep/scripts/generate.py --out /tmp/sine_fold_sweep.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/sine_fold_sweep.flac
```

Regenerate the `Digital` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Digital
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

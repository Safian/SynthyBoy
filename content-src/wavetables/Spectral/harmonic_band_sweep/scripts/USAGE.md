# Harmonic Band Sweep — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Spectral/harmonic_band_sweep/scripts/generate.py --out /tmp/harmonic_band_sweep.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/harmonic_band_sweep.flac
```

Regenerate the `Spectral` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Spectral
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

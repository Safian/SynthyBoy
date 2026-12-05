# Tract Length Sweep — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Vocal/tract_length_sweep/scripts/generate.py --out /tmp/tract_length_sweep.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/tract_length_sweep.flac
```

Regenerate the `Vocal` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Vocal
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

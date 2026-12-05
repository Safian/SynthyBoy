# Bore Odd To Even — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Spectral/bore_odd_to_even/scripts/generate.py --out /tmp/bore_odd_to_even.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/bore_odd_to_even.flac
```

Regenerate the `Spectral` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Spectral
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

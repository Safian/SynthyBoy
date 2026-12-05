# Bit Reduced Sine — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Digital/bit_reduced_sine/scripts/generate.py --out /tmp/bit_reduced_sine.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/bit_reduced_sine.flac
```

Regenerate the `Digital` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Digital
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

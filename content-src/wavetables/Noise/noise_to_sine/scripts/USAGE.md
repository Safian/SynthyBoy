# Noise To Sine — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Noise/noise_to_sine/scripts/generate.py --out /tmp/noise_to_sine.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/noise_to_sine.flac
```

Regenerate the `Noise` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Noise
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

# Frozen Noise Variations — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Noise/frozen_noise_variations/scripts/generate.py --out /tmp/frozen_noise_variations.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/frozen_noise_variations.flac
```

Regenerate the `Noise` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Noise
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

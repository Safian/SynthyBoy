# Sine Shape Walk — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Analog/sine_shape_walk/scripts/generate.py --out /tmp/sine_shape_walk.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/sine_shape_walk.flac
```

Regenerate the `Analog` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Analog
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

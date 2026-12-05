# Triangle Skew — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Analog/triangle_skew/scripts/generate.py --out /tmp/triangle_skew.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/triangle_skew.flac
```

Regenerate the `Analog` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Analog
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

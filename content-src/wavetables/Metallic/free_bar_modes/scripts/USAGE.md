# Free Bar Modes — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Metallic/free_bar_modes/scripts/generate.py --out /tmp/free_bar_modes.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/free_bar_modes.flac
```

Regenerate the `Metallic` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Metallic
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

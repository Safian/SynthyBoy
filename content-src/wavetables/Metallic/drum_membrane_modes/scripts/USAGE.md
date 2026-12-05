# Drum Membrane Modes — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Metallic/drum_membrane_modes/scripts/generate.py --out /tmp/drum_membrane_modes.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/drum_membrane_modes.flac
```

Regenerate the `Metallic` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Metallic
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

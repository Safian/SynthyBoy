# Bell Pitch Walk — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Metallic/bell_pitch_walk/scripts/generate.py --out /tmp/bell_pitch_walk.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/bell_pitch_walk.flac
```

Regenerate the `Metallic` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Metallic
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

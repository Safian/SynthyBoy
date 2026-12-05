# FM Feedback Saw — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Digital/fm_feedback_saw/scripts/generate.py --out /tmp/fm_feedback_saw.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/fm_feedback_saw.flac
```

Regenerate the `Digital` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Digital
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

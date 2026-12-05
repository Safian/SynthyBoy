# Phase Distortion Knee — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Digital/pd_knee/scripts/generate.py --out /tmp/pd_knee.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/pd_knee.flac
```

Regenerate the `Digital` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Digital
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

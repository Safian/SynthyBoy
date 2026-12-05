# Whisper To Voiced — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Vocal/whisper_to_voiced/scripts/generate.py --out /tmp/whisper_to_voiced.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/whisper_to_voiced.flac
```

Regenerate the `Vocal` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Vocal
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

# Cymbal Cloud — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Metallic/cymbal_cloud/scripts/generate.py --out /tmp/cymbal_cloud.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/cymbal_cloud.flac
```

Regenerate the `Metallic` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Metallic
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

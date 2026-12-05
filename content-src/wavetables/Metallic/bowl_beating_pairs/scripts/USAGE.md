# Bowl Beating Pairs — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Metallic/bowl_beating_pairs/scripts/generate.py --out /tmp/bowl_beating_pairs.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/bowl_beating_pairs.flac
```

Regenerate the `Metallic` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Metallic
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

# Glass Harmonica — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Spectral/additive_glass_harmonica/scripts/generate.py --out /tmp/additive_glass_harmonica.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/additive_glass_harmonica.flac
```

Regenerate the `Spectral` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Spectral
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

# Usage

Requires Python 3 and NumPy. From this wavetable folder, render an individual 16-bit mono FLAC to a file of your choice.

```sh
python3 scripts/generate.py --out /tmp/additive_glass_harmonica.flac
```

Change [recipe.json](../recipe.json) to adjust the scan. The command above writes a preview file. From the repository root, update the shipped category and pack manifest with `python3 scripts/gen-content-pack.py --only Spectral`.

See the [wavetable notes](../KNOWLEDGE.md) for what the scan changes.

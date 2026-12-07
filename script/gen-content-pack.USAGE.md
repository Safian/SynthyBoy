# Factory samples usage

[Sample synthesis source](src/factory_samples.py) · [Pack generator](gen-content-pack.py) · [Method and lessons](gen-content-pack.KNOWLEDGE.md)

Run from the repository root with Python 3 and NumPy. Edit the synthesis functions and the `SAMPLES`, `INSTRUMENTS` or `IMPULSES` lists in the sample synthesis source. The pack generator writes the audio, SFZ maps and manifest together.

Render to a scratch directory to inspect changes before updating the tracked pack.

```sh
render_dir=$(mktemp -d)
python3 script/gen-content-pack.py --out-root "$render_dir/content" --addons-root "$render_dir/addons"
python3 tools/contentpack/contentpack.py verify --dir "$render_dir/content/factory-samples"
```

The generator also renders the wavetable and add-on packs into those scratch paths. For a samples-only update, take the generated `factory-samples/` directory, including its manifest, into `content/`. Review the diff and update any presets that reference changed assets. If preset files change, follow the [preset update steps](../scripts/gen-xpl-presets.USAGE.md).

To compare the tracked packs with a fresh render without writing files, run `python3 script/gen-content-pack.py --check`.

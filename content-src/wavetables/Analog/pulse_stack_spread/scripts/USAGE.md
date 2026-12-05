# Pulse Stack Spread — Usage

Render this wavetable alone to a 16-bit mono FLAC (from the repository root):

```sh
python3 content-src/wavetables/Analog/pulse_stack_spread/scripts/generate.py --out /tmp/pulse_stack_spread.flac
```

Or from inside this wavetable folder:

```sh
python3 scripts/generate.py --out /tmp/pulse_stack_spread.flac
```

Regenerate the `Analog` factory pack and manifest:

```sh
python3 scripts/gen-content-pack.py --only Analog
```

Validate all recipes:

```sh
python3 scripts/wavetable-lab.py check
```

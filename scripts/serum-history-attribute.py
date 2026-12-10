#!/usr/bin/env python3
# SynthyBoy - which carried state makes the native note history differ from the reference history.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Attribute the native-minus-reference history floor of scripts/serum-floor.py history to a carried state.

Usage: scripts/serum-history-attribute.py COHORT_DIR --manifest FILE --native BIN --importer BIN --serum-root DIR --preset-root DIR
           --out DIR (--cases LIST | --history FILE [--min DB] [--worst N]) [--tier T] [--json FILE]
  Per case the three takes are rendered natively again with one carried state switched off through existing parameters (the 6th field of
  the render manifest, no engine change) and the take-vs-take p90 of the four measures is computed as for `serum-floor.py history`:
    base           nothing switched off (equals the history floor)
    no_lead_in     the lead-in notes dropped, the length kept (history removed altogether)
    fx_off         chorus, delay, reverb, hyperdim, flanger, phaser off (effect tails and modulator state)
    lfo_retrigger  LFO 1..10 and Random LFO 1..4 set to Retrigger (free-running phase and random stream)
    rand_phase_off Osc 1..3 random phase 0 (the unison and start-phase draw)
    dynamics_off   compressor slots off (envelope follower state)
    fx_all_off     every effect slot off
    gran_random_off Osc 1..3 granular randomisation 0 (grain random stream)
    noise_off      noise oscillator off (noise generator or sample start)
    polyphony_32   master polyphony 32 (no voice stealing)
    unison_single  Osc 1..3 unison voices 1 (the unison start phases as such)
    all_off        fx_off + lfo_retrigger + rand_phase_off + gran_random_off
  The dominant state of a case is the switch with the largest reduction of the native floor on the measure with the largest
  native-minus-reference difference, when that reduction is at least half of the difference (else "unattributed"); the evidence is that reduction. A switch changes the sound, so only the reduction of the floor counts.
  scripts/serum-history-attribute.py --table-from JSON... prints the table of earlier --json files again (no render).
  --history is the --json file of `serum-floor.py history`: the cases with a difference above --min (default 0.5 dB) on any measure plus
  the --worst (default 10) by the largest difference. LIST is a comma list of case ids or @FILE.
"""
import argparse
import importlib.util
import json
import statistics
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def load_floor():
    spec = importlib.util.spec_from_file_location("serum_floor", ROOT / "scripts" / "serum-floor.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


FLOOR = load_floor()
MEASURES = FLOOR.MEASURES

# kFxInstanceTypes of core/src/param_table.cpp that carry state between notes (delay line, reverb tank, modulation phase, convolution tail)
TAIL_FX_TYPES = {1: "Chorus", 3: "Delay", 7: "Flanger", 8: "Phaser", 9: "Reverb", 10: "Hyper/Dimension", 13: "Convolve"}
SWITCHES = {
    "base": [],
    "no_lead_in": [],
    "fx_off": None,   # per preset: the slots of a tail type, see fx_off_overrides
    "dynamics_off": None,   # per preset: the compressor slots (envelope follower state)
    "fx_all_off": None,   # per preset: every effect slot
    "lfo_retrigger": [f"lfo{n}.sync_type=0" for n in range(1, 11)] + [f"rlfo{n}.sync_type=0" for n in range(1, 5)],
    "rand_phase_off": [f"osc{n}.random_phase=0" for n in range(1, 4)],
    "unison_single": [f"osc{n}.unison.voices=1" for n in range(1, 4)],
    "gran_random_off": [f"osc{n}.gran.rand_{k}=0" for n in range(1, 4)
                        for k in ("dir", "length", "level", "offset", "pan", "pitch", "skew", "warp", "window")],
    "noise_off": ["noise.on=0"],
    "polyphony_32": ["master.polyphony=32"],
    "all_off": None,   # fx_off + lfo_retrigger + rand_phase_off, see switches_for
}


def fx_off_overrides(sbpreset, types):
    """Overrides that switch off every effect slot of the imported preset whose type is in TYPES (None: every type)."""
    params = json.loads(Path(sbpreset).read_text())["state"]["params"]
    return [f"{key[:-5]}.on=0" for key, value in sorted(params.items())
            if key.startswith("fxi") and key.endswith(".type") and int(value) != 0 and (types is None or int(value) in types)
            and params.get(f"{key[:-5]}.on")]


def switches_for(sbpreset):
    table = dict(SWITCHES, fx_off=fx_off_overrides(sbpreset, TAIL_FX_TYPES), dynamics_off=fx_off_overrides(sbpreset, {2}),
                 fx_all_off=fx_off_overrides(sbpreset, None))
    table["all_off"] = table["fx_off"] + table["lfo_retrigger"] + table["rand_phase_off"] + table["gran_random_off"]
    return table


def select_cases(history, minimum, worst):
    """Cases above minimum on any measure, plus the worst N by the largest difference."""
    largest = {c: max(r[m]["difference"] for m in MEASURES) for c, r in history.items()}
    over = {c for c, v in largest.items() if v > minimum}
    top = set(sorted(largest, key=largest.get, reverse=True)[:worst])
    return sorted(over | top, key=lambda c: -largest[c])


def dominant(history_row, floors):
    """(measure, switch, reduction) of the switch that reduces the native floor most on the measure with the largest difference."""
    measure = max(MEASURES, key=lambda m: history_row[m]["difference"])
    candidates = {s: floors["base"][measure] - f[measure] for s, f in floors.items() if s not in ("base", "no_lead_in", "all_off")}
    top = max(candidates.values())
    best = next(s for s, v in candidates.items() if v >= top - 0.05)   # the first of the switches within 0.05 dB of the best (the specific one before fx_all_off)
    if candidates[best] < 0.5 * history_row[measure]["difference"]:   # no switch removes at least half of the difference
        best = "unattributed"
    return measure, best, candidates.get(best, max(candidates.values()))


def split_lead_in(result):
    preroll = result.get("preroll_frames", 0)
    return preroll, [n for n in result.get("render_notes", result["notes"]) if n[2] >= preroll]


def render_switch(args, case, sbpreset, import_root, switch, overrides, takes, out_dir):
    """Render every take of the case with the switch; return {take: wav path}."""
    wavs = {}
    for take, case_dir in takes:
        result = FLOOR.read_result(case_dir)
        if switch == "no_lead_in":
            spec_result = dict(result, render_notes=split_lead_in(result)[1])
        else:
            spec_result = result
        wav = out_dir / f"{case}.{switch}.take-{take}.wav"
        try:
            FLOOR.render_take(args.native, args.tier, import_root, sbpreset, case, spec_result, wav, overrides)
        except subprocess.CalledProcessError as error:
            raise RuntimeError(f"{case} {switch} take {take}: renderer exit {error.returncode}") from error
        wavs[take] = wav
    return wavs


def floor_of(cohort, tier, case, wavs):
    def loader(take, case_dir, _case):
        result = FLOOR.read_result(case_dir)
        preroll = result.get("preroll_frames", 0)
        signal = FLOOR.PARITY.wav(wavs[take], result["sample_rate"], result["frames"] + preroll)[preroll:]
        return signal, result["notes"], result["sample_rate"]
    row = FLOOR.reference_floor(cohort, tier, [case], loader)[case]
    return {m: row[m]["p90"] for m in MEASURES}


def run(args):
    cohort, out = Path(args.cohort_dir), Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    presets = FLOOR.manifest_presets(args.manifest)
    history = json.loads(Path(args.history).read_text()) if args.history else None
    if args.cases:
        cases = FLOOR.case_list(cohort, args.tier, args.cases)
    else:
        cases = select_cases(history, args.min, args.worst)
    table = {}
    for case in cases:
        takes = FLOOR.take_dirs(cohort, args.tier, case)
        import_root = out / "imports" / case
        sbpreset = FLOOR.import_case(args.importer, args.serum_root, Path(args.preset_root) / presets[case], import_root)
        work = out / "renders"
        work.mkdir(exist_ok=True)
        floors = {}
        switches = switches_for(sbpreset)
        for switch in SWITCHES:
            if switch not in ("base", "no_lead_in") and not switches[switch]:   # nothing to switch off in this preset: same as base
                floors[switch] = floors["base"]
                continue
            wavs = render_switch(args, case, sbpreset, import_root, switch, switches[switch], takes, work)
            floors[switch] = floor_of(cohort, args.tier, case, wavs)
            for wav in wavs.values():
                wav.unlink()
        reference = FLOOR.reference_floor(cohort, args.tier, [case])[case]
        row = {"reference": {m: reference[m]["p90"] for m in MEASURES}, "floors": floors}
        if history and case in history:
            row["difference"] = {m: history[case][m]["difference"] for m in MEASURES}
            row["dominant"] = dict(zip(("measure", "switch", "reduction"), dominant(history[case], floors)))
        table[case] = row
        FLOOR.shutil.rmtree(import_root / "content", ignore_errors=True)
        print(f"{case}: " + (f"{row['dominant']['switch']} {row['dominant']['reduction']:+.2f} dB on {row['dominant']['measure']}"
                              if "dominant" in row else "done"))
    if args.json:
        Path(args.json).write_text(json.dumps(table, indent=2) + "\n")
    print_table(table)
    return 0


def print_table(table):
    names = list(SWITCHES)
    print("| case | measure | difference | reference floor | " + " | ".join(f"native {s}" for s in names) + " | dominant state | reduction |")
    print("|---|---|---|---|" + "---|" * (len(names) + 2))
    for case, row in table.items():
        dom = row.get("dominant")
        measure = dom["measure"] if dom else "spectrum"
        print(f"| {case} | {measure} | {row['difference'][measure]:+.2f} | {row['reference'][measure]:.2f} | " if "difference" in row
              else f"| {case} | {measure} | - | {row['reference'][measure]:.2f} | ", end="")
        print(" | ".join(f"{row['floors'][s][measure]:.2f}" for s in names) + " | " +
              (f"{dom['switch']} | {dom['reduction']:.2f}" if dom else "- | -") + " |")


def reprint(files):
    """Print the table of earlier --json results again, with the dominant state derived from the stored floors."""
    table = {}
    for name in files:
        table.update(json.loads(Path(name).read_text()))
    for row in table.values():
        if "difference" in row:
            history_row = {m: {"difference": row["difference"][m]} for m in MEASURES}
            row["dominant"] = dict(zip(("measure", "switch", "reduction"), dominant(history_row, row["floors"])))
    print_table(table)
    return 0


def main():
    if len(sys.argv) > 2 and sys.argv[1] == "--table-from":
        sys.exit(reprint(sys.argv[2:]))
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("cohort_dir")
    for name in ("manifest", "native", "importer", "serum-root", "preset-root", "out"):
        parser.add_argument(f"--{name}", required=True)
    parser.add_argument("--cases")
    parser.add_argument("--history")
    parser.add_argument("--min", type=float, default=0.5)
    parser.add_argument("--worst", type=int, default=10)
    parser.add_argument("--tier", default="high")
    parser.add_argument("--json")
    args = parser.parse_args()
    if not args.cases and not args.history:
        parser.error("give --cases or --history")
    sys.exit(run(args))


if __name__ == "__main__":
    main()

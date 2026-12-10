#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Score isolated variants of one manifest case (FX off, voice path) against the reference instrument.

Usage: scripts/serum-variants.py CASE OUT_DIR [--cache DIR] [--tier high|low] [--fx-on] [--notes NOTES] [--lead-in SCRIPT] [--duration SEC]
                                 [--manifest FILE] NAME=OP[;OP...] ...
  CASE is a manifest id; every VARIANT is NAME=OPS (OPS may be empty = the plain FX-off case). OPS, separated by `;`:
    only:osc0|osc1|osc2|noise|sub   keep one source, disable the others
    off:osc0|osc1|osc2|noise|sub    disable one source
    nofilter0 | nofilter1           disable a voice filter
    nomod                           bypass every modulation slot
    keep:0,3  |  drop:1,2           keep only / bypass these mod slots
    keepdest:TYPE.PARAM[,..]        bypass every mod slot except those whose destination is TYPE.PARAM (e.g. Oscillator.kParamVolume,Oscillator.kParamPan)
    set:MODULE.PARAM=JSON           plain parameter of a top-level module (MODULE/SUB.PARAM for a sub block, e.g. Oscillator0/WTOsc0.kParamTablePos)
    key:MODULE.KEY=JSON             key of the module itself, not of its plain parameters (a mod slot: key:ModSlot12.source=[9,0], key:ModSlot12.destModuleParamID=6)
    table:N=REL                     play the table Tables/REL on oscillator N (relativePathToWT and numFrames)
    embed:N=WAV                     embed the samples of the WAV file (any path) as the table of oscillator N (embeddedWTData, no file lookup)
    unison:N                        kParamUnison = N on every oscillator that has a unison count
    sfz:N=I,J,..                    keep only the regions I, J, .. (0 based, in file order) of the embedded SFZ of the multisample oscillator N
  --reference WAV scores every variant against that one reference capture instead (a native-only sweep).
  Every variant preset is rendered by the reference runner; the capture is cached by the SHA-256 of the variant preset in --cache, so
  a repeated call costs only the native side. Output per variant: level / spectrum / envelope / side-mid (native minus reference),
  results and renders stay in OUT_DIR/run/<name> (reference.wav, native.wav, result.json). Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER
  and built tools in build-dev (the importer and ref_render). Exit 0 / 1.
"""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
from serum_preset_tool import apply_modifications, ensure_plain, load_preset, save_preset  # noqa: E402
import importlib.util

_spec = importlib.util.spec_from_file_location("serum_table_list", Path(__file__).resolve().parent / "serum-table-list.py")
_tl = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_tl)
table_info = _tl.info

SRC = {"osc0": 0, "osc1": 1, "osc2": 2, "noise": 3, "sub": 4}


def apply_ops(data, ops):
    for op in [o for o in ops.split(";") if o]:
        kind, _, arg = op.partition(":")
        if kind == "only":
            data = apply_modifications(data, only_source=arg)
        elif kind == "off":
            ensure_plain(data[f"Oscillator{SRC[arg]}"])["kParamEnable"] = 0.0
        elif kind == "nofilter0":
            data = apply_modifications(data, disable_filter1=True)
        elif kind == "nofilter1":
            data = apply_modifications(data, disable_filter2=True)
        elif kind == "nomod":
            data = apply_modifications(data, disable_mod=True)
        elif kind in ("keep", "drop"):
            nums = {int(x) for x in arg.split(",") if x}
            for k in range(64):
                ms = data.get(f"ModSlot{k}")
                if isinstance(ms, dict) and ((k not in nums) if kind == "keep" else (k in nums)):
                    ensure_plain(ms)["kParamBypass"] = 1.0
        elif kind == "keepdest":
            wanted = {x for x in arg.split(",") if x}
            for k in range(64):
                ms = data.get(f"ModSlot{k}")
                if isinstance(ms, dict) and f"{ms.get('destModuleTypeString')}.{ms.get('destModuleParamName')}" not in wanted:
                    ensure_plain(ms)["kParamBypass"] = 1.0
        elif kind == "set":
            path, _, val = arg.partition("=")
            mod, _, name = path.rpartition(".")
            top, _, sub = mod.partition("/")
            block = data[top][sub] if sub else data[top]
            ensure_plain(block)[name] = json.loads(val)
        elif kind == "key":
            path, _, val = arg.partition("=")
            mod, _, name = path.rpartition(".")
            data[mod][name] = json.loads(val)
        elif kind == "table":
            osc, _, rel = arg.partition("=")
            wt = data[f"Oscillator{osc}"][f"WTOsc{osc}"]
            frame, count, _ = table_info(Path(os.environ["SERUM_ROOT"]) / "Tables" / rel)
            wt.pop("embeddedWTData", None)
            wt["relativePathToWT"] = rel
            wt["numFrames"] = count * frame
        elif kind == "embed":
            osc, _, wav = arg.partition("=")
            from scipy.io import wavfile
            _, samples = wavfile.read(wav)
            wt = data[f"Oscillator{osc}"][f"WTOsc{osc}"]
            wt.pop("relativePathToWT", None)
            wt["embeddedWTData"] = [float(v) for v in samples]
            wt["numFrames"] = len(samples)
            wt["numChannels"] = 1
        elif kind == "sfz":
            osc, _, idx = arg.partition("=")
            block = data[f"Oscillator{osc}"][f"MultiSampleOsc{osc}"]
            lines = block["embedded_sfz"].split("\n")
            keep = {int(v) for v in idx.split(",") if v}
            regions = [i for i, ln in enumerate(lines) if ln.startswith("<region>")]
            drop = {ln for k, ln in enumerate(regions) if k not in keep}
            block["embedded_sfz"] = "\n".join(ln for i, ln in enumerate(lines) if i not in drop)
        elif kind == "unison":
            for i in range(5):
                pp = data.get(f"Oscillator{i}", {}).get("plainParams")
                if isinstance(pp, dict) and "kParamUnison" in pp:
                    pp["kParamUnison"] = float(arg)
        else:
            raise SystemExit(f"unknown op {op}")
    return data


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("case")
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("variants", nargs="+")
    ap.add_argument("--cache", type=Path)
    ap.add_argument("--tier", default="high", choices=["high", "low"])
    ap.add_argument("--fx-on", action="store_true")
    ap.add_argument("--notes")
    ap.add_argument("--duration", type=float)
    ap.add_argument("--lead-in", help="note script played before the case notes (the notes shift by 3 s and the duration grows by 3 s), e.g. 48:48:0.05:0.1")
    ap.add_argument("--reference", type=Path, help="score every variant against this one WAV (the reference runner is not started)")
    ap.add_argument("--manifest", type=Path, default=REPO / "tools/preset-render/serum-factory-holdout.json")
    ap.add_argument("--importer", type=Path, default=REPO / "build-dev/tools/serum-import/synthyboy_serum_import")
    ap.add_argument("--native", type=Path, default=REPO / "build-dev/tools/preset-render/synthyboy_ref_render")
    a = ap.parse_args()
    root = os.environ.get("SERUM_ROOT")
    runner = os.environ.get("SERUM_REFERENCE_RUNNER")
    if not root or not runner:
        print("set SERUM_ROOT and SERUM_REFERENCE_RUNNER", file=sys.stderr)
        return 1
    case = next((c for c in json.loads(a.manifest.read_text())["cases"] if c["id"] == a.case), None)
    if case is None:
        print(f"unknown case {a.case}", file=sys.stderr)
        return 1
    if a.lead_in is not None:
        shifted = ",".join(f"{k}:{v}:{float(s) + 3:.6g}:{l}" for k, v, s, l in (item.split(":") for item in (a.notes or case["notes"]).split(",")))
        a.notes = (a.lead_in + "," if a.lead_in else "") + shifted
        a.duration = (a.duration or case["duration"]) + 3
    out = a.out_dir
    if out.exists():
        shutil.rmtree(out)
    (out / "presets").mkdir(parents=True)
    prefix, fmt, raw = load_preset(Path(root) / "Presets/Factory" / case["preset"])
    cases, hashes = [], {}
    for v in a.variants:
        name, _, ops = v.partition("=")
        data = apply_ops(apply_modifications(raw, disable_fx=not a.fx_on), ops)
        dst = out / "presets" / f"{name}.SerumPreset"
        save_preset(dst, prefix, fmt, data)
        sha = hashlib.sha256(dst.read_bytes() + f"|{a.notes or case['notes']}|{a.duration or case['duration']}".encode()).hexdigest()[:20]
        hashes[name] = sha
        c = {"id": name, "preset": str(dst.relative_to(out)), "notes": a.notes or case["notes"], "duration": a.duration or case["duration"],
             "phase": case["phase"], "cohort": "calibration"}
        if a.reference:
            c["reference"] = str(a.reference.resolve())
        elif a.cache and (a.cache / f"{sha}.wav").exists():
            c["reference"] = str((a.cache / f"{sha}.wav").resolve())
        cases.append(c)
    mpath = out / "manifest.json"
    mpath.write_text(json.dumps({"default_thresholds": {}, "cases": cases}, indent=2) + "\n")
    rdir = out / "run"
    subprocess.run(["python3", str(REPO / "scripts/serum-parity.py"), str(mpath), "--tier", a.tier, "--out", str(rdir), "--importer", str(a.importer),
                    "--native", str(a.native), "--preset-root", str(out), "--serum-root", root, "--reference-runner", runner],
                   check=False, stdout=subprocess.DEVNULL)  # exit 1 only means a case failed the (empty) gate; the scores are read below
    for c in cases:
        link = rdir / c["id"] / "reference.wav"
        if "reference" in c and not link.exists():
            link.symlink_to(c["reference"])
    if a.cache and not a.reference:
        a.cache.mkdir(parents=True, exist_ok=True)
        for c in cases:
            if "reference" not in c:
                shutil.copy2(rdir / c["id"] / "reference.wav", a.cache / f"{hashes[c['id']]}.wav")
    for row in json.loads((rdir / "results.json").read_text()):
        s = row["scores"]
        sm = s.get("stereo", {}).get("side_mid_delta_db", 0.0)
        print(f"  {row['id']:<22s} lvl={s['level_delta_db']:+6.2f}  spec={s['spectrum_db']:6.2f}  env={s['envelope_db']:5.2f}  sm={sm:+6.2f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

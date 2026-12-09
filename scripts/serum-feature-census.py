#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Static feature census over the source presets, joined with the values the importer reports as unmapped.

Usage: scripts/serum-feature-census.py --serum-root DIR [--importer BIN] [--work DIR] [--out FILE.json] [--report FILE.md] [--jobs N] [--limit N]
  Reads every `*.SerumPreset` under DIR/Presets with scripts/serum_preset_tool.py (load_preset, the repository's one preset reader) and counts, per
  feature family, each value and the number of presets that use it. A family is `<module type>.<parameter>`: every text-valued plain parameter
  of a module that is in use (an oscillator that is on, a filter that is enabled, an envelope / LFO / macro with stored values, an FX unit that is
  not disabled, the global block), the numeric selectors in NUMERIC (unison count, polyphony, pre/post, multiband, ...), `ModSlot.source` (`id` or
  `id/sub`) and `ModSlot.dest` (`type.parameter`) of every non-bypassed mod slot, `FXRack.layout` (the enabled unit types of a rack in order),
  and `Arp` / `ClipPlayer` / `Macro` use. A parameter a preset does not store is at its default and is not counted.
  --importer BIN  also imports every preset (import only, no render) with `--report-unmapped FILE` (the importer's collector of dropped or defaulted
                  source values) into --work DIR and joins: a (family, value) pair is "not mapped" when the importer reported it for at least one
                  preset. Presets whose import failed are listed and left out of the join.
  --out FILE      the full result as JSON (per family and value: presets, mapped; per preset: its features and unmapped pairs)
  --report FILE   write (replace) the section "Survey 1: feature census" of the markdown report FILE
  --limit N       only the first N presets (a quick check)
  --category A,B  only the presets of these categories (the directory under Presets/Factory, e.g. Drumkit,Drum,Loop)
  --compare-with IDS  with --category: print the features the category's presets use that none of the named calibration cases (comma list of manifest ids, cohort
                  `calibration` only; --manifest FILE, default tools/preset-render/serum-factory-holdout.json) uses, by number of category presets (--compare-min N,
                  default 3), with the presets of the category that lose the value when --importer is given
  --rack-list RESULT.json  print the FX rack's ranked unmapped list (unit family, value, presets) of an earlier --out result and the number of presets without an unmapped rack value
  --rack-out FILE   the same list for this run; --rack-top N the rows (default 60)
  Exit 0 when the census ran, 1 on a usage error or when no preset could be read.
"""
import argparse
import json
import re
import shutil
import subprocess
import sys
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from serum_preset_tool import load_preset  # noqa: E402

SECTION = "Survey 1: feature census"
# numeric selectors counted besides every text-valued parameter (name suffixes)
NUMERIC = re.compile(r"(Unison|PolyCount|PrePost|Multiband|Legato|Mono|MPE|Portamento(Mode|Always|Scaled|Curve)?|Type\d*|Mode\d*|Menu\d*|Dotted|Sync|Order|Stages|Voices)$")


def mtype(key):
    return re.sub(r"\d+$", "", key)


def plain(module):
    pp = module.get("plainParams") if isinstance(module, dict) else None
    return pp if isinstance(pp, dict) else {}


def fmt(v):
    return f"{v:.6g}" if isinstance(v, float) else str(v)


def params(out, family, pp):
    for k, v in sorted(pp.items()):
        if isinstance(v, str):
            out.add((f"{family}.{k}", v))
        elif isinstance(v, (int, float)) and not isinstance(v, bool) and NUMERIC.search(k):
            out.add((f"{family}.{k}", fmt(round(v, 3))))


def walk_blocks(out, module):
    """Nested blocks of a module (WTOsc0, NoiseOsc3, ...) that store a plainParams map."""
    for key, sub in module.items():
        if isinstance(sub, dict) and isinstance(sub.get("plainParams"), dict):
            params(out, mtype(key), sub["plainParams"])


def features(data):
    out = set()
    for i in range(5):
        osc = data.get(f"Oscillator{i}")
        pp = plain(osc)
        if not isinstance(osc, dict) or not pp.get("kParamEnable", 1.0 if i == 0 else 0.0):
            continue
        out.add(("Oscillator.slot", ["A", "B", "C", "Noise", "Sub"][i]))
        params(out, "Oscillator", pp)
        if i < 3:
            out.add(("Oscillator.kParamType", pp.get("kParamType", "kOsc_WT")))   # the default type is not stored
        walk_blocks(out, osc)
        params(out, "RoutingSlot", plain(data.get(f"RoutingSlot{i}")))
    for i in range(2):
        pp = plain(data.get(f"VoiceFilter{i}"))
        if pp.get("kParamEnable", 0.0):
            out.add(("VoiceFilter.enabled", "on"))
            params(out, "VoiceFilter", pp)
            params(out, "RoutingSlot", plain(data.get(f"RoutingSlot{5 + i}")))
    for key, module in data.items():
        if not isinstance(module, dict):
            continue
        t = mtype(key)
        if t in ("Env", "LFO", "Macro"):
            pp = module.get("plainParams")
            if isinstance(pp, dict) and pp:
                out.add((f"{t}.stored", "yes"))
                params(out, t, pp)
            if t == "LFO":
                if module.get("pathData"):
                    out.add(("LFO.shape", "path"))
                if isinstance(module.get("curveData"), dict) and module["curveData"].get("numPoints", 0) > 1:
                    out.add(("LFO.shape", "edited curve"))
            if t == "Macro" and module.get("name"):
                out.add(("Macro.named", "yes"))
        elif t == "Global":
            params(out, "Global", plain(module))
        elif t == "Arp" and plain(module):
            out.add(("Arp.in_use", "yes"))
            params(out, "Arp", plain(module))
        elif t == "ClipPlayer" and plain(module):
            out.add(("ClipPlayer.in_use", "yes"))
            params(out, "ClipPlayer", plain(module))
        elif t == "ModSlot":
            src = module.get("source")
            if not isinstance(src, list) or not src or src[0] == 0 or plain(module).get("kParamBypass"):
                continue
            out.add(("ModSlot.source", str(src[0]) if len(src) < 2 or not src[1] else f"{src[0]}/{src[1]}"))
            out.add(("ModSlot.dest", f"{module.get('destModuleTypeString', '?')}.{module.get('destModuleParamName', '?')}"))
    for key in ("MidiClip", "ArpClip"):
        if any(isinstance(data.get(f"{key}{n}"), dict) and data[f"{key}{n}"].get("plainParams") not in (None, "default") for n in range(12)):
            out.add((f"{key}.in_use", "yes"))
    racks = 0
    for r in range(3):
        rack = data.get(f"FXRack{r}")
        units = []
        for slot in (rack.get("FX") if isinstance(rack, dict) and isinstance(rack.get("FX"), list) else []):
            for k, v in slot.items():
                if isinstance(v, dict) and k.startswith("FX") and plain(v).get("kParamEnable", 1.0) != 0.0:
                    units.append(k)
                    out.add(("FX.unit", k))
                    params(out, k, plain(v))
        if units:
            racks += 1
            out.add(("FXRack.layout", ">".join(units)))
            splits = [u for u in units if u.startswith("FXSplit")]
            if splits:
                out.add(("FXRack.splitter", "+".join(splits)))
    out.add(("FXRack.used", str(racks)))
    return out


def load_one(path):
    try:
        return path, features(load_preset(path)[2]), None
    except Exception as exc:  # a file the reader cannot decode is a result, not a crash
        return path, set(), str(exc)[:200]


def run_import(importer, serum_root, work, path, rel):
    stem = rel.replace("/", "__")
    out = work / stem
    rep = work / f"{stem}.unmapped.json"
    cmd = [str(importer), "--in", str(path), "--out", str(out), "--serum-root", str(serum_root), "--content-dir", str(out / "content"),
           "--report-unmapped", str(rep)]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    except subprocess.TimeoutExpired:
        return rel, None, "timeout"
    shutil.rmtree(out, ignore_errors=True)
    if r.returncode != 0 or not rep.exists():
        lines = (r.stderr or r.stdout).strip().splitlines()
        return rel, None, lines[-1][:200] if lines else f"exit {r.returncode}"
    return rel, [(*norm_pair(e["family"], str(e["value"])), e.get("detail", "")) for e in json.loads(rep.read_text()).get("unmapped", [])], None


def norm_pair(family, value):
    """A stored number of a continuous parameter is one value `(number)`; ids (mod sources) and enum texts stay."""
    value = value.strip('"')
    if re.match(r"(map|array|list)\[", value):
        return family, "(structure)"
    if re.fullmatch(r"-?[0-9.]+(e[-+]?[0-9]+)?", value) and not family.split(".")[-1].startswith("source"):
        return family, "(number)"
    return family, value


def is_rack(family, value):
    """An unmapped pair that belongs to the FX rack: a unit's own parameter or detail (`FX*` family) or a modulation destination on an FX unit."""
    return family.startswith("FX") or (family.startswith("ModSlot.destModule") and value.startswith("FX"))


def rack_list(result, top, match=None):
    """The rack's ranked list (unit, parameter or detail, presets, importer detail) and the number of presets without an unmapped rack value."""
    per = result["per_preset"]
    imported = [p for p in per.values() if p.get("unmapped") is not None]
    zero = sum(not any(is_rack(f, v) for f, v in p["unmapped"]) for p in imported)
    flat = sorted(((v.get("unmapped_presets", 0), f, val, v.get("detail", "")) for f, vals in result["families"].items() for val, v in vals.items()
                   if v.get("mapped") is False and (re.search(match, f) if match else is_rack(f, val))), key=lambda t: (-t[0], t[1], t[2]))
    lines = [f"presets without an unmapped rack value: {zero} of {len(imported)}", "",
             "| rank | family | value | presets | importer detail |", "|---|---|---|---|---|"]
    lines += [f"| {i + 1} | `{f}` | `{val}` | {c} | {det} |" for i, (c, f, val, det) in enumerate(flat[:top])]
    # the same pairs with the unit instance of a modulation destination merged (`FXDistortion#3 kParamDrive` -> `FXDistortion kParamDrive`): presets that have any instance
    merged = defaultdict(set)
    for name, p in per.items():
        for f, v in p.get("unmapped") or []:
            if is_rack(f, v) if not match else re.search(match, f):
                merged[(f, re.sub(r"#\d+", "", v))].add(name)
    details = {(f, re.sub(r"#\d+", "", val)): det for _, f, val, det in flat}
    order = sorted(merged.items(), key=lambda kv: (-len(kv[1]), kv[0]))
    lines += ["", "Instances merged:", "", "| rank | family | value | presets | importer detail |", "|---|---|---|---|---|"]
    lines += [f"| {i + 1} | `{f}` | `{val}` | {len(ps)} | {details.get((f, val), '')} |" for i, ((f, val), ps) in enumerate(order[:top])]
    return "\n".join(lines) + "\n", zero, len(imported)


def table(rows, header):
    return "\n".join([header, "|" + "---|" * (header.count("|") - 1)] + rows)


def render(result, joined):
    fam, n = result["families"], result["presets"]
    lines = [f"## {SECTION}", "",
             f"{n} presets under `Presets` were read statically ({result['unreadable']} unreadable). "
             + ("A pair is `no` (not mapped) when the importer's collector reported it for at least one preset (a source value dropped, or replaced by the nearest or an assumed value, on the active signal path; the importer detail names which); every other pair is `yes` (mapped) or has no hook "
                "(the hooks cover the enum, id and type tables of the voice and FX importer, not continuous knobs)." if joined else "No importer was given: the mapped column is empty."), ""]
    if joined:
        zero, imp = result["presets_zero_unmapped"], result["imported"]
        lines += [f"Imported: {imp} presets, import failed: {len(result['import_failures'])}. "
                  f"Presets with zero unmapped values: {zero} of {imp} ({100.0 * zero / max(1, imp):.1f} %).", ""]
        # ranked by the presets the importer reported the pair for (a pair counted by the static rules is used by more presets than lose it: a value used by 428 presets
        # can be dropped for one)
        flat = sorted(((v.get("unmapped_presets", v["presets"]), v["presets"], f, val) for f, vals in fam.items() for val, v in vals.items() if v.get("mapped") is False), reverse=True)
        lines += ["### Top 30 unmapped features overall", "",
                  table([f"| {i + 1} | `{f}` | `{val}` | {c} | {u} | {fam[f][val].get('detail', '')} |" for i, (c, u, f, val) in enumerate(flat[:30])],
                        "| rank | family | value | presets that lose it | presets that use it | importer detail |"), ""]
        dist = Counter(min(len(p["unmapped"]), 10) for p in result["per_preset"].values() if p.get("unmapped") is not None)
        lines += ["### Unmapped values per preset", "",
                  table([f"| {k if k < 10 else '10 or more'} | {dist[k]} |" for k in sorted(dist)], "| unmapped values | presets |"), ""]
        if result["import_failures"]:
            lines += ["### Failed imports", ""] + [f"- `{k}`: {v}" for k, v in sorted(result["import_failures"].items())] + [""]
    lines += ["### Families", ""]
    for f in sorted(fam):
        order = sorted(fam[f].items(), key=lambda kv: (kv[1].get("mapped") is not False, -kv[1].get("unmapped_presets", 0), -kv[1]["presets"], kv[0]))
        lines += [f"#### `{f}`", "", table([f"| `{val}` | {v['presets']} | " + ("-" if v.get("mapped") is None else "yes" if v["mapped"] else f"no ({v.get('unmapped_presets', 0)})") + " |"
                                            for val, v in order[:60]], "| value | presets that use it | mapped (no: presets that lose it) |")]
        if len(order) > 60:
            lines.append(f"| ... {len(order) - 60} more values | | |")
        lines.append("")
    return "\n".join(lines) + "\n"


def write_section(path, section, text):
    old = path.read_text() if path.exists() else ""
    marker = f"## {section}"
    start = old.find(marker)
    if start >= 0:
        rest = old[start + len(marker):]
        nxt = re.search(r"^## ", rest, re.M)
        old = old[:start] + (rest[nxt.start():] if nxt else "")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text((old.rstrip() + "\n\n" if old.strip() else "") + text)


def compare(a, root, per, families) -> int:
    """Features used by >= --compare-min presets of the category and by none of the named calibration cases."""
    manifest = json.loads(a.manifest.read_text())
    cases = {c["id"]: c for c in manifest["cases"]}
    known = set()
    for cid in (x.strip() for x in a.compare_with.split(",")):
        case = cases.get(cid)
        if case is None or case.get("cohort") != "calibration":
            print(f"--compare-with: {cid} is not a calibration case of the manifest", file=sys.stderr)
            return 1
        _, feats, err = load_one(root / "Factory" / case["preset"])
        if err:
            print(f"{cid}: {err}", file=sys.stderr)
            return 1
        known |= set(feats)
    count = Counter(pair for p in per.values() for pair in p["features"] if pair not in known)
    rows = sorted(((c, f, v) for (f, v), c in count.items() if c >= a.compare_min), key=lambda r: (-r[0], r[1], r[2]))
    print(f"category presets {len(per)}, features not in {a.compare_with}: {len(rows)} with at least {a.compare_min} presets")
    for c, f, v in rows:
        lost = families[f][v].get("unmapped_presets")
        print(f"{c:4d} {f} = {v}" + (f"   (unmapped for {lost})" if lost else ""))
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--rack-list", type=Path, metavar="RESULT.json", help="print the rack's ranked unmapped list of an earlier --out result and exit (no import)")
    ap.add_argument("--rack-top", type=int, default=60)
    ap.add_argument("--rack-match", metavar="REGEX", help="list the unmapped pairs whose family matches REGEX instead of the rack's")
    ap.add_argument("--rack-out", type=Path, help="also write the rack's ranked list of this run to FILE")
    ap.add_argument("--serum-root", type=Path)
    ap.add_argument("--importer", type=Path)
    ap.add_argument("--work", type=Path, help="directory for the importer's unmapped reports (default: next to --out)")
    ap.add_argument("--out", type=Path)
    ap.add_argument("--report", type=Path)
    ap.add_argument("--jobs", type=int, default=3)
    ap.add_argument("--limit", type=int)
    ap.add_argument("--category", help="comma list of categories (directory under Presets/Factory)")
    ap.add_argument("--compare-with", help="comma list of calibration case ids of --manifest")
    ap.add_argument("--compare-min", type=int, default=3)
    ap.add_argument("--manifest", type=Path, default=Path(__file__).resolve().parent.parent / "tools/preset-render/serum-factory-holdout.json")
    a = ap.parse_args()
    if a.rack_list:
        print(rack_list(json.loads(a.rack_list.read_text()), a.rack_top, a.rack_match)[0], end="")
        return 0
    if a.serum_root is None:
        ap.error("--serum-root is required")
    root = a.serum_root / "Presets"
    files = sorted(root.rglob("*.SerumPreset"), key=lambda p: str(p.relative_to(root)).encode())[: a.limit]
    if a.category:
        cats = {c.strip() for c in a.category.split(",")}
        files = [f for f in files if len(f.relative_to(root).parts) > 2 and f.relative_to(root).parts[1] in cats]
    if not files:
        print(f"no presets under {root}", file=sys.stderr)
        return 1
    per, unreadable = {}, {}
    with ThreadPoolExecutor(a.jobs) as pool:
        for path, feats, err in pool.map(load_one, files):
            rel = str(path.relative_to(root))
            if err:
                unreadable[rel] = err
            else:
                per[rel] = {"features": sorted(feats), "unmapped": None}
    families = defaultdict(lambda: defaultdict(lambda: {"presets": 0, "mapped": None}))
    for p in per.values():
        for f, v in p["features"]:
            families[f][v]["presets"] += 1
    failures, details = {}, Counter()
    joined = a.importer is not None
    if joined:
        work = a.work or (a.out.parent / "census-import" if a.out else Path("census-import"))
        work.mkdir(parents=True, exist_ok=True)
        with ThreadPoolExecutor(a.jobs) as pool:
            for rel, pairs, err in pool.map(lambda r: run_import(a.importer, a.serum_root, work, root / r, r), sorted(per)):
                if err:
                    failures[rel] = err
                else:
                    per[rel]["unmapped"] = sorted({(f, v) for f, v, _ in pairs})
                    details.update((f, v, d) for f, v, d in pairs)
        for vals in families.values():
            for v in vals.values():
                v["mapped"] = True
        counts = Counter(pair for p in per.values() for pair in (p["unmapped"] or []))
        for (f, v), c in counts.items():
            families[f][v]["mapped"] = False
            families[f][v]["unmapped_presets"] = c
            families[f][v]["detail"] = next(d for (f2, v2, d), _ in details.most_common() if (f2, v2) == (f, v))
            if families[f][v]["presets"] == 0:
                families[f][v]["presets"] = c   # a value the static rules do not count (a drop outside the families above)
    imported = sum(p["unmapped"] is not None for p in per.values())
    result = {"presets": len(files), "unreadable": len(unreadable), "unreadable_files": unreadable, "families": {f: dict(v) for f, v in families.items()},
              "per_preset": per, "imported": imported, "import_failures": failures,
              "presets_zero_unmapped": sum(p["unmapped"] == [] for p in per.values())}
    if a.out:
        a.out.parent.mkdir(parents=True, exist_ok=True)
        a.out.write_text(json.dumps(result, indent=1) + "\n")
    if a.compare_with:
        return compare(a, root, per, families)
    if a.rack_out and joined:
        a.rack_out.write_text(rack_list(result, a.rack_top)[0])
    if a.report:
        write_section(a.report, SECTION, render(result, joined))
    print(f"census: {len(files)} presets, {len(families)} families, {sum(len(v) for v in families.values())} values"
          + (f", imported {imported}, failed {len(failures)}, zero unmapped {result['presets_zero_unmapped']}" if joined else ""))
    return 0 if per else 1


if __name__ == "__main__":
    sys.exit(main())

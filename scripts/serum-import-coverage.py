#!/usr/bin/env python3
# SynthyBoy - coverage map over a Serum 2 preset library.
#
#   python3 scripts/serum-import-coverage.py PRESET_ROOT --importer BIN --serum-root ROOT --out DIR [--jobs 4] [--limit N]
#
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def normalise_id(text: str) -> str:
    return re.sub(r"\d+", "#", text)


def classify_gap(entry: dict) -> str:
    kind = entry.get("kind", "")
    reason = entry.get("reason", "")
    area = entry.get("area", "")
    path = entry.get("path", "")
    key = entry.get("key", "")
    detail = entry.get("detail", "")
    combined = f"{reason} {area} {path} {key} {detail}".lower()

    if "not_found" in detail or "missing" in detail:
        return "missing_asset"
    if "sample_oscillator_unsupported" in detail or "warp_source_unsupported" in detail or (
        area.startswith("osc") and "unsupported" in combined
    ):
        return "unsupported_osc_mode"
    if reason == "unsupportedComponent" or "unknown_effect_module" in detail or "effect_module_without_a_name" in detail:
        return "unsupported_unit"
    if area.startswith("mod") or path.startswith("ModSlot"):
        if kind == "dropped" or "clamped" in detail or "bus_kept" in detail or "source_nearest" in detail:
            return "dropped_or_limited_mod_route"
    if "bus" in key.lower() or "kparamfxbus" in path.lower() or "routing" in path.lower():
        return "bus_routing"
    return "substitution"


def gap_id_for_entry(entry: dict, category: str) -> str:
    target = entry.get("key") or entry.get("path") or entry.get("area") or "unknown"
    norm = normalise_id(target)
    detail = entry.get("detail") or entry.get("reason") or entry.get("kind") or ""
    if detail:
        return f"{category}: {norm} [{detail}]"
    return f"{category}: {norm}"


def extract_active_gaps(report: dict) -> list[dict]:
    gaps = []
    seen = set()
    for entry in report.get("entries", []):
        if entry.get("impact") != "signal":
            continue
        kind = entry.get("kind")
        if kind not in ("dropped", "approximated"):
            continue
        cat = classify_gap(entry)
        gid = gap_id_for_entry(entry, cat)
        if gid in seen:
            continue
        seen.add(gid)
        gaps.append({
            "id": gid,
            "category": cat,
            "kind": kind,
            "reason": entry.get("reason", ""),
            "area": entry.get("area", ""),
            "path": entry.get("path", ""),
            "key": entry.get("key", ""),
            "detail": entry.get("detail", ""),
            "count": entry.get("count", 1),
        })
    return gaps


def missing_file_gaps(report: dict) -> list[dict]:
    """The files the importer could not find (report `missing_files`): one gap per file, even when no entry names it."""
    gaps = []
    for name in report.get("missing_files", []):
        if not isinstance(name, str) or not name:
            continue
        gaps.append({
            "id": f"missing_asset: {name} [missing_file]",
            "category": "missing_asset",
            "kind": "dropped",
            "reason": "missingFile",
            "area": "",
            "path": name,
            "key": "",
            "detail": "missing_file",
            "count": 1,
        })
    return gaps


def count_inactive(report: dict) -> int:
    """Dropped or approximated entries the report marks inactive (a route into a disabled unit, a disabled oscillator): not a signal loss, counted apart."""
    return sum(1 for e in report.get("entries", []) if e.get("impact") == "inactive" and e.get("kind") in ("dropped", "approximated"))


def parse_failure_message(stdout: str, stderr: str, returncode: int) -> str:
    for line in (stdout + "\n" + stderr).splitlines():
        m = re.search(r'status=FAILED\s+error="([^"]*)"', line)
        if m:
            return m.group(1)
        m2 = re.search(r'status=(\S+)', line)
        if m2 and m2.group(1) != "ok":
            return m2.group(1)
    text = (stderr or stdout).strip()
    if text:
        return text.splitlines()[-1][:200]
    return f"exit code {returncode}"


def import_one(
    preset_path: Path,
    rel_path: Path,
    out_dir: Path,
    importer: Path,
    serum_root: Path,
) -> tuple[Path, str, str]:
    report_path = out_dir / rel_path.with_suffix(".report.json")
    fail_path = out_dir / rel_path.with_suffix(".failed.json")
    if report_path.exists():
        return rel_path, "ok", ""
    if fail_path.exists():
        data = json.loads(fail_path.read_text(encoding="utf-8"))
        return rel_path, "failed", data.get("error", "failed")

    preset_out_dir = report_path.parent
    preset_out_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp_content:
        content_dir = Path(tmp_content) / "content"
        cmd = [
            str(importer),
            "--in", str(preset_path),
            "--out", str(preset_out_dir),
            "--serum-root", str(serum_root),
            "--content-dir", str(content_dir),
        ]
        proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode == 0 and report_path.exists():
        return rel_path, "ok", ""

    err = parse_failure_message(proc.stdout, proc.stderr, proc.returncode)
    fail_path.write_text(
        json.dumps({"status": "failed", "error": err}, indent=2) + "\n",
        encoding="utf-8",
    )
    return rel_path, "failed", err


def aggregate_gaps(preset_records: list[dict]) -> list[dict]:
    by_id: dict[str, dict] = {}
    for rec in preset_records:
        if rec["status"] != "ok":
            continue
        for g in rec["gaps"]:
            gid = g["id"]
            bucket = by_id.get(gid)
            if bucket is None:
                bucket = {
                    "id": gid,
                    "category": g["category"],
                    "count": 0,
                    "examples": [],
                }
                by_id[gid] = bucket
            bucket["count"] += 1
            if len(bucket["examples"]) < 3:
                bucket["examples"].append(rec["preset"])
    return sorted(by_id.values(), key=lambda x: (-x["count"], x["id"]))


def build_coverage(preset_root: Path, out_dir: Path, preset_files: list[Path]) -> dict:
    records = []
    for preset_path in preset_files:
        rel_path = preset_path.relative_to(preset_root)
        category_folder = rel_path.parts[0] if len(rel_path.parts) > 1 else "(root)"
        report_path = out_dir / rel_path.with_suffix(".report.json")
        fail_path = out_dir / rel_path.with_suffix(".failed.json")

        if report_path.exists():
            report = json.loads(report_path.read_text(encoding="utf-8"))
            gaps = extract_active_gaps(report)
            seen_ids = {g["id"] for g in gaps}
            gaps.extend(g for g in missing_file_gaps(report) if g["id"] not in seen_ids)
            records.append({
                "preset": rel_path.as_posix(),
                "category": category_folder,
                "status": "ok",
                "error": "",
                "gap_count": len(gaps),
                "inactive_entries": count_inactive(report),
                "gaps": gaps,
            })
        elif fail_path.exists():
            fail_data = json.loads(fail_path.read_text(encoding="utf-8"))
            records.append({
                "preset": rel_path.as_posix(),
                "category": category_folder,
                "status": "failed",
                "error": fail_data.get("error", "failed"),
                "gap_count": 0,
                "gaps": [],
            })
        else:
            records.append({
                "preset": rel_path.as_posix(),
                "category": category_folder,
                "status": "failed",
                "error": "missing report output",
                "gap_count": 0,
                "gaps": [],
            })

    ok_count = sum(1 for r in records if r["status"] == "ok")
    failed_count = sum(1 for r in records if r["status"] == "failed")
    no_gap_count = sum(1 for r in records if r["status"] == "ok" and r["gap_count"] == 0)

    categories: dict[str, dict] = {}
    by_cat: dict[str, list[dict]] = {}
    for r in records:
        by_cat.setdefault(r["category"], []).append(r)

    for cat_name in sorted(by_cat):
        cat_recs = by_cat[cat_name]
        categories[cat_name] = {
            "total_presets": len(cat_recs),
            "ok_presets": sum(1 for r in cat_recs if r["status"] == "ok"),
            "failed_presets": sum(1 for r in cat_recs if r["status"] == "failed"),
            "no_gap_presets": sum(1 for r in cat_recs if r["status"] == "ok" and r["gap_count"] == 0),
            "gaps": aggregate_gaps(cat_recs),
        }

    return {
        "preset_root": str(preset_root),
        "total_presets": len(records),
        "ok_presets": ok_count,
        "failed_presets": failed_count,
        "no_gap_presets": no_gap_count,
        "inactive_entries": sum(r.get("inactive_entries", 0) for r in records),
        "gaps": aggregate_gaps(records),
        "categories": categories,
        "presets": records,
    }


def render_markdown(cov: dict) -> str:
    lines = [
        "# Serum 2 Preset Import Coverage",
        "",
        f"- Total presets: {cov['total_presets']}",
        f"- Imported ok: {cov['ok_presets']}",
        f"- Failed: {cov['failed_presets']}",
        f"- Presets with no active signal-path gap: {cov['no_gap_presets']}",
        f"- Distinct active signal-path gaps: {len(cov['gaps'])}",
        f"- Entries marked inactive (not counted as gaps): {cov['inactive_entries']}",
        "",
        "## Library-wide Gaps (sorted by preset count)",
        "",
        "| Gap | Type | Presets | Examples |",
        "|---|---|---:|---|",
    ]
    for g in cov["gaps"]:
        ex = ", ".join(f"`{e}`" for e in g["examples"])
        lines.append(f"| `{g['id']}` | {g['category']} | {g['count']} | {ex} |")

    lines.extend(["", "## Per-Category Summary", ""])
    for cat_name, cat in cov["categories"].items():
        lines.append(
            f"### {cat_name} ({cat['ok_presets']}/{cat['total_presets']} ok, "
            f"{cat['no_gap_presets']} no-gap, {len(cat['gaps'])} distinct gaps)"
        )
        lines.append("")
        if cat["gaps"]:
            lines.append("| Gap | Type | Presets | Examples |")
            lines.append("|---|---|---:|---|")
            for g in cat["gaps"]:
                ex = ", ".join(f"`{e}`" for e in g["examples"])
                lines.append(f"| `{g['id']}` | {g['category']} | {g['count']} | {ex} |")
            lines.append("")

    failed = [p for p in cov["presets"] if p["status"] == "failed"]
    if failed:
        lines.extend(["## Failed Imports", ""])
        for p in failed:
            lines.append(f"- `{p['preset']}`: {p['error']}")
        lines.append("")

    return "\n".join(lines)


def main() -> int:
    ap = argparse.ArgumentParser(
        usage="python3 scripts/serum-import-coverage.py PRESET_ROOT --importer BIN --serum-root ROOT --out DIR [--jobs 4] [--limit N]",
        description="Import Serum 2 presets and build an active signal-path coverage map (coverage.json and coverage.md).",
    )
    ap.add_argument("preset_root", type=Path, help="Root directory containing *.SerumPreset files")
    ap.add_argument("--importer", required=True, type=Path, help="Path to synthyboy_serum_import binary")
    ap.add_argument("--serum-root", required=True, type=Path, help="Path to Serum 2 content root")
    ap.add_argument("--out", required=True, type=Path, help="Output directory for import reports and coverage files")
    ap.add_argument("--jobs", type=int, default=4, help="Parallel worker count (default: 4)")
    ap.add_argument("--limit", type=int, default=None, help="Optional maximum number of presets to process")
    args = ap.parse_args()

    preset_root = args.preset_root.resolve()
    out_dir = args.out.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    preset_files = sorted(preset_root.rglob("*.SerumPreset"))
    if args.limit is not None:
        preset_files = preset_files[: max(0, args.limit)]

    if not preset_files:
        sys.stderr.write(f"no *.SerumPreset files found under {preset_root}\n")
        return 1

    with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        futures = [
            pool.submit(
                import_one,
                p,
                p.relative_to(preset_root),
                out_dir,
                args.importer,
                args.serum_root,
            )
            for p in preset_files
        ]
        for fut in as_completed(futures):
            fut.result()

    cov = build_coverage(preset_root, out_dir, preset_files)
    cov_json_path = out_dir / "coverage.json"
    cov_md_path = out_dir / "coverage.md"
    cov_json_path.write_text(json.dumps(cov, indent=2) + "\n", encoding="utf-8")
    cov_md_path.write_text(render_markdown(cov), encoding="utf-8")

    print(
        f"coverage: {cov['total_presets']} presets "
        f"({cov['ok_presets']} ok, {cov['failed_presets']} failed, {cov['no_gap_presets']} no-gap), "
        f"{len(cov['gaps'])} distinct gaps -> {cov_json_path}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

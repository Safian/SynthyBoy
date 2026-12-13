#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Produce a compact offline report from one hardware run's evidence."""
import argparse
from collections import Counter, defaultdict
import csv
import json
from pathlib import Path
import re
import statistics


def load_json(path):
    return json.loads(path.read_text())


def json_lines(path):
    return [json.loads(line) for line in path.read_text().splitlines() if line.strip()]


def callback_fields(report):
    def number(key):
        m = re.search(r'^' + key + r': (\d+(?:\.\d+)?)$', report, re.M)
        return float(m[1]) if m else None
    buckets = re.search(r'^gap_buckets[^:]*: (.+)$', report, re.M)
    counts = [int(v) for v in re.findall(r'x=(\d+)', buckets[1])] if buckets else []
    return number('callbacks'), counts, number('process_max_us'), number('nominal_block_us')


def summarize(root):
    lines = ['# MPC UI test', '']
    if (root/'run.json').is_file():
        run = load_json(root/'run.json')
        lines += [f"Device: {run.get('device', 'XL')}.",
                  "Assigned views: " + ", ".join(run.get("assigned_views", [])) + ".", ""]
        if run.get("project"):
            lines += [f"Project: `{run['project']}`. SHA-256 before `{run.get('before_project_sha256')}`, "
                      f"after `{run.get('after_project_sha256')}`.", ""]
    for path in sorted(root.rglob('disabled-summary.json')):
        result = load_json(path)
        lines += ["## Inactive native controls", "", ", ".join(f"{k} {v}" for k,v in result["counts"].items()), ""]
    runs = sorted(root.rglob('results.json'))
    for path in runs:
        results = load_json(path)
        if not isinstance(results, list) or not all(isinstance(r, dict) and 'status' in r for r in results):
            continue
        label = path.parent.relative_to(root)
        counts = Counter(r['status'] for r in results)
        lines.extend([f'## {label}', '', ', '.join(f'{k} {v}' for k, v in sorted(counts.items())), ''])
        for row in results:
            if row['status'] != 'PASS':
                message = row.get('error') or row.get('reason') or row.get('status')
                lines.append(f"- `{row.get('id', '?')}` — {str(message).replace(chr(10), ' ')}")
        cov = path.with_name('coverage.json')
        if cov.exists():
            coverage = load_json(cov)
            if 'packaged_controls' in coverage:
                lines.extend(['', f"Identified TUI entries: {coverage['packaged_controls']}. "
                              f"Entries verified by a functional case: {len(coverage.get('verified', []))}."])
            if 'distinct_host_commands_by_tab' in coverage:
                total = coverage['distinct_host_commands_by_tab']
                verified = len(coverage['verified_commands'])
                lines.append(f"Distinct control commands verified by tab: {verified}/{total}.")
        lines.extend(['', f'[Case results]({path.relative_to(root)})', ''])
    for path in sorted(root.rglob('scalar-summary.json')):
        s = load_json(path)
        lines.extend(['## Native dials and sliders', '', ', '.join(f'{k} {v}' for k, v in s['counts'].items()),
                      '', 'PROXY_CHANGED records a change in the bound value. Verifying the exact engine target requires a separate check.',
                      '', f'[Parameter changes]({path.with_name("scalars.jsonl").relative_to(root)})', ''])
    for path in sorted(root.rglob('summary.json')):
        if not path.with_name('samples.csv').is_file():
            continue
        s = load_json(path)
        with path.with_name('samples.csv').open() as f:
            rows = list(csv.DictReader(f))
        if not rows:
            lines.extend(['No telemetry samples were recorded.', ''])
            continue
        elapsed = float(rows[-1]['uptime_s']) - float(rows[0]['uptime_s'])
        cpus = [float(r['cpu_percent_one_core']) for r in rows if r['cpu_percent_one_core']]
        lines.extend(['## Runtime telemetry', '', f"{len(rows)} samples over {elapsed:.1f} seconds. "
                      f"Observed MPC restarts: {s['observed_restarts']}. "
                      f"Samples without the MPC process: {s['samples_without_mpc']}.", ''])
        if cpus:
            lines.append(f"- MPC process CPU, relative to one core: median {statistics.median(cpus):.1f}%, maximum {max(cpus):.1f}%.")
        for field, caption in [('rss_kib', 'Peak sampled RSS'), ('pss_kib', 'Peak sampled PSS')]:
            if field in s['peak']:
                lines.append(f"- {caption}: {s['peak'][field]/1024:.1f} MiB.")
        if 'tmp_free_kib' in s['minimum']:
            lines.append(f"- Minimum free space in the firmware temporary filesystem: {s['minimum']['tmp_free_kib']/1024:.1f} MiB.")
        lines.append(f"- Journal lines matching error patterns: {s['matching_journal_lines']}.")
        cb = path.with_name('callbacks.jsonl')
        if cb.exists():
            sources = defaultdict(list)
            for row in json_lines(cb):
                sources[row['source']].append(callback_fields(row['report']))
            for source, snapshots in sources.items():
                samples, long_gaps = 0, 0
                for (old, old_b, _, _), (now, new_b, _, _) in zip(snapshots, snapshots[1:]):
                    if old is not None and now is not None and now >= old and len(old_b) == len(new_b) == 5:
                        samples += int(now-old)
                        long_gaps += max(0, new_b[-1]-old_b[-1])
                _, _, peak, nominal = snapshots[-1]
                lines.append(f"- {Path(source).name}: {len(snapshots)} audio reports, with {samples} callbacks "
                             f"and {long_gaps} gaps of at least eight blocks between reports.")
                if peak is not None and nominal is not None:
                    lines.append(f"- The last report shows a peak processing time of {peak:.0f} µs since the instance started "
                                 f"and a nominal duration of {nominal:.0f} µs for the last block.")
        lines.extend(['', f'[Telemetry samples]({path.with_name("samples.csv").relative_to(root)}) · '
                      f'[Journal]({path.with_name("journal.log").relative_to(root)})', ''])
    return '\n'.join(lines) + '\n'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    args = parser.parse_args()
    if not args.run.is_dir():
        parser.error('provide an existing hardware run directory')
    output = args.run / 'report.md'
    output.write_text(summarize(args.run))
    print(output)

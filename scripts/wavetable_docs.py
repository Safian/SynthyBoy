#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

"""Create the per-wave entry point and guides when a factory recipe is promoted."""

from pathlib import Path

GENERATOR = Path("../../../../../scripts/wavetable-generate.py")
RECIPE_START = "<!-- Recipe summary starts -->"
RECIPE_END = "<!-- Recipe summary ends -->"


def describe_motion(node):
    """List changing parameters in recipe order, including nested sources."""
    for name, value in node.get("params", {}).items():
        if isinstance(value, dict) and value.get("law") not in (None, "const"):
            law = value["law"]
            label = f"`{node['type']}.{name}`"
            if law in ("linear", "curve", "steps"):
                yield f"{label} {value['from']} → {value['to']} ({law})"
            else:
                yield f"{label} ({law})"
    for child in node.get("inputs", []):
        yield from describe_motion(child)
    if "input" in node:
        yield from describe_motion(node["input"])


def synthesis_tree(node):
    kind = f"`{node['type']}`"
    children = node.get("inputs", [node["input"]] if "input" in node else [])
    if children:
        return f"{kind} ({', '.join(synthesis_tree(child) for child in children)})"
    return kind


def usage_text(category, slug):
    return (
        "# Usage\n\n"
        "Requires Python 3 and NumPy. From this wavetable folder, render an individual "
        "16-bit mono FLAC to a file of your choice.\n\n"
        "```sh\n"
        f"python3 scripts/generate.py --out /tmp/{slug}.flac\n"
        "```\n\n"
        "Change [recipe.json](../recipe.json) to adjust the scan. The command above writes "
        "a preview file. From the repository root, update the shipped category and pack manifest with "
        f"`python3 scripts/gen-content-pack.py --only {category}`.\n\n"
        "See the [wavetable notes](../KNOWLEDGE.md) for what the scan changes.\n"
    )


def recipe_summary(recipe):
    node = recipe["source"]
    summary = [f"# {recipe['title']}", "", recipe["description"].strip(), ""]
    if node["type"] == "legacy":
        name = node["params"]["fn"]
        summary.append(
            f"A [dedicated synthesis routine](../../../../scripts/gen-content-pack.py) "
            f"renders this scan for the recipe key `{name}`."
        )
    else:
        summary.append(f"The source is {synthesis_tree(node)}.")
        motion = ", ".join(describe_motion(node))
        if motion:
            summary.append(f"The scan varies {motion}.")
    return "\n".join(summary)


def populate_wave_folder(wave_dir, category, slug, recipe):
    folder = Path(wave_dir)
    scripts = folder / "scripts"
    scripts.mkdir(parents=True, exist_ok=True)
    entry = scripts / "generate.py"
    if not entry.is_symlink() and not entry.exists():
        entry.symlink_to(GENERATOR)
    (scripts / "USAGE.md").write_text(usage_text(category, slug), encoding="utf-8")

    knowledge = folder / "KNOWLEDGE.md"
    summary = f"{RECIPE_START}\n{recipe_summary(recipe)}\n{RECIPE_END}"
    if knowledge.exists():
        previous = knowledge.read_text(encoding="utf-8")
        before, start, section = previous.partition(RECIPE_START)
        _, end, after = section.partition(RECIPE_END)
        if start and end:
            knowledge.write_text(before + summary + after, encoding="utf-8")
        return
    knowledge.write_text(
        summary + "\n\n[Generation methods and lessons](../../../../docs/usermanual/wavetable-generation.md)\n",
        encoding="utf-8",
    )

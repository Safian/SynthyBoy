#!/usr/bin/env python3
"""Build the SynthyBoy user manual as static HTML from docs/usermanual (Markdown).

Output: docs/usermanual/site/*.html plus style.css and the font (Titillium Web SemiBold, SIL OFL 1.1).
Requires pandoc. The Markdown stays the source; the site is generated and committed with it.

Usage: python3 scripts/build-usermanual.py
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
MAN = os.path.join(ROOT, "docs", "usermanual")
SITE = os.path.join(MAN, "site")
FONT_SRC = os.path.join(ROOT, "shell-mpc", "overlay", "fonts")

# (source markdown relative to MAN, output html name, nav section, nav title)
PAGES = [
    ("en/introduction.md", "index.html", "Start", "What it is, first start, the screen"),
    ("en/controls.md", "controls.html", "Start", "Controls"),
    ("INSTALL.md", "install.html", "Start", "Installation"),
    ("en/play-and-macros.md", "play-and-macros.html", "Pages", "Play and Macros"),
    ("en/oscillators.md", "oscillators.html", "Pages", "Oscillators"),
    ("en/mixer.md", "mixer.html", "Pages", "Mixer"),
    ("en/filters.md", "filters.html", "Pages", "Filters 1 and 2"),
    ("en/envelopes.md", "envelopes.html", "Pages", "Envelopes"),
    ("en/lfos.md", "lfos.html", "Pages", "LFOs"),
    ("en/mod-matrix.md", "mod-matrix.html", "Pages", "Mod matrix"),
    ("en/fx.md", "fx.html", "Pages", "FX"),
    ("en/master-and-voice.md", "master-and-voice.html", "Pages", "Master and voice control"),
    ("en/modulation.md", "modulation.html", "Sound", "Modulation"),
    ("en/presets.md", "presets.html", "Sound", "Presets"),
    ("factory-sounds.md", "factory-sounds.html", "Sound", "Factory sounds"),
    ("factory-content.md", "factory-content.html", "Sound", "Factory content"),
    ("quality-and-devices.md", "quality-and-devices.html", "Devices", "Quality and devices"),
    ("mpce-pads.md", "mpce-pads.html", "Devices", "MPCe pads"),
    ("en/support.md", "support.html", "Help", "Limitations and troubleshooting"),
    ("en/device-checks.md", "device-checks.html", "Help", "Device checks"),
]


def build_map():
    """Markdown path (relative to MAN, normalised) -> html name."""
    out = {}
    for src, html, _, _ in PAGES:
        out[os.path.normpath(src)] = html
    return out


def rewrite_links(md_text, src_rel, mapping):
    """Point links between pages at the built html files; keep other links."""
    src_dir = os.path.dirname(src_rel)

    def repl(m):
        label, target = m.group(1), m.group(2)
        if re.match(r"^(https?:|mailto:|#)", target):
            return m.group(0)
        path, _, anchor = target.partition("#")
        if not path.endswith(".md"):
            return m.group(0)
        resolved = os.path.normpath(os.path.join(src_dir, path))
        if resolved in mapping:
            new = mapping[resolved]
            return "[%s](%s%s)" % (label, new, "#" + anchor if anchor else "")
        return "%s" % label   # the old monolithic guide and other unbuilt pages: plain text
    return re.sub(r"\[([^\]]+)\]\(([^)]+)\)", repl, md_text)


def nav_html(active_html):
    sections = []
    for src, html, section, title in PAGES:
        if not sections or sections[-1][0] != section:
            sections.append((section, []))
        sections[-1][1].append((html, title))
    parts = ['<nav class="side"><a class="brand" href="index.html">SynthyBoy<span>User manual</span></a>']
    for section, items in sections:
        parts.append('<div class="sec">%s</div><ul>' % section)
        for html, title in items:
            cls = ' class="on"' if html == active_html else ""
            parts.append('<li><a href="%s"%s>%s</a></li>' % (html, cls, title))
        parts.append("</ul>")
    parts.append("</nav>")
    return "\n".join(parts)


def main():
    pandoc = shutil.which("pandoc")
    if not pandoc:
        sys.exit("build-usermanual: pandoc is required")
    os.makedirs(SITE, exist_ok=True)
    shutil.copy(os.path.join(FONT_SRC, "TitilliumWeb-SemiBold.ttf"), os.path.join(SITE, "TitilliumWeb-SemiBold.ttf"))
    shutil.copy(os.path.join(FONT_SRC, "OFL.txt"), os.path.join(SITE, "OFL.txt"))
    mapping = build_map()
    with tempfile.TemporaryDirectory() as tmp:
        for src, html, section, title in PAGES:
            src_path = os.path.join(MAN, src)
            if not os.path.exists(src_path):
                sys.exit("build-usermanual: missing %s" % src)
            with open(src_path, encoding="utf-8") as f:
                text = f.read()
            text = rewrite_links(text, src, mapping)
            md_tmp = os.path.join(tmp, html + ".md")
            with open(md_tmp, "w", encoding="utf-8") as f:
                f.write(text)
            nav_file = os.path.join(tmp, html + ".nav.html")
            with open(nav_file, "w", encoding="utf-8") as f:
                f.write(nav_html(html))
            out = os.path.join(SITE, html)
            subprocess.run([
                pandoc, md_tmp, "-f", "gfm", "-t", "html5", "--standalone",
                "--metadata", "pagetitle=%s" % title,
                "--embed-resources", "--css", "style.css",
                "--include-before-body", nav_file,
                "--section-divs",
                "-o", out,
            ], check=True, cwd=SITE)
    print("built %d pages into %s" % (len(PAGES), os.path.relpath(SITE, ROOT)))


if __name__ == "__main__":
    main()

# Build the user manual

The chapter order and links come from [the English manual](../../docs/usermanual/README.md). Edit the Markdown there. For numbered pages, edit the control data and run the [control generator](../build-control-reference.py) first. Keep original screenshots in the screen collection.

Use Python 3.10+, Pandoc 3 and lxml. For PDF output install ReportLab, Inkscape, Fontconfig and the DejaVu Sans family.

~~~sh
python3 scripts/manual/build.py --pdf
~~~

The default output directory is **build/manual**. Pass `--out PATH` for another directory. Omit `--pdf` to build just the single-file HTML reader and cookbook ZIP. Each build checks local article destinations, control anchors, referenced pictures and preset files. Distribute the outputs together with the matching plugin release.

## Open help

Open the HTML file in a browser. Search for a label or part of a description. Escape clears the search. F1 opens a related numbered screen, or the function list when already on a screen. Bookmarks can link to a specific page or numbered control. For example, append `#help/filter/7` for Filter Cutoff or `#help/play/1` for Play Power. Use the screen ID and one-based control number from [controls.json](../../docs/usermanual/controls/controls.json).

## Languages

English is the source. Use `--lang hu` for Hungarian reader navigation. Add translated Markdown under **docs/usermanual/locales/hu** with the original relative paths, retaining link targets and anchors. Pages without a translation use the English text. Keep the chapter numbers and reference section intact. Use a separate output directory for each language.

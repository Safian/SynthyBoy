#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""usage: python3 scripts/render-recipe.py OUT.png MODULE:FUNCTION 'JSON-KWARGS' [--then MODULE:FUNCTION 'JSON-KWARGS']...
Calls one picture recipe of a component (e.g. components.native.button.button:action_art '{"text": "BACK", "height": 56}') and saves the picture it returns as OUT.png.
Each --then calls a further function with the picture so far as its first argument (e.g. --then components.native.button.button:in_slot '{"size": [96, 56]}').
A JSON list value becomes a tuple. For trying a recipe against a skin picture: compare with scripts/skin-picture-diff.py. Prints one line; exit 1 when the recipe returns no picture."""
import argparse
import importlib
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))


def call(spec, kwargs, *first):
    module, _, function = spec.partition(":")
    kwargs = {key: tuple(value) if isinstance(value, list) else value for key, value in json.loads(kwargs).items()}
    return getattr(importlib.import_module(module), function)(*first, **kwargs)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out")
    parser.add_argument("recipe")
    parser.add_argument("kwargs")
    parser.add_argument("--then", nargs=2, action="append", default=[], metavar=("RECIPE", "KWARGS"))
    args = parser.parse_args()
    picture = call(args.recipe, args.kwargs)
    for recipe, kwargs in args.then:
        picture = call(recipe, kwargs, picture)
    if isinstance(picture, tuple):   # a recipe that returns (image, pen)
        picture = picture[0]
    if not hasattr(picture, "save"):
        print(f"render-recipe: {args.recipe} returned no picture ({type(picture).__name__})")
        return 1
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    picture.save(args.out)
    print(f"render-recipe: {picture.width}x{picture.height} -> {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

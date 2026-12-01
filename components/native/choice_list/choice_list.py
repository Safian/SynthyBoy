# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""CHOICE LIST POPUPS: one list popup definition per title, and the openers that name it.

The host draws the title bar of a list popup from the NAME of the handle the popup's `MenuOverlay` binds. The plugin cannot change that name at run time (XL,
2026-12-01: Show Overlay opens the popup with the name the host cached before the change), but a skin handle can carry a literal name: `WithName[TITLE]/Parameter 3871`
(measured on the XL: the title bar shows TITLE and a tap beside the drawer still closes the popup). So every title gets its own popup, a copy of `nativeListOverlay`:

  * `nativeListOverlay_<slug>`  the popup of the title (the `MenuOverlay` `Data` remap is `WithName[<TITLE>]/Parameter 3871`), appended after `nativeListOverlay`;
  * `<opener>__<slug>`          a copy of the opener definition whose `Show Overlay` actions name that popup, placed after the opener it copies (the opener itself stays the
                                 generic one: its popup is `nativeListOverlay`, the SELECT fallback);
  * every opener INSTANCE in the skin (the definitions and the hand-placed files) is retyped to the variant of its title.

The titles are `titles.json` (one table: `slots` by the Data handle of the opener, `openers` for openers whose Data is an alias). The same table is checked against the
C++ side by shell-mpc/tests/choice_list_host.cpp. Nothing else in the skin names a popup: the plugin keys on no overlay name.

`retitle_popups` is the registry's `transform` of the component (scripts/sync-skin-from-components.py): it runs after every generator on the whole skin, so the
definitions the other components generate keep their generic openers in their own code and are retyped here, and a second run changes nothing.
"""
import copy
import json
import re
from pathlib import Path

COMPONENT_DIR = Path(__file__).resolve().parent
TITLES = COMPONENT_DIR / "titles.json"

BASE_POPUP = "nativeListOverlay"
POPUP_PREFIX = BASE_POPUP + "_"
VARIANT_SEPARATOR = "__"
LEGACY_POPUPS = ("nativeListOverlaySource",)   # replaced by `nativeListOverlay_source` (title SOURCE)
POPUP_HANDLE = "Parameter 3871"                # "Choice List Open": the handle the popup binds (it has replacementStrings, so the host closes the popup at a tap beside)
TITLE_PATTERN = re.compile(r"^[A-Z0-9 +\-]{1,31}$")


def load_titles():
    return json.loads(TITLES.read_text(encoding="utf-8"))


def slug_of(title):
    return re.sub(r"[^a-z0-9]+", "_", title.lower()).strip("_")


def check_titles(table):
    """The rules of the title table (the C++ test applies the length rule too); returns the problems as text."""
    problems = []
    limit = table["maxLength"]
    seen = {}
    values = list(table["slots"].items()) + list(table["openers"].items())
    for name, title in values:
        if title is None:
            continue
        if len(title) > limit or not TITLE_PATTERN.match(title):
            problems.append(f"title of {name}: {title!r} is longer than {limit} characters or holds a character outside A-Z 0-9 space + -")
            continue
        other = seen.setdefault(slug_of(title), title)
        if other != title:
            problems.append(f"titles {other!r} and {title!r} share the slug {slug_of(title)!r}")
    return problems


def _get(obj, key):
    return next(value for k, value in obj if k == key)


def _put(obj, key, value):
    for index, (k, _) in enumerate(obj):
        if k == key:
            obj[index] = (key, value)
            return
    raise KeyError(key)


def _definitions(data):
    return _get(_get(data, "componentDefinitions"), "localComponentDefinitions")


def _actions(definition):
    for k, value in definition:
        if k == "actions":
            return value
    return []


def _show_overlay_actions(definition):
    return [action for action in _actions(definition) if dict(action).get("handler") == "Show Overlay"]


def _walk(node, visit):
    """Calls visit(instance) for every skin instance (an object with `componentData` and `handle remapping`) below `node`."""
    if isinstance(node, list) and node and all(isinstance(pair, tuple) and len(pair) == 2 for pair in node):   # an Obj
        keys = [k for k, _ in node]
        if "componentData" in keys:
            visit(node)
        for _, value in node:
            _walk(value, visit)
    elif isinstance(node, list):
        for value in node:
            _walk(value, visit)


def _instance_type(instance):
    return dict(_get(instance, "componentData")).get("type")


def _data_remap(instance):
    for k, remap in instance:
        if k == "handle remapping":
            for entry in _get(remap, "map"):
                if _get(entry, "key") == "Data":
                    return _get(entry, "value")
    return None


def _set_type(instance, new_type):
    component = _get(instance, "componentData")
    _put(component, "type", new_type)


def resolve_title(table, enclosing, opener, instance):
    """(found, title) of an opener instance: the literal `Parameter N` of its Data remap in `slots`, else `enclosing/opener`, else `opener` in `openers`."""
    data = _data_remap(instance)
    match = re.search(r"Parameter (\d+)$", data) if isinstance(data, str) else None
    if match and match.group(1) in table["slots"]:
        return True, table["slots"][match.group(1)]
    for key in (f"{enclosing}/{opener}", opener):
        if key in table["openers"]:
            return True, table["openers"][key]
    return False, None


def retitle_popups(files):
    """Generates the popups, the opener variants and retypes the instances. `files`: {file name: skin data (skin-format Obj)}; mutates it. Raises SystemExit
    when an opener instance has no entry in titles.json."""
    table = load_titles()
    problems = check_titles(table)
    if problems:
        raise SystemExit("choice_list: titles.json: " + "; ".join(problems))

    # 1. the definitions by key; drop what an earlier run generated (popups, variants, the retired source popup) and remember each variant's opener
    where = {}
    for name, data in files.items():
        if "componentDefinitions" in dict(data):
            for item in _definitions(data):
                where[_get(item, "key")] = name
    generated = {key for key in where if key.startswith(POPUP_PREFIX) or key in LEGACY_POPUPS
                 or (VARIANT_SEPARATOR in key and key.rpartition(VARIANT_SEPARATOR)[0] in where)}
    base_of = {key: key.rpartition(VARIANT_SEPARATOR)[0] for key in generated if VARIANT_SEPARATOR in key and not key.startswith(POPUP_PREFIX)}
    popup_template = None
    definitions = {}
    for name, data in files.items():
        if "componentDefinitions" not in dict(data):
            continue
        items = _definitions(data)
        kept = []
        for item in items:
            key = _get(item, "key")
            if key in generated:
                continue
            kept.append(item)
            definitions[key] = (name, item)
            if key == BASE_POPUP:
                popup_template = _get(item, "value")
        items[:] = kept
    if popup_template is None:
        raise SystemExit(f"choice_list: the base popup {BASE_POPUP} is missing")

    # 2. the generic openers: a definition whose Show Overlay actions name the base popup
    openers = {key for key, (_, item) in definitions.items()
               if any(dict(action).get("additionalData") == BASE_POPUP for action in _show_overlay_actions(_get(item, "value")))}

    # 3. retype every instance of an opener (or of a variant a former run left behind) to the variant of its title; collect the (opener, title) pairs
    needed = {}   # (opener, title) -> the variant key
    missing = []

    def retype(enclosing):
        def visit(instance):
            kind = _instance_type(instance)
            opener = base_of.get(kind, kind)
            if opener not in openers:
                return
            found, title = resolve_title(table, enclosing, opener, instance)
            if not found:
                missing.append(f"{enclosing}: {dict(_get(instance, 'componentData')).get('name')!r} ({opener}, Data {_data_remap(instance)})")
                return
            if title is None:
                _set_type(instance, opener)
                return
            variant = f"{opener}{VARIANT_SEPARATOR}{slug_of(title)}"
            needed[(opener, title)] = variant
            _set_type(instance, variant)
        return visit

    for name, data in files.items():
        for k, value in data:
            if k == "componentDefinitions":
                for item in _definitions(data):
                    _walk(_get(item, "value"), retype(_get(item, "key")))
            else:
                _walk(value, retype("top"))
    if missing:
        raise SystemExit("choice_list: no title entry in titles.json (slots by Data handle, openers by definition) for:\n  " + "\n  ".join(missing))

    # 4. the popups of the titles in use, after the base popup; the variants after their opener
    titles = sorted({title for _, title in needed})
    popups = {}
    for title in titles:
        popup = copy.deepcopy(popup_template)
        retargeted = 0

        def retarget(instance):
            nonlocal retargeted
            remap = [r for k, r in instance if k == "handle remapping"]
            for entry in (_get(remap[0], "map") if remap else []):
                if _get(entry, "key") == "Data" and _get(entry, "value") == POPUP_HANDLE:
                    _put(entry, "value", f"WithName[{title}]/{POPUP_HANDLE}")
                    retargeted += 1
        _walk(popup, retarget)
        if retargeted != 1:
            raise SystemExit(f"choice_list: {BASE_POPUP} binds {POPUP_HANDLE} {retargeted} times, expected the MenuOverlay once")
        popups[title] = [("key", f"{POPUP_PREFIX}{slug_of(title)}"), ("value", popup)]
    popup_file, _ = definitions[BASE_POPUP]
    items = _definitions(files[popup_file])
    at = next(i for i, item in enumerate(items) if _get(item, "key") == BASE_POPUP) + 1
    items[at:at] = [type(items[0])(popups[title]) for title in titles]

    for opener in sorted({o for o, _ in needed}):
        file_name, _ = definitions[opener]
        items = _definitions(files[file_name])
        at = next(i for i, item in enumerate(items) if _get(item, "key") == opener) + 1
        variants = []
        for (base, title), variant in sorted(needed.items(), key=lambda pair: pair[1]):
            if base != opener:
                continue
            definition = copy.deepcopy(_get(definitions[opener][1], "value"))
            for action in _show_overlay_actions(definition):
                _put(action, "additionalData", f"{POPUP_PREFIX}{slug_of(title)}")
            variants.append(type(items[0])([("key", variant), ("value", definition)]))
        items[at:at] = variants

#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Validate the factory content delivered with SynthyBoy against its manifests."""

import argparse
import hashlib
import json
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MANIFEST_NAME = "contentpack.json"
IGNORED_NAMES = {".DS_Store", "Thumbs.db", "desktop.ini"}
CHUNK = 1 << 20


class PackError(Exception):
    pass


# A small JSON-schema validator (the keywords schemas/contentpack.schema.json uses; stdlib only).
ANNOTATIONS = {"$schema", "$id", "$defs", "title", "description", "default", "examples", "$comment"}
SUPPORTED = {"type", "required", "enum", "const", "pattern", "properties", "additionalProperties", "items",
             "minimum", "minLength", "maxLength", "minItems", "$ref"}


def type_ok(value, name):
    if name == "object":
        return isinstance(value, dict)
    if name == "array":
        return isinstance(value, list)
    if name == "string":
        return isinstance(value, str)
    if name == "boolean":
        return isinstance(value, bool)
    if name == "null":
        return value is None
    if name == "integer":
        return isinstance(value, int) and not isinstance(value, bool) or (isinstance(value, float) and value.is_integer())
    if name == "number":
        return isinstance(value, (int, float)) and not isinstance(value, bool)
    raise ValueError("unsupported type in schema: %r" % name)


def resolve(root, ref):
    if not ref.startswith("#/"):
        raise ValueError("only local $ref is supported: %r" % ref)
    node = root
    for part in ref[2:].split("/"):
        node = node[part.replace("~1", "/").replace("~0", "~")]
    return node


def validate(value, schema, root, path, errors):
    if isinstance(schema, bool):
        if not schema:
            errors.append("%s: not allowed" % path)
        return
    for key in schema:
        if key not in SUPPORTED and key not in ANNOTATIONS:
            raise ValueError("unsupported content-pack schema keyword: %r" % key)

    if "$ref" in schema:
        validate(value, resolve(root, schema["$ref"]), root, path, errors)

    if "type" in schema:
        types = schema["type"] if isinstance(schema["type"], list) else [schema["type"]]
        if not any(type_ok(value, t) for t in types):
            errors.append("%s: expected type %s, got %s" % (path, "/".join(types), type(value).__name__))
            return

    if "enum" in schema and value not in schema["enum"]:
        errors.append("%s: %r is not one of %r" % (path, value, schema["enum"]))
    if "const" in schema and value != schema["const"]:
        errors.append("%s: must be %r" % (path, schema["const"]))

    if isinstance(value, str):
        if "pattern" in schema and re.search(schema["pattern"], value) is None:
            errors.append("%s: %r does not match %s" % (path, value, schema["pattern"]))
        if "minLength" in schema and len(value) < schema["minLength"]:
            errors.append("%s: shorter than %d" % (path, schema["minLength"]))
        if "maxLength" in schema and len(value) > schema["maxLength"]:
            errors.append("%s: longer than %d" % (path, schema["maxLength"]))

    if isinstance(value, (int, float)) and not isinstance(value, bool):
        if "minimum" in schema and value < schema["minimum"]:
            errors.append("%s: %r is below %r" % (path, value, schema["minimum"]))

    if isinstance(value, dict):
        for name in schema.get("required", []):
            if name not in value:
                errors.append("%s: missing required property %r" % (path, name))
        props = schema.get("properties", {})
        for name, sub in props.items():
            if name in value:
                validate(value[name], sub, root, "%s.%s" % (path, name), errors)
        extra = schema.get("additionalProperties", True)
        for name in value:
            if name not in props:
                if extra is False:
                    errors.append("%s: unexpected property %r" % (path, name))
                elif isinstance(extra, dict):
                    validate(value[name], extra, root, "%s.%s" % (path, name), errors)

    if isinstance(value, list):
        if "minItems" in schema and len(value) < schema["minItems"]:
            errors.append("%s: fewer than %d items" % (path, schema["minItems"]))
        if "items" in schema:
            for i, item in enumerate(value):
                validate(item, schema["items"], root, "%s[%d]" % (path, i), errors)


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            block = f.read(CHUNK)
            if not block:
                break
            h.update(block)
    return h.hexdigest()


def schema_errors(manifest, label):
    schema = json.loads((ROOT / "schemas" / "contentpack.schema.json").read_text(encoding="utf-8"))
    errors = []
    validate(manifest, schema, schema, label, errors)
    return errors


def safe_relative_path(path):
    """True for a plain relative path that stays inside the pack (no '..', no absolute path, no backslash, no drive)."""
    if not path or path.startswith("/") or "\\" in path or "\x00" in path or re.match(r"^[A-Za-z]:", path):
        return False
    parts = path.split("/")
    return all(p not in ("", ".", "..") for p in parts)


def list_pack_files(directory):
    """Relative posix paths of every regular file below directory except the manifest and OS noise files."""
    found = []
    for dirpath, dirnames, filenames in os.walk(directory):
        dirnames[:] = sorted(d for d in dirnames if d not in IGNORED_NAMES)
        for name in filenames:
            if name in IGNORED_NAMES or name == MANIFEST_NAME and Path(dirpath) == Path(directory):
                continue
            full = Path(dirpath) / name
            if full.is_symlink() or not full.is_file():
                raise PackError("%s: not a regular file (symbolic links and special files are not allowed in a pack)" % full)
            found.append(full.relative_to(directory).as_posix())
    return sorted(found)


def read_manifest(directory):
    path = Path(directory) / MANIFEST_NAME
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        raise PackError("cannot read %s: %s" % (path, e))


def check_manifest_content(manifest, label):
    """Schema + the rules the schema cannot express (unique, safe paths)."""
    errors = schema_errors(manifest, label)
    seen = set()
    for entry in manifest.get("files", []) if isinstance(manifest, dict) else []:
        if not isinstance(entry, dict) or not isinstance(entry.get("path"), str):
            continue
        p = entry["path"]
        if not safe_relative_path(p):
            errors.append("%s: unsafe file path %r" % (label, p))
        if p == MANIFEST_NAME:
            errors.append("%s: the manifest must not list itself" % label)
        if p in seen:
            errors.append("%s: file listed twice: %r" % (label, p))
        seen.add(p)
    return errors


def verify_directory(directory, manifest=None):
    """Returns a list of problems; empty means the directory is exactly the pack its contentpack.json describes."""
    directory = Path(directory)
    manifest = manifest if manifest is not None else read_manifest(directory)
    errors = check_manifest_content(manifest, "contentpack(%s)" % directory.name)
    if errors:
        return errors
    listed = {}
    for entry in manifest["files"]:
        listed[entry["path"]] = entry
        full = directory / entry["path"]
        if not full.is_file():
            errors.append("missing file: %s" % entry["path"])
            continue
        if "size" in entry and full.stat().st_size != entry["size"]:
            errors.append("size mismatch for %s: manifest %d, file %d" % (entry["path"], entry["size"], full.stat().st_size))
        actual = sha256_file(full)
        if actual != entry["sha256"]:
            errors.append("checksum mismatch for %s: manifest %s, file %s" % (entry["path"], entry["sha256"], actual))
    for path in list_pack_files(directory):
        if path not in listed:
            errors.append("file not listed in %s: %s" % (MANIFEST_NAME, path))
    return errors


def preset_reference_errors(packs):
    """Every file a preset names must be listed, under that path and checksum, in one of the given packs with that id."""
    files = {}
    for pack in packs:
        manifest = read_manifest(pack)
        files[manifest["id"]] = {entry["path"]: entry["sha256"] for entry in manifest["files"]}
    errors = []

    def walk(value, label):
        if isinstance(value, list):
            for item in value:
                walk(item, label)
        elif isinstance(value, dict):
            if value.get("pack") and value.get("file"):
                known = files.get(value["pack"])
                if known is None:
                    errors.append("%s: pack %s is not part of the content" % (label, value["pack"]))
                elif value["file"] not in known:
                    errors.append("%s: %s is not a file of %s" % (label, value["file"], value["pack"]))
                elif value.get("sha256") != known[value["file"]]:
                    errors.append("%s: the checksum of %s differs from the file in %s" % (label, value["file"], value["pack"]))
            for item in value.values():
                walk(item, label)

    for pack in packs:
        for preset in sorted(Path(pack).rglob("*.sbpreset")):
            walk(json.loads(preset.read_text(encoding="utf-8")).get("state", {}).get("content", {}), preset.name)
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("packs", type=Path, nargs="+")
    args = parser.parse_args()
    errors = []
    for pack in args.packs:
        try:
            errors.extend(verify_directory(pack))
        except (OSError, ValueError, PackError) as exc:
            errors.append(str(exc))
    if not errors:
        errors = preset_reference_errors(args.packs)
    for error in errors:
        print(error, file=sys.stderr)
    return int(bool(errors))


if __name__ == "__main__":
    sys.exit(main())

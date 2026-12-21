#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Exercise an installed SynthyBoy editor on an MPC XL or Key 61."""
import argparse
from contextlib import nullcontext
import importlib
import hashlib
import json
import math
import os
import re
import shlex
import sys
import time
from pathlib import Path

from PIL import ImageStat

from device import NoOverlayPlane, Unavailable, is_select_drawer, navigate, recognise, recognise_word, screen_workflow, wait_until
from shard import MODELS, add_shard, hardware_device, selected
from inventory import function_key, inventory, locate
from screen_capture import DEVICES, baked_oscillator, directory_lock


def write(path, value):
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(json.dumps(value, indent=2, ensure_ascii=False) + "\n")
    tmp.replace(path)


def safe(name):
    return re.sub(r"[^A-Za-z0-9_.-]", "_", name)[:100]


NATIVE_ROW = re.compile(r"env[1-6]|lfo(?:[1-9]|10)|filter(?:[12]|note|velo)|oscnoise")


def native_row(controls, view, image):
    """Check native controls in the first primary frame, including dimmed dials."""
    def contrast(box):
        return ImageStat.Stat(image.crop(box).convert("L")).stddev[0]

    if view in ("filternote", "filtervelo", "oscnoise"):
        if view == "oscnoise":
            # The left edge can be blank even with the power button partly visible.
            (power,) = [c["rect"] for c in controls if c["view"] == view and c["id"].endswith("/Noise Header/Power")]
            x, y, _, h = power
            row = [(0, y, x, h)]
        else:
            row = sorted({tuple(c["rect"]) for c in controls
                          if c["view"] == view and c["type"].startswith("curveEditNumber")})
            if len(row) != 6:
                raise AssertionError(f"{view}: expected six curve fields, got {row}")
        levels = {x: round(contrast((x, y, x+w, y+h)), 2) for x, y, w, h in row}
        return {"contrast_by_x": levels, "missing": [r for r in row if levels[r[0]] < 3]}

    knobs = {tuple(c["rect"]) for c in controls if c["view"] == view and c["type"] == "Knob"}
    bottom = max((r[1] for r in knobs), default=None)
    row = sorted(r for r in knobs if r[1] == bottom)
    expected = 7 if view.startswith("lfo") else 9
    if len(row) != expected:
        raise AssertionError(f"{view}: expected {expected} lower dial positions in TUI, got {row}")

    # Sample the four inner quadrants separately. A surviving label, arc or
    # divider alone must not count. Even the OFF skin exceeds 5 in each.
    levels = {x: round(min(contrast((x+i*w//4, y+j*h//4, x+(i+1)*w//4, y+(j+1)*h//4))
                           for i in (1, 2) for j in (1, 2)), 2) for x, y, w, h in row}
    if view.startswith("filter"):
        # Five shared locations plus Formant MIX or VAR and BLEND.
        # Comb adds a final BLEND. Its title also identifies a missing dial.
        def occupied(rect):
            x, y, w, h = rect
            return levels[x] >= 3 or contrast((x+w//4, y-h//3, x+3*w//4, y-h//8)) >= 3

        if occupied(row[-1]):
            row = row[:5] + row[6:]
        elif occupied(row[5]):
            row = row[:6]
        else:
            row = row[:5] + row[6:8]
    return {"contrast_by_x": levels, "missing": [r for r in row if levels[r[0]] < 3]}


def differences(before, after):
    if before.keys() != after.keys():
        raise AssertionError("parameter set changed across snapshots")
    return {k: [before[k], v] for k, v in after.items() if before[k] != v}


def snapshot_mode(case):
    steps = case.get("steps", []) + case.get("restore", [])
    if any("display" in spec for spec in steps):
        return "display"
    for spec in steps:
        if "vst" in spec or (spec["op"] in ("tap", "drag") and isinstance(spec.get("control"), list)):
            return "vst"
    for spec in steps:
        if spec["op"] in ("snapshot", "qlink", "wheel") or any(key in spec for key in ("target", "if_changed", "if_value")):
            return "engine"
    return None


def snapshot_errors(device, modes):
    if not modes:
        return {}
    try:
        device.params()
    except Unavailable as error:
        return {mode: str(error) for mode in modes}
    errors = {}
    if "display" in modes:
        try:
            device.snapshot(display=True)
            return errors
        except Unavailable as error:
            errors["display"] = str(error)
    if "vst" in modes:
        try:
            device.snapshot(vst=True)
        except Unavailable as error:
            errors["vst"] = str(error)
    return errors


class Runner:
    def __init__(self, args, tabs, controls, device, *, assigned_views=None):
        self.args, self.tabs, self.controls, self.dev = args, tabs, controls, device
        self.assigned_controls = [c for c in controls if assigned_views is None or c["view"] in assigned_views]
        self.out = args.out
        self.results = []
        self.passed_controls = set()
        self.pid = None

    def event(self, event, **data):
        with (self.out / "events.jsonl").open("a") as f:
            f.write(json.dumps(dict(local_unix_s=time.time(), event=event, **data), ensure_ascii=False) + "\n")

    def capture(self, tag):
        tag = safe(tag)
        before = self.dev.status() if self.args.capture_overlay else None
        image = self.dev.image()
        self.primary_time = time.monotonic()
        image.save(self.out / (tag + ".png"))
        if self.args.capture_overlay:
            try:
                overlay = self.dev.overlay()
                self.dev.compose(image, overlay).save(self.out / (tag + ".composite.png"))
                overlay.getchannel("A").save(self.out / (tag + ".alpha.png"))
            except NoOverlayPlane as error:
                # A settled oscillator has already drawn into the host buffers.
                after = self.dev.status()
                if is_select_drawer(image):
                    self.event("host_drawer", tag=tag)
                elif before.get("view") == after.get("view") and all(map(baked_oscillator, (before, after))):
                    self.event("baked_oscillator", tag=tag, view=after["view"])
                else:
                    self.event("overlay_unavailable", tag=tag, reason=str(error))
                    raise
                image.save(self.out / (tag + ".composite.png"))
            except (Unavailable, RuntimeError, ValueError, OSError) as error:
                self.event("overlay_unavailable", tag=tag, reason=str(error))
                raise Unavailable(f"DRM capture incomplete for {tag}: {error}") from error
        status = self.dev.status()
        write(self.out / (tag + ".status.json"), status)
        return image, status

    def boot(self):
        self.dev.require_helpers(self.args.capture_overlay)
        remote = self.dev.remote("sha256sum " + shlex.quote(self.args.remote_tui)).decode().split()
        expected = hashlib.sha256(self.args.tui.read_bytes()).hexdigest()
        if not remote or expected != remote[0]:
            raise ValueError("installed TUI hash differs from the local inventory")
        self.pid = self.dev.remote("pidof MPC").decode().strip()
        if not self.pid:
            raise Unavailable("MPC application is not running")
        self.dev.status()
        self.event("begin", device=self.args.device, tui_sha256=expected, pid=self.pid)

    def alive(self):
        if self.dev.remote("pidof MPC").decode().strip() != self.pid:
            raise AssertionError("MPC application restarted during the test")

    def enter(self, view):
        self.alive()  # never navigate a replacement host after a concurrent install
        return navigate(self.dev, self.tabs, view)

    def root(self, view):
        state = self.enter(view)
        expected = "0" if view == "play1" else "1"
        if state.get("ui_depth") != expected:
            self.enter("env1" if view == "play1" else "play1")
            state = self.enter(view)
        if state.get("state") != "visible" or state.get("ui_depth") != expected:
            raise Unavailable(f"{view} root unavailable: {state.get('state')}, depth={state.get('ui_depth')}")
        # A footer transition can report the requested tab before the host
        # finishes changing pages. Confirm a fresh sample before using its controls.
        return wait_until(self.dev.status, lambda now: now.get("view") == view
                          and now.get("ui_depth") == expected and now.get("state") == "visible"
                          and now.get("list") != "open", time.monotonic() + 3,
                          lambda now: Unavailable(f"{view} not confirmed: {now.get('view')}"))

    def fixture(self, case):
        if case in ("mod.route-details", "route.mod.delete-cancel"):
            state = self.dev.params()
            if not any(value and state.get(key.rsplit(".", 1)[0] + ".destination")
                       for key, value in state.items() if re.fullmatch(r"mod[0-9]+\.source", key)):
                raise Unavailable("requires a populated Mod route")
        if case.startswith("route.fx.select-slot-"):
            values = self.dev.snapshot(vst=True)["vst"]
            for index in (1, 2):
                path = f"fx/FX Native Surface/Chain row/Tile {index}/select"
                target = locate(self.controls, "fx", path, None)
                if not target["gates"]:
                    raise Unavailable(f"no visibility evidence for {path}")
                visible_target([target], values)

    def disabled_osc_readouts(self, view, image):
        from disabled import OSC, candidates, gate_state, native_fields, read_value, verify_art
        state = self.dev.snapshot(display=True)
        if state["engine"].get(OSC[view][1]) != 0:
            raise AssertionError("active oscillator editor has no readable native text")
        values, frames = {}, []
        for row in candidates(self.args.tui):
            if row["view"] != view or row["rect"][1] < 210 or not row["values"]:
                continue
            if gate_state(row["gates"], state["vst"]) is not True:
                continue
            for box, expected in native_fields(row, state):
                try:
                    values[tuple(box)] = read_value(image, box, expected)
                except AssertionError:
                    continue
            for art in row["art"]:
                if art["frames"] <= 1 or gate_state(art["gates"], state["vst"]) is not True:
                    continue
                try:
                    frames.append(verify_art(image, art, self.args.tui.parent, state["vst"]))
                except (AssertionError, Unavailable):
                    continue
            if len(values) >= 2 and frames:
                return list(values.values())
        raise AssertionError(f"disabled oscillator body lacks two verified native readouts and a dial frame: {values}, {frames}")

    def check_row(self, view, tag, image, status):
        if (status.get("view") != view or status.get("state") != "visible"
                or status.get("ui_depth") != "1" or status.get("list") == "open"):
            raise AssertionError(f"{tag}: native row not on requested root")
        check = native_row(self.controls, view, image)
        self.event("native_row", view=view, primary_image=tag + ".png",
                   navigation_to_capture_ms=round((self.primary_time - self.quick_start) * 1000, 1), **check)
        return check

    def quick_case(self, view):
        name = "quick." + view
        self.quick_start = time.monotonic()
        state = self.root(view)
        image, confirmed = self.capture(name)
        if state["view"] != view or confirmed["view"] != view:
            raise AssertionError(f"expected {view}, observed {confirmed['view']}")
        if NATIVE_ROW.fullmatch(view):
            check = self.check_row(view, name, image, confirmed)
            if check["missing"]:
                raise AssertionError(f"{view}: missing native controls in first capture: {check['missing']}")
        # Exclude both the host footer and top menu. A plain host colour must fail.
        crop = image.crop((0, 142, 1280, 722))
        words = [r["text"].strip() for r in recognise(crop) if len(r["text"].strip()) >= 2 and float(r["conf"]) >= 45]
        if view == "macros":
            # TARGETS is visible even when all the native Macro dials are missing.
            for index in range(1, 9):
                prefix = f"macros/Macro {index} Card/"
                dials = [c for c in self.controls if c["type"] == "Knob" and c["id"].startswith(prefix)]
                if len(dials) != 1:
                    raise AssertionError(f"Macro {index}: expected one native dial, found {len(dials)}")
                x, y, w, h = dials[0]["rect"]
                contrast = ImageStat.Stat(image.crop((x, y, x+w, y+h)).convert("L")).stddev[0]
                if contrast < 1:
                    raise AssertionError(f"Macro {index}: empty native dial at {dials[0]['rect']}")
        if view in ("osca", "oscb", "oscc", "oscd", "oscnoise"):
            # The selector and POWER lamp survive a broken OFF layout. Test four body strips without the header.
            contrast = [ImageStat.Stat(image.crop((x, 230, x + 305, 726)).convert("L")).stddev[0]
                        for x in (16, 332, 648, 964)]
            if sum(s > 1 for s in contrast) < 2:
                raise AssertionError(f"empty oscillator editor body (native luminance deviations {contrast})")
            crop = image.crop((0, 210, 1280, 726)).resize((2560, 1032))
            words = [r["text"].strip() for r in recognise(crop) if r["text"].strip() and float(r["conf"]) >= 45]
            if not words:
                words = self.disabled_osc_readouts(view, image)
        if not words:
            raise AssertionError("no readable native editor text in primary framebuffer")
        self.alive()
        return {"ocr": words, "view": confirmed["view"], "primary_image": name + ".png"}

    def expect(self, spec, snapshots, result, restoring=()):
        if not any(k in spec for k in ("target", "status", "ocr", "ocr_absent", "vst", "display",
                                        "overlay_clear", "overlay_visible", "host_drawer")):
            raise ValueError("expect requires an observable")
        timeout = float(spec.get("timeout", 5))
        expected_status = spec.get("status", {})
        if expected_status:
            wait_until(self.dev.status, lambda state: all(state.get(k) == str(v) for k, v in expected_status.items()),
                       time.monotonic() + timeout,
                       lambda state: AssertionError(f"expected status {expected_status}, observed "
                                                    f"{ {key: state.get(key) for key in expected_status} }"))
        if "ocr" in spec or "ocr_absent" in spec or spec.get("host_drawer"):
            words = [word.upper() for word in spec.get("ocr", [])]
            absent = [word.upper() for word in spec.get("ocr_absent", [])]

            def normalise(text):
                # The host sometimes draws an ID without a gap that OCR can resolve.
                return re.sub(r"(?<=[A-Z])\s+(?=[0-9])", "", text)

            def matches(text):
                if text is None:
                    return False
                normalised = normalise(text)
                return all(normalise(word) in normalised for word in words) and not any(
                    normalise(word) in normalised for word in absent
                )

            def read_text():
                image = self.dev.image()
                if spec.get("host_drawer") and not is_select_drawer(image):
                    return None
                if not words and not absent:
                    return ""
                if "rect" in spec:
                    x, y, w, h = spec["rect"]
                    image = image.crop((x, y, x + w, y + h))
                scale = spec.get("ocr_scale", 1)
                ocr_image = image.resize((image.width * scale, image.height * scale)) if scale > 1 else image
                text = " ".join(r["text"].upper() for r in recognise(ocr_image) if r["text"].strip())
                if ("rect" in spec and len(words) == 1 and (image.width <= 180 or spec.get("alphabet")) and image.height <= 80
                        and words[0] not in text):
                    text += " " + recognise_word(image, spec.get("alphabet")).upper()
                return text

            result["ocr"] = wait_until(
                read_text, matches,
                time.monotonic() + timeout,
                lambda text: AssertionError(f"OCR expected {words}, forbidden {absent}, observed {text!r}"))
        for prop in ("overlay_clear", "overlay_visible"):
            if prop in spec:
                x, y, w, h = spec[prop]

                def has_alpha():
                    try:
                        alpha = self.dev.overlay().getchannel("A")
                    except NoOverlayPlane:
                        return False
                    return alpha.crop((x, y, x + w, y + h)).getbbox() is not None

                result[prop] = wait_until(has_alpha, lambda changed: changed == (prop == "overlay_visible"),
                                          time.monotonic() + timeout,
                                          lambda _: AssertionError(f"{prop} failed in {spec[prop]}"))
        if "display" in spec:
            from native_ui_params import vst_index

            expected = spec["display"]
            indices = {key: vst_index(key) for key in expected}

            def read_display():
                values = self.dev.snapshot(display=True)["display"]
                return {key: values.get(index) for key, index in indices.items()}

            result["display"] = wait_until(read_display, lambda actual: actual == expected,
                                           time.monotonic() + timeout,
                                           lambda actual: AssertionError(f"display expected {expected}, observed {actual}"))
        if "vst" in spec:
            from native_ui_params import vst_index, vst_value

            expected = spec["vst"]
            if not expected:
                raise ValueError("VST expectation requires at least one index")
            indices = {key: vst_index(key) for key in expected}
            deadline = time.monotonic() + float(spec.get("timeout", 5))
            while True:
                actual = self.dev.snapshot(vst=True)["vst"]
                for key, index in indices.items():
                    if index not in actual:
                        raise Unavailable(f"normalized VST value unavailable for {key} (index {index})")
                result["vst"] = {key: vst_value(actual, key) for key in indices}
                if all(math.isclose(result["vst"][k], float(v), abs_tol=1e-6, rel_tol=0)
                       for k, v in expected.items()):
                    break
                if time.monotonic() >= deadline:
                    raise AssertionError(f"VST expected {expected}, observed {result['vst']}")
                time.sleep(.1)
        if "target" in spec:
            target = spec["target"]
            mode = spec.get("change")
            if mode not in (None, "only", "changed", "unchanged", "restored"):
                raise ValueError("unknown change check " + mode)
            if mode is None and "value" not in spec:
                raise ValueError("parameter expectation requires value or change")
            reference = snapshots[spec.get("from", "baseline")] if mode else None
            deadline = time.monotonic() + float(spec.get("timeout", 5))
            while True:
                actual = self.dev.params()
                if target != "*" and target not in actual:
                    raise Unavailable("engine parameter unavailable: " + target)
                expected = spec.get("value")
                ok = expected is None or actual[target] == float(expected)
                if mode:
                    diff = differences(reference, actual)
                    result["engine_changes"] = diff
                    if mode == "only" and diff.keys() - {target}:
                        raise AssertionError(f"{target}: unrelated changes {diff}")
                    if mode in ("changed", "only"):
                        ok = ok and target in diff
                    else:
                        if target == "*" and mode == "restored" and diff.keys() - set(restoring):
                            raise AssertionError(f"unexpected changes during restore: {diff}")
                        ok = ok and (not diff if target == "*" else target not in diff)
                        if mode == "unchanged" and not ok:
                            raise AssertionError(f"{target}: expected unchanged, observed {diff}")
                if ok:
                    break
                if time.monotonic() >= deadline:
                    observed = result.get("engine_changes", actual.get(target))
                    raise AssertionError(f"{target}: expected {spec}, observed {observed}")
                time.sleep(.1)

    def step(self, spec, case, snapshots, result, restoring=(), *, observed_next=False):
        op = spec["op"]
        if "if_vst_changed" in spec:
            from native_ui_params import vst_value
            key = spec["if_vst_changed"]
            baseline = snapshots.get((spec.get("from", "baseline"), key))
            if baseline is None or vst_value(self.dev.snapshot(vst=True)["vst"], key) == baseline:
                result["already_restored"] = True
                return
        guarded = self.dev.params() if "if_value" in spec or "if_changed" in spec else None
        if "if_value" in spec:
            guard = spec["if_value"]
            if guarded[guard["target"]] != guard["value"]:
                result["guard_skipped"] = True
                return
        if "if_changed" in spec:
            guard = spec["if_changed"]
            base, key = snapshots[guard.get("from", "baseline")], guard["target"]
            if guarded[key] == base[key]:
                result["already_restored"] = True
                return
        if op == "snapshot":
            name = spec.get("name", "baseline")
            if "save_vst" in spec:
                from native_ui_params import vst_value
                key = spec["save_vst"]
                state = self.dev.snapshot(vst=True)
                snapshots[name] = state["engine"]
                snapshots[name, key] = vst_value(state["vst"], key)
            else:
                snapshots[name] = self.dev.params()
            write(self.out / f"{safe(case)}.{safe(name)}.params.json", snapshots[name])
        elif op == "navigate":
            self.root(spec["view"])
        elif op == "expect":
            self.expect(spec, snapshots, result, restoring)
        elif op == "capture":
            self.capture(case + "." + spec.get("name", "capture"))
        elif op in ("drag", "tap"):
            p = (spec["x"], spec["y"]) if "x" in spec and "y" in spec else None
            if "control" in spec:
                label = spec["control"]
                targets = packaged_targets(self.controls, self.dev.status()["view"], label, p)
                if isinstance(label, list):
                    control = visible_target(targets, self.dev.snapshot(vst=True)["vst"])
                else:
                    control = targets[0]
                result["control"] = control["id"]
                if not p:
                    x, y, w, h = control["rect"]
                    p = (x + w // 2, y + h // 2)
            if not p:
                raise ValueError("gesture requires coordinates or an unambiguous packaged control")
            result["point"] = p
            gesture = self.dev.send_gesture if observed_next else self.dev.gesture
            if op == "tap":
                gesture(*p, **({"hold": spec["hold"]} if "hold" in spec else {}))
            else:
                gesture(*p, spec.get("dx", 0), spec.get("dy", 0), spec.get("duration", 350))
        elif op in ("qlink", "wheel", "save_reload"):
            module = "cases_project" if op == "save_reload" else "cases_q"
            try:
                adapter = importlib.import_module(module)
            except ModuleNotFoundError as error:
                if error.name != module:
                    raise
                raise Unavailable(f"{op} requires a verified XL adapter") from error
            project = {}
            if op == "save_reload":
                project = {"source_project": self.args.source_project, "fixture_project": self.args.fixture_project}
            result["adapter_result"] = adapter.run(
                self.dev, spec, lambda step: self.step(step, case, snapshots, {}), self.out, **project,
            )
        else:
            raise ValueError("unknown operation " + op)
        self.alive()

    def run_case(self, case):
        case_id = case["id"]
        record = {"id": case_id, "view": case["view"], "status": "NOT_RUN", "steps": [], "restore": []}
        self.results.append(record)
        snaps, verified = {}, set()
        mutation_attempted = False

        def phase(key):
            nonlocal mutation_attempted
            pending = set()
            restoring = {}
            steps = case.get(key, [])
            for i, spec in enumerate(steps):
                result = {"spec": spec, "local_unix_s": time.time()}
                record[key].append(result)
                self.event("step", case=case_id, phase=key, spec=spec)
                if key == "restore" and "if_changed" in spec:
                    guard = spec["if_changed"]
                    restoring.setdefault(guard.get("from", "baseline"), set()).add(guard["target"])
                following = steps[i + 1] if i + 1 < len(steps) else {}
                observed_next = (following.get("op") == "expect" and following.get("change") != "unchanged"
                                 and not any(k in following for k in ("if_changed", "if_value", "if_vst_changed")))
                if key == "steps" and spec["op"] in ("tap", "drag", "wheel", "qlink", "save_reload"):
                    mutation_attempted = True
                try:
                    self.step(spec, case_id, snaps, result, restoring.get(spec.get("from", "baseline"), ()),
                              observed_next=observed_next)
                except AssertionError as error:
                    if (key == "steps" and not mutation_attempted and spec["op"] == "expect"
                            and case_id in ("macros.name-cancel-edit", "macros.target-count-and-drawer",
                                            "mod.slot-create-edit-delete", "oscb.sample-family.current-source-folder")):
                        raise Unavailable(f"starting fixture mismatch: {error}") from error
                    raise
                if result.get("control"):
                    pending = {result["control"]}
                elif spec["op"] in ("navigate", "tap", "drag"):
                    pending.clear()
                if spec["op"] == "expect" and key == "steps":
                    verified.update(pending)
                    pending.clear()
                result["status"] = "PASS"
        try:
            self.root(case["view"])
            self.fixture(case_id)
            phase("steps")
            if not any(s["spec"]["op"] == "expect" for s in record["steps"]):
                raise Unavailable("case has no independent functional oracle")
            record["status"] = "PASS"
        except Exception as e:
            record.update(status="NOT_RUN" if isinstance(e, Unavailable) else "FAIL", error=str(e))
        finally:
            try:
                self.capture(case_id + ".after")
            except Exception as e:
                record.update(status="FAIL", capture_error=str(e))
            try:
                if mutation_attempted:
                    phase("restore")
                state = self.dev.status()
                view = state.get("view")
                on_root = (record["status"] == "PASS" and view in self.tabs
                           and state.get("state") == "visible" and state.get("list") != "open"
                           and state.get("ui_depth") == ("0" if view == "play1" else "1")
                           and state.get("page_top") == "0")
                if not on_root:
                    self.root("play1")
                self.alive()
            except Exception as e:
                record.update(status="FAIL", recovery_error=str(e))
            if record["status"] == "PASS":
                self.passed_controls.update(verified)
            self.save()

    def save(self):
        ids = {c["id"] for c in self.assigned_controls}
        functions = {function_key(c) for c in self.assigned_controls}
        verified = self.passed_controls & ids
        reached = {function_key(c) for c in self.assigned_controls if c["id"] in verified}
        write(self.out / "results.json", self.results)
        write(self.out / "coverage.json", {"packaged_controls": len(ids), "verified": sorted(verified),
              "unverified": sorted(ids - verified),
              "distinct_host_commands_by_tab": len(functions), "verified_commands": sorted(reached),
              "unverified_commands": sorted(functions - reached),
              "semantic_cases": {r["id"]: r["status"] for r in self.results}})


def packaged_targets(controls, view, label, point):
    if isinstance(label, str):
        return [locate(controls, view, label, point)]
    if not isinstance(label, list) or not label or len(set(label)) != len(label):
        raise ValueError(f"{view}: expected distinct control variants")
    targets = [locate(controls, view, path, point) for path in label]
    for path, target in zip(label, targets):
        if target["id"] != path or target.get("passive") or not target["gates"]:
            raise ValueError(f"{path}: expected an exact active control with visibility gates")
    return targets


def visible_target(targets, values):
    from disabled import gate_state
    states = [gate_state(c["gates"], values) for c in targets]
    if None in states or states.count(True) != 1:
        raise Unavailable(f"cannot identify one visible control: {list(zip([c['id'] for c in targets], states))}")
    return targets[states.index(True)]


def validate_cases(cases, tabs, controls):
    from native_ui_params import vst_index

    errors, seen = [], set()
    for case in cases:
        case_id = case.get("id")
        if not case_id or case_id in seen or case.get("view") not in tabs:
            errors.append(f"{case_id}: invalid identity or initial view")
            continue
        seen.add(case_id)
        view = case["view"]
        for step in case["steps"] + case.get("restore", []):
            try:
                op = step["op"]
                if "ocr_scale" in step and (not ({"ocr", "ocr_absent"} & step.keys())
                                            or type(step["ocr_scale"]) is not int or step["ocr_scale"] < 1):
                    raise ValueError("ocr_scale requires OCR and a positive integer")
                if "hold" in step and (op != "tap" or type(step["hold"]) is not int or not 100 <= step["hold"] <= 3000):
                    raise ValueError("tap hold must be an integer from 100 to 3000 ms")
                if step.get("ocr_absent") and not (step.get("ocr") or step.get("status")):
                    raise ValueError("ocr_absent requires positive OCR or status evidence")
                for field in ("save_vst", "if_vst_changed"):
                    if field in step:
                        vst_index(step[field])
                for key in step.get("vst", {}):
                    vst_index(key)
                if "display" in step:
                    if not step["display"] or not all(isinstance(value, str) for value in step["display"].values()):
                        raise ValueError("display expectation requires named text values")
                    for key in step["display"]:
                        vst_index(key)
                if op == "navigate":
                    view = step["view"]
                    if view not in tabs: raise ValueError(f"unknown view {view}")
                elif op == "expect" and "view" in step.get("status", {}):
                    view = step["status"]["view"]
                elif op in ("drag", "tap") and "control" in step:
                    point = (step["x"], step["y"]) if "x" in step and "y" in step else None
                    packaged_targets(controls, view, step["control"], point)
                elif op not in ("drag", "tap", "expect", "capture", "snapshot", "qlink", "wheel", "save_reload"):
                    raise ValueError(f"unknown op {op}")
            except (KeyError, ValueError) as error:
                errors.append(f"{case_id}: {error}")
    return errors


def project_name(value):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9 _-]{0,62}[A-Za-z0-9]|[A-Za-z0-9]", value):
        raise argparse.ArgumentTypeError("use a project base name without the .xpj extension or directories")
    return value


def cli():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--suite", choices=("inventory", "quick", "full"), required=True)
    parser.add_argument("--tui", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--host")
    parser.add_argument("--capture-overlay", action="store_true", help="also save DRM alpha and the reconstructed display")
    parser.add_argument("--tool-dir", default=None)
    parser.add_argument("--remote-tui", default=None)
    parser.add_argument("--cases", type=Path, action="append", help="replace the bundled case catalogs; repeat to combine catalogs")
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--no-lock", action="store_true", help="use only when the caller holds the shared device lock")
    parser.add_argument("--case-id", action="append", help="run only these configured cases")
    parser.add_argument("--source-project", type=project_name, help="original XL project for the optional save and reload case")
    parser.add_argument("--fixture-project", type=project_name, help="matching Main-mode XL project for the optional case")
    add_shard(parser)
    args = parser.parse_args()
    model = MODELS[args.device]
    views = selected(args, parser)
    args.remote_tui = args.remote_tui or model.tui
    if args.source_project or args.fixture_project:
        if not (args.suite == "full" and args.device == "xl" and args.source_project and args.fixture_project):
            parser.error("project testing requires the XL full suite and both project names")
        if args.source_project.casefold() == args.fixture_project.casefold():
            parser.error("the source and fixture must be different projects")
    args.out.mkdir(parents=True, exist_ok=True)
    if any((args.out / p).exists() for p in ("inventory.json", "results.json", "events.jsonl")):
        parser.error("use a new output directory to preserve prior evidence")
    tabs, controls = inventory(args.tui)
    assigned = [control for control in controls if control["view"] in views]
    write(args.out / "inventory.json", {"tui_sha256": hashlib.sha256(args.tui.read_bytes()).hexdigest(),
                                         "tabs": tabs, "device":args.device, "assigned_views":views, "controls": assigned})
    cases = []
    if args.suite == "full":
        core = Path(__file__).with_name("cases.json")
        catalogs = args.cases or [core]
        if not args.cases:
            for name in ("cases_noise.json", "cases_lfo_voice.json"):
                sibling = core.with_name(name)
                if sibling.is_file():
                    catalogs.append(sibling)
        for catalog in catalogs:
            cases.extend(json.loads(catalog.read_text()))
    cases = [case for case in cases if case["view"] in views]
    if args.case_id:
        unknown = set(args.case_id) - {c["id"] for c in cases}
        if unknown:
            parser.error(f"undefined case IDs {unknown}")
        cases = [case for case in cases if case["id"] in args.case_id]
    operator = args.device == "xl" and os.environ.get("SB_XL_OPERATOR") == "1" and sys.stdin.isatty()
    skipped = {}
    for case in cases:
        operations = {step["op"] for phase in ("steps", "restore") for step in case.get(phase, [])}
        if "save_reload" in operations and not args.source_project:
            skipped[case["id"]] = "save and reload requires --source-project and --fixture-project on XL"
        elif "qlink" in operations and not operator:
            skipped[case["id"]] = "physical Q-Link requires an XL operator and SB_XL_OPERATOR=1 at a terminal"
    if skipped and args.case_id:
        parser.error("; ".join(f"{case_id}: {reason}" for case_id, reason in skipped.items()))
    cases = [case for case in cases if case["id"] not in skipped]
    failures = validate_cases(cases, tabs, controls)
    probes = {case["id"]: mode for case in cases if (mode := snapshot_mode(case))}
    if args.suite == "inventory" or args.dry_run:
        write(args.out / "plan.json", {"suite": args.suite, "device":args.device, "views":views, "case_ids": [c["id"] for c in cases],
              "skipped_cases": skipped, "required_parameter_probes": probes,
              "distinct_host_commands_by_tab": len({function_key(c) for c in assigned}), "validation_errors": failures,
              "hardware_status": "NOT_RUN"})
        if failures:
            print("\n".join(failures), file=sys.stderr)
            return 1
        print(f"{len(tabs)} packaged views, {len(assigned)} interactive entries, {len(cases)} configured cases; hardware not run")
        return 0
    runner = Runner(args, tabs, controls, hardware_device(args, parser), assigned_views=views)
    try:
        lock = nullcontext()
        if not args.no_lock:
            tools = Path(screen_workflow()["TOOLS"])
            tools.mkdir(parents=True, exist_ok=True)
            device_name = "k61" if args.device == "key61" else args.device
            lock = directory_lock(tools / DEVICES[device_name][3])
        with lock, runner.dev.connection():
            return run_hardware(runner, views, cases, skipped, failures, probes)
    except (OSError, ValueError) as error:
        print(f"Hardware setup failed: {error}", file=sys.stderr)
        return 1


def run_hardware(runner, views, cases, skipped, failures, probes):
    args = runner.args
    for case_id, reason in skipped.items():
        runner.event("skipped_case", case=case_id, reason=reason)
    try:
        runner.boot()
        runner.save()
    except (OSError, RuntimeError, ValueError, Unavailable) as error:
        runner.results.append({"id": "setup", "status": "NOT_RUN", "error": str(error)})
        runner.save()
        print(f"Hardware setup failed: {error}", file=sys.stderr)
        return 1
    try:
        if args.suite == "quick":
            for view in views:
                record = {"id": "quick." + view}
                runner.results.append(record)
                try:
                    record.update(runner.quick_case(view), status="PASS")
                except Exception as e:
                    record.update(status="NOT_RUN" if isinstance(e, Unavailable) else "FAIL", error=str(e))
                    try:
                        tag = "failed." + view
                        image, status = runner.capture(tag)
                        if NATIVE_ROW.fullmatch(view):
                            runner.check_row(view, tag, image, status)
                    except Exception as capture:
                        record["capture_error"] = str(capture)
                runner.event("quick", **record)
                runner.save()
                print(view, record["status"], flush=True)
        else:
            unavailable = snapshot_errors(runner.dev, set(probes.values()))
            for case in cases:
                errors = [error for error in failures if error.partition(":")[0] == case["id"]]
                if errors:
                    record = {"id": case["id"], "status": "NOT_RUN", "error": "; ".join(errors)}
                    runner.results.append(record)
                    runner.event("invalid_case", **record)
                    runner.save()
                elif probes.get(case["id"]) in unavailable:
                    error = unavailable[probes[case["id"]]]
                    record = {"id": case["id"], "view": case["view"], "status": "NOT_RUN",
                              "error": f"The installed build did not supply the required parameter snapshot: {error}"}
                    runner.results.append(record)
                    runner.event("unavailable_case", **record)
                    runner.save()
                else:
                    runner.run_case(case)
                print(case["id"], runner.results[-1]["status"], flush=True)
    finally:
        try:
            runner.root("play1")
            runner.alive()
        except Exception as e:
            runner.results.append({"id": "return.play1", "status": "FAIL", "error": str(e)})
        runner.save()
        runner.event("end")
    if any(r["status"] != "PASS" for r in runner.results) or not runner.results:
        return 1
    if (args.suite == "full" and not args.case_id and not args.cases
            and any(c["id"] not in runner.passed_controls for c in runner.assigned_controls)):
        print("Full packaged-control coverage incomplete", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(cli())

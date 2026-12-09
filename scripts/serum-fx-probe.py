#!/usr/bin/env python3
# SynthyBoy - inspect Serum 2 FX racks, build isolated stage probes and compare WAV outputs.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-fx-probe.py {inspect,stages,compare,isolate,rescore,dump-mod} ...

Inspect Serum 2 FX racks and import reports across the factory holdout manifest,
generate stage-by-stage or isolated-FX modified .SerumPreset files, and score
identical-input stage replays against reference captures.

Machine paths come from the environment: SERUM_ROOT (content root of the reference instrument), SERUM_REFERENCE_RUNNER (its note-list
runner), SERUM_FX_WORK_DIR (the evidence directory with item3-<case>/ and baseline-imports/<case>/). Further subcommands: rescore (import,
render and score probe presets against DIR/ref), replay-slots (replay a case's pre-FX capture through imported slots), dump-mod, dump-key, and route-script (write the --script file of
synthyboy_fx_replay for a velocity, envelope or LFO route over the note script, so a stage replay applies the source route).
"""

import argparse
import copy
import importlib.util
import json
import math
import os
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np
from scipy.io import wavfile

SERUM_ROOT_DEFAULT = Path(os.environ.get("SERUM_ROOT", "Serum2Presets"))
IMPORTER_DEFAULT = Path("build-dev/tools/serum-import/synthyboy_serum_import")
RUNNER_DEFAULT = Path(os.environ.get("SERUM_REFERENCE_RUNNER", "synthyboy_serum_reference"))
WORK_DIR_DEFAULT = Path(os.environ.get("SERUM_FX_WORK_DIR", "serum-fx-stages"))
FACTORY_NOTES = "48:64:0.1:0.5,60:96:0.7:0.65,64:84:0.7:0.65,67:112:1.2:0.45,72:76:1.9:0.3"


def load_parity_module():
    path = Path(__file__).resolve().parent / "serum-parity.py"
    spec = importlib.util.spec_from_file_location("serum_parity", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def decode_serum_cbor(preset_path: Path):
    raw = preset_path.read_bytes()
    header_len = 17 + int.from_bytes(raw[9:17], "little")
    payload = subprocess.run(
        ["zstd", "-dc"], input=raw[header_len + 8 :], check=True, capture_output=True
    ).stdout
    offset = 0

    def read(n):
        nonlocal offset
        val = payload[offset : offset + n]
        offset += n
        return val

    def read_head():
        first = read(1)[0]
        major = first >> 5
        n = first & 31
        if major != 7 and 24 <= n <= 27:
            n = int.from_bytes(read(1 << (n - 24)), "big")
        return first, major, n

    top_first, top_major, top_count = read_head()
    assert top_major == 5, f"expected top-level CBOR map, got major={top_major} ({top_first:#x})"
    top_header_len = offset

    def get():
        first = read(1)[0]
        major = first >> 5
        n = first & 31
        if major == 7:
            if n in (25, 26, 27):
                fmt = {25: "e", 26: "f", 27: "d"}[n]
                return struct.unpack(">" + fmt, read(struct.calcsize(fmt)))[0]
            return {20: False, 21: True, 22: None}[n]
        if 24 <= n <= 27:
            n = int.from_bytes(read(1 << (n - 24)), "big")
        if major == 0:
            return n
        if major == 1:
            return -1 - n
        if major == 2:
            return read(n)
        if major == 3:
            return read(n).decode()
        if major == 4:
            return [get() for _ in range(n)]
        if major == 5:
            return {get(): get() for _ in range(n)}
        if major == 6:
            return (n, get())
        raise ValueError(f"unsupported CBOR byte {first}")

    fields = {}
    data = {}
    for _ in range(top_count):
        start = offset
        k = get()
        data[k] = get()
        fields[k] = payload[start:offset]
    return raw, header_len, payload[:top_header_len], data, fields


def head_cbor(major: int, n: int) -> bytes:
    if n < 24:
        return bytes(((major << 5) | n,))
    if n < 256:
        return bytes(((major << 5) | 24, n))
    if n < 65536:
        return bytes(((major << 5) | 25,)) + struct.pack(">H", n)
    if n < 4294967296:
        return bytes(((major << 5) | 26,)) + struct.pack(">I", n)
    return bytes(((major << 5) | 27,)) + struct.pack(">Q", n)


def enc_cbor(x) -> bytes:
    if x is None:
        return b"\xf6"
    if isinstance(x, bool):
        return b"\xf5" if x else b"\xf4"
    if isinstance(x, int):
        return head_cbor(0, x) if x >= 0 else head_cbor(1, -1 - x)
    if isinstance(x, float):
        return b"\xfb" + struct.pack(">d", x)
    if isinstance(x, str):
        raw = x.encode()
        return head_cbor(3, len(raw)) + raw
    if isinstance(x, bytes):
        return head_cbor(2, len(x)) + x
    if isinstance(x, list):
        return head_cbor(4, len(x)) + b"".join(enc_cbor(v) for v in x)
    if isinstance(x, dict):
        return head_cbor(5, len(x)) + b"".join(enc_cbor(k) + enc_cbor(v) for k, v in x.items())
    if isinstance(x, tuple):
        return head_cbor(6, x[0]) + enc_cbor(x[1])
    raise ValueError(type(x))


def write_serum_cbor(out_path: Path, raw: bytes, header_len: int, top_header: bytes, data: dict, fields: dict, modified: dict):
    chunks = [
        fields[k] if modified[k] == data[k] else enc_cbor(k) + enc_cbor(modified[k]) for k in fields
    ]
    for k in modified:
        if k not in fields:
            chunks.append(enc_cbor(k) + enc_cbor(modified[k]))
    body = head_cbor(5, len(modified)) + b"".join(chunks)
    packed = subprocess.run(["zstd", "-qc"], input=body, check=True, capture_output=True).stdout
    out_bytes = raw[:header_len] + len(body).to_bytes(4, "little") + raw[header_len + 4 : header_len + 8] + packed
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_bytes(out_bytes)


def fx_slot_info(slot: dict):
    name = next((k for k in slot if k.startswith("FX") and isinstance(slot[k], dict)), None)
    if name is None:
        return None, False, {}
    pp = slot[name].get("plainParams", {})
    if not isinstance(pp, dict):   # a unit stored without parameters
        pp = {}
    en = pp.get("kParamEnable", 1.0)
    on = en >= 0.5 if isinstance(en, (int, float)) else True
    return name, on, pp


def run_import(importer: Path, preset: Path, out_dir: Path, serum_root: Path):
    out_dir.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        [str(importer), "--in", str(preset), "--out", str(out_dir), "--content-dir", str(out_dir / "content"),
         "--serum-root", str(serum_root), "--report"],
        check=True,
        capture_output=True,
        text=True,
    )
    report = json.loads((out_dir / f"{preset.stem}.report.json").read_text())
    sbpreset = json.loads((out_dir / f"{preset.stem}.sbpreset").read_text())
    return report, sbpreset


def cmd_inspect(args):
    manifest = json.loads(args.manifest.read_text())
    for case in manifest["cases"]:
        if args.case and case["id"] != args.case:
            continue
        preset = args.preset_root / case["preset"]
        _, _, _, data, _ = decode_serum_cbor(preset)
        case_out = args.out / case["id"]
        report, sbpreset = run_import(args.importer, preset, case_out, args.serum_root)
        print(f"=== {case['id']} ({case['cohort']}): {preset.name} ===")
        for rk in ("FXRack0", "FXRack1", "FXRack2"):
            rack = data.get(rk, {})
            fx_list = rack.get("FX", []) if isinstance(rack, dict) else []
            if not fx_list:
                continue
            print(f"  {rk} ({len(fx_list)} slots):")
            for idx, entry in enumerate(fx_list):
                name, on, pp = fx_slot_info(entry)
                extra = ""
                if name == "FXDistortion":
                    extra = f" mode={pp.get('kParamMode', 'default')} drive={pp.get('kParamDrive', 'def')} wet={pp.get('kParamWet', 'def')}"
                elif name == "FXReverb":
                    extra = f" type={pp.get('kParamType', 'default')} wet={pp.get('kParamWet', 'def')}"
                elif name == "FXFilter":
                    extra = f" type={pp.get('kParamType', 'default')} wet={pp.get('kParamWet', 'def')}"
                elif name == "FXComp":
                    extra = f" mb={pp.get('kParamMultiband', 0)} wet={pp.get('kParamWet', 'def')}"
                elif name == "FXDelay":
                    extra = f" sync={pp.get('kParamBeatSync', 1)} mode={pp.get('kParamMode', 0)} wet={pp.get('kParamWet', 'def')}"
                elif name == "FXEQ":
                    extra = f" t1={pp.get('kParamType1', 0)} t2={pp.get('kParamType2', 0)}"
                print(f"    [{idx}] {name:14s} {'ON ' if on else 'OFF'}{extra}")
                if args.verbose:
                    print(f"         plainParams={json.dumps(pp, sort_keys=True)}")
        # Check mod slots targeting FX
        fx_mods = []
        for k, v in data.items():
            if k.startswith("ModSlot") and isinstance(v, dict) and v.get("source"):
                dt = v.get("destModuleTypeString", "")
                if dt.startswith("FX"):
                    pp = v.get("plainParams", {})
                    if pp.get("kParamBypass", 0) < 0.5:
                        fx_mods.append((k, v.get("source"), dt, v.get("destModuleID"), v.get("destModuleParamName"), pp.get("kParamAmount")))
        if fx_mods:
            print(f"  FX ModSlots ({len(fx_mods)}):")
            for m in fx_mods:
                print(f"    {m[0]}: src={m[1]} -> {m[2]}#{m[3]} {m[4]} amt={m[5]}")
        # Report entries for fx
        fx_issues = [
            e for e in report["entries"]
            if (e["area"].startswith("fx") or "FX" in e["value"] or "FX" in e["path"])
            and e["kind"] in ("dropped", "approximated")
        ]
        if fx_issues:
            print(f"  Report FX issues ({len(fx_issues)}):")
            for e in fx_issues:
                imp = e.get("impact", "")
                print(f"    [{e['kind']:12s} {e['reason']:18s} {imp:11s}] {e['path']} = {e['value']} -> {e['key']} ({e['ours']}) [{e['detail']}]")
        # Print enabled pool slots in sbpreset
        params = sbpreset["state"]["params"]
        enabled_pool = []
        for s in range(1, 17):
            tk = f"fxi{s:02d}.type"
            ok = f"fxi{s:02d}.on"
            rk = f"fxi{s:02d}.rack"
            ordk = f"fxi{s:02d}.order"
            if params.get(tk, 0) > 0:
                enabled_pool.append((s, int(params[tk]), int(params.get(ok, 0)), int(params.get(rk, 0)), int(params.get(ordk, 1023))))
        print(f"  Pool slots: {enabled_pool} convolve.on={params.get('convolve.on', 0)}")
        print()


def cmd_stages(args):
    raw, header_len, payload, data, fields = decode_serum_cbor(args.preset)
    args.out.mkdir(parents=True, exist_ok=True)
    racks = ("FXRack0", "FXRack1", "FXRack2") if args.all_racks else (args.rack,)
    steps = []
    for rk in racks:
        fx_list = data.get(rk, {}).get("FX", []) if isinstance(data.get(rk), dict) else []
        for i, e in enumerate(fx_list):
            name, on, _ = fx_slot_info(e)
            if name and on:
                steps.append((rk, i, name))
    targets = [("prefx", None)] + [(f"up-to-{'R' + rk[-1] + '-' if args.all_racks else ''}{i}-{name}", (rk, i)) for (rk, i, name) in steps]
    for label, stop in targets:
        mod = copy.deepcopy(data)
        if args.no_fx_mod:
            for k, v in mod.items():
                if k.startswith("ModSlot") and isinstance(v, dict) and v.get("source"):
                    dm = v.get("destModuleTypeString", "")
                    if isinstance(dm, str) and dm.startswith("FX"):
                        ensure_pp(v)["kParamAmount"] = 0.0
        for kv in args.set_top:
            path, val_str = kv.split("=", 1)
            top, param_name = path.split(".", 1)
            ensure_pp(mod[top])[param_name] = val_str if val_str.startswith("k") else float(val_str)
        for kv in args.set_fx:
            path, val_str = kv.split("=", 1)
            fx_rack, fx_index, param_name = path.split(".", 2)
            fx_entry = mod[fx_rack]["FX"][int(fx_index)]
            ensure_pp(fx_entry[fx_slot_info(fx_entry)[0]])[param_name] = val_str if val_str.startswith("k") else float(val_str)
        reached_stop = stop is None
        for rk in racks:
            fx_list = mod.get(rk, {}).get("FX", []) if isinstance(mod.get(rk), dict) else []
            for i, entry in enumerate(fx_list):
                name, _, _ = fx_slot_info(entry)
                if not name:
                    continue
                if reached_stop or stop is None:
                    entry[name].setdefault("plainParams", {})["kParamEnable"] = 0.0
                elif (rk, i) == stop:
                    reached_stop = True
        write_serum_cbor(args.out / f"{label}.SerumPreset", raw, header_len, payload, data, fields, mod)
        print(f"wrote {args.out / f'{label}.SerumPreset'}")


def cmd_isolate(args):
    raw, header_len, payload, data, fields = decode_serum_cbor(args.preset)
    mod = copy.deepcopy(data)
    if args.no_mod or args.no_fx_mod:
        for k, v in mod.items():
            if k.startswith("ModSlot") and isinstance(v, dict) and v.get("source"):
                dm = v.get("destModuleTypeString", "")
                if args.no_mod or (isinstance(dm, str) and dm.startswith("FX")):
                    if not isinstance(v.get("plainParams"), dict):
                        v["plainParams"] = {}
                    v["plainParams"]["kParamAmount"] = 0.0
    if args.only_slot is not None:
        for rk in ("FXRack0", "FXRack1", "FXRack2"):
            if rk not in mod or not isinstance(mod[rk], dict):
                continue
            for i, entry in enumerate(mod[rk].get("FX", [])):
                name, _, _ = fx_slot_info(entry)
                if name:
                    en = 1.0 if (rk == args.rack and i == args.only_slot) else 0.0
                    entry[name].setdefault("plainParams", {})["kParamEnable"] = en
    for kv in args.set_top:
        path, val_str = kv.split("=", 1)
        top, param_name = path.split(".", 1)
        ensure_pp(mod[top])[param_name] = val_str if val_str.startswith("k") else float(val_str)
    for kv in args.set_fx_param:
        param_name, val_str = kv.split("=", 1)
        val = float(val_str) if val_str not in ("true", "false") and not val_str.startswith("k") and not val_str.startswith("str:") else val_str
        if val_str in ("true", "false"):
            val = val_str == "true"
        slot = mod[args.rack]["FX"][args.only_slot]
        name, _, _ = fx_slot_info(slot)
        if val_str.startswith("str:"):   # a text member of the module itself (for example relativePathToIR=str:Factory/Medium/Maze.flac), not a plain parameter
            slot[name][param_name] = val_str[4:]
            continue
        slot[name].setdefault("plainParams", {})[param_name] = val
    if args.only_slot is not None and args.rack != "FXRack0" and not args.in_place:
        slot = mod[args.rack]["FX"][args.only_slot]
        name, _, _ = fx_slot_info(slot)
        moved = copy.deepcopy(slot)
        ensure_pp(slot[name])["kParamEnable"] = 0.0
        ensure_pp(moved[name])["kParamEnable"] = 1.0
        fx0 = mod.setdefault("FXRack0", {"FX": []}).setdefault("FX", [])
        if fx0:
            fx0[0] = moved
        else:
            fx0.append(moved)
    write_serum_cbor(args.out, raw, header_len, payload, data, fields, mod)
    print(f"wrote {args.out}")


def cmd_capture(args):
    args.out.mkdir(parents=True, exist_ok=True)
    for preset in args.presets:
        wav_path = args.out / f"{preset.stem}.wav"
        if wav_path.is_file() and not args.force:
            print(f"exists: {wav_path}")
            continue
        env = {
            **os.environ,
            "AB_SAMPLE_RATE": str(args.rate),
            "AB_FORMAT": "serum",
            "AB_BPM": str(args.bpm),
            "AB_TRANSPORT_PLAYING": "1" if args.playing else "0",
        }
        cmd = [
            str(args.runner),
            "--preset", str(preset),
            "--out", str(wav_path),
            "--id", preset.stem,
            "--notes", args.notes,
            "--length", str(args.duration),
            "--timeout", "45",
        ]
        res = subprocess.run(cmd, env=env, capture_output=True, text=True)
        if res.returncode != 0:
            sys.stderr.write(f"runner failed for {preset} (rc={res.returncode}):\n{res.stderr}\n{res.stdout}\n")
            raise SystemExit(res.returncode)
        print(f"captured {wav_path}")


def cmd_residual(args):
    _, ref_raw = wavfile.read(args.ref)
    _, nat_raw = wavfile.read(args.test)
    _, dry_raw = wavfile.read(args.dry) if args.dry else (48000, None)
    def to_f(a):
        return a.astype(float) / (1 << (a.dtype.itemsize * 8 - 1)) if np.issubdtype(a.dtype, np.integer) else a.astype(float)
    ref, nat = to_f(ref_raw), to_f(nat_raw)
    dry = to_f(dry_raw) if dry_raw is not None else None
    diff = nat - ref
    for ch, name in ((0, "L"), (1, "R")):
        r_rms = np.sqrt(np.mean(ref[:, ch] ** 2))
        n_rms = np.sqrt(np.mean(nat[:, ch] ** 2))
        d_rms = np.sqrt(np.mean(diff[:, ch] ** 2))
        print(f"ch {name}: ref={20*np.log10(max(r_rms,1e-12)):+.2f} dBFS, test={20*np.log10(max(n_rms,1e-12)):+.2f} dBFS, diff/ref={100*d_rms/max(r_rms,1e-12):.2f}%")
        if dry is not None:
            from scipy.signal import correlate as sp_correlate
            # Estimate wet only by subtracting dry scaled to best fit 0.1s..0.3s (note 1 active, before delay/reverb onset > 240ms)
            a0, a1 = min(4800, len(dry)), min(14000, len(dry))
            g_ref = np.dot(ref[a0:a1, ch], dry[a0:a1, ch]) / max(np.dot(dry[a0:a1, ch], dry[a0:a1, ch]), 1e-12)
            g_nat = np.dot(nat[a0:a1, ch], dry[a0:a1, ch]) / max(np.dot(dry[a0:a1, ch], dry[a0:a1, ch]), 1e-12)
            w_ref = ref[:, ch] - g_ref * dry[:, ch]
            w_nat = nat[:, ch] - g_nat * dry[:, ch]
            wr_rms = np.sqrt(np.mean(w_ref ** 2))
            wn_rms = np.sqrt(np.mean(w_nat ** 2))
            wd_rms = np.sqrt(np.mean((w_nat - w_ref) ** 2))
            corr = np.corrcoef(w_ref, w_nat)[0, 1] if wr_rms > 1e-9 and wn_rms > 1e-9 else 0.0
            # Find peak lag of dry -> w_ref and dry -> w_nat (positive lag = wet is delayed)
            nxc = min(96000, len(dry))
            xc_ref_l = sp_correlate(w_ref[:nxc], dry[:nxc, 0], mode="full", method="fft")
            xc_ref_r = sp_correlate(w_ref[:nxc], dry[:nxc, 1], mode="full", method="fft")
            lag_ref_l = int(np.argmax(np.abs(xc_ref_l[nxc - 1 : nxc + 48000])))
            lag_ref_r = int(np.argmax(np.abs(xc_ref_r[nxc - 1 : nxc + 48000])))
            xc_nat_l = sp_correlate(w_nat[:nxc], dry[:nxc, 0], mode="full", method="fft")
            xc_nat_r = sp_correlate(w_nat[:nxc], dry[:nxc, 1], mode="full", method="fft")
            lag_nat_l = int(np.argmax(np.abs(xc_nat_l[nxc - 1 : nxc + 48000])))
            lag_nat_r = int(np.argmax(np.abs(xc_nat_r[nxc - 1 : nxc + 48000])))
            print(f"  dry_gain ref={g_ref:.5f} nat={g_nat:.5f} | wet_ref={20*np.log10(max(wr_rms,1e-12)):+.2f} wet_nat={20*np.log10(max(wn_rms,1e-12)):+.2f} wet_diff/wet_ref={100*wd_rms/max(wr_rms,1e-12):.2f}% corr={corr:.4f}")
            print(f"  peak lag (samples, ms) from dry L/R: ref=({lag_ref_l} [{lag_ref_l/48:.1f}ms], {lag_ref_r} [{lag_ref_r/48:.1f}ms]), nat=({lag_nat_l} [{lag_nat_l/48:.1f}ms], {lag_nat_r} [{lag_nat_r/48:.1f}ms])")


def ensure_pp(d: dict) -> dict:
    if not isinstance(d.get("plainParams"), dict):
        d["plainParams"] = {}
    return d["plainParams"]


def cmd_make_clean(args):
    raw, header_len, payload, data, fields = decode_serum_cbor(args.template)
    mod = copy.deepcopy(data)
    for mv in args.move_slot:
        src, dst = (int(v) for v in mv.split(":"))
        lst = mod[args.rack]["FX"]
        lst.insert(dst, lst.pop(src))
    # Keep only Oscillator0 as clean mono saw (or sine), disable Osc1/2/3/4, VoiceFilter0/1, all ModSlots, all FX
    keep_id = int(args.rack[-1]) * 100 + args.only_slot if (args.keep_fx_mod and args.only_slot is not None) else None
    for k, v in mod.items():
        if k.startswith("ModSlot") and isinstance(v, dict) and v.get("source"):
            if keep_id is not None and str(v.get("destModuleTypeString", "")).startswith("FX") and v.get("destModuleID") == keep_id:
                continue
            if keep_id is not None and v.get("destModuleTypeString") == "Macro":
                continue   # the routes into the macros stay with --keep-fx-mod: the kept FX route reads a macro (velocity, mod wheel) and the other routes are bypassed
            ensure_pp(v)["kParamBypass"] = 1.0
            ensure_pp(v)["kParamAmount"] = 0.0
    for osc in ("Oscillator1", "Oscillator2", "Oscillator3", "Oscillator4"):
        if osc in mod and isinstance(mod[osc], dict):
            ensure_pp(mod[osc])["kParamEnable"] = 0.0
    for flt in ("VoiceFilter0", "VoiceFilter1"):
        if flt in mod and isinstance(mod[flt], dict):
            ensure_pp(mod[flt])["kParamEnable"] = 0.0
    # the arpeggiator of the template gates a held note at the step rate (8 Hz at 1/16 and 120 BPM: a sine rendered as a comb of 8 Hz sidebands): the probe holds one steady note
    if isinstance(mod.get("Arp0"), dict):
        ensure_pp(mod["Arp0"])["kParamEnabled"] = 0.0
    osc0 = mod["Oscillator0"]
    osc0["plainParams"] = {
        "kParamEnable": 0.0 if args.noise else 1.0,
        "kParamVolume": args.osc_volume,
        "kParamUnison": 1.0,
        "kParamPan": args.pan,
        "kParamOctave": 0.0,
        "kParamCoarsePit": 0.0,
        "kParamFine": 0.0,
        "kParamRandomStart": 0.0,
    }
    if args.noise and "Oscillator3" in mod and isinstance(mod["Oscillator3"], dict):
        osc3 = mod["Oscillator3"]
        osc3["plainParams"] = {"kParamEnable": 1.0, "kParamVolume": 0.25, "kParamPan": args.pan}
        n3 = osc3.setdefault("NoiseOsc3", {})
        n3["relativePathToNoiseSample"] = "Analog/ARP white.wav"
        n3["numChannels"] = 1
        n3["numFrames"] = 71636
        n3["sampleRate"] = 44100
        n3["plainParams"] = {"kParamColor": 0.5, "kParamOneShot": 0.0}
        if "RoutingSlot3" in mod and isinstance(mod["RoutingSlot3"], dict):
            r3 = ensure_pp(mod["RoutingSlot3"])
            r3["kParamRoutingDest"] = "kRoutingDestMaster"
            r3["kParamFXBus1Level"] = 0.0
            r3["kParamFXBus2Level"] = 0.0
    if args.osc1 and "Oscillator1" in mod and isinstance(mod["Oscillator1"], dict):
        vol, octave, coarse = (float(v) for v in args.osc1.split(":"))
        osc1 = mod["Oscillator1"]
        osc1["plainParams"] = {"kParamEnable": 1.0, "kParamVolume": vol, "kParamUnison": 1.0, "kParamPan": args.pan, "kParamOctave": octave,
                               "kParamCoarsePit": coarse, "kParamFine": 0.0, "kParamRandomStart": 0.0}
        if isinstance(osc1.get("WTOsc1"), dict):
            osc1["WTOsc1"].setdefault("plainParams", {}).update({"kParamInitialPhase": 0.0, "kParamRandomPhase": 0.0, "kParamWarpMenu": "kNoWarp"})
        if "RoutingSlot1" in mod and isinstance(mod["RoutingSlot1"], dict):
            r1 = ensure_pp(mod["RoutingSlot1"])
            r1["kParamRoutingDest"] = "kRoutingDestMaster"
            r1["kParamFXBus1Level"] = 0.0
            r1["kParamFXBus2Level"] = 0.0
    if "WTOsc0" in osc0 and isinstance(osc0["WTOsc0"], dict):
        osc0["WTOsc0"]["plainParams"] = {"kParamInitialPhase": 0.0, "kParamRandomPhase": 0.0, "kParamWarpMenu": "kNoWarp"}
        osc0["WTOsc0"].pop("relativePathToWT", None)
        if args.table:
            spec = importlib.util.spec_from_file_location("serum_table_list", Path(__file__).resolve().parent / "serum-table-list.py")
            tl = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(tl)
            frame, count, _ = tl.info(Path(os.environ["SERUM_ROOT"]) / "Tables" / args.table)
            osc0["WTOsc0"]["relativePathToWT"] = args.table
            osc0["WTOsc0"]["numFrames"] = count * frame
            osc0["WTOsc0"].pop("embeddedWTData", None)
        if args.embed:
            # a one-frame table of the WAV samples (the voice-path probes' route: scripts/serum-variants.py op embed:N=WAV), read at table position 0 without a second warp
            _, samples = wavfile.read(args.embed)
            wt0 = osc0["WTOsc0"]
            wt0["embeddedWTData"] = [float(v) for v in samples]
            wt0["numFrames"] = len(samples)
            wt0["numChannels"] = 1
            wt0["plainParams"].update({"kParamTablePos": 0.0, "kParamWarpMenu2": "kNoWarp"})
    if "RoutingSlot0" in mod and isinstance(mod["RoutingSlot0"], dict) and not args.keep_routing:
        rpp = ensure_pp(mod["RoutingSlot0"])
        rpp["kParamRoutingDest"] = "kRoutingDestMaster"
        rpp["kParamFXBus1Level"] = 0.0
        rpp["kParamFXBus2Level"] = 0.0
        for kv in args.set_route:
            param_name, val_str = kv.split("=", 1)
            rpp[param_name] = val_str if val_str.startswith("k") else float(val_str)
    mod.setdefault("Global0", {})["plainParams"] = {"kParamMasterVolume": 0.5}
    for kv in args.set_global:
        param_name, val_str = kv.split("=", 1)
        mod["Global0"]["plainParams"][param_name] = val_str if val_str.startswith("k") else float(val_str)
    if "Env0" in mod and isinstance(mod["Env0"], dict):
        if args.sustain:
            mod["Env0"]["plainParams"] = {"kParamAttack": 0.0, "kParamHold": 0.0, "kParamDecay": 0.0, "kParamSustain": 1.0, "kParamRelease": 0.01}
        else:
            mod["Env0"]["plainParams"] = {"kParamAttack": 0.0, "kParamHold": 0.0, "kParamDecay": 0.04, "kParamSustain": 0.0, "kParamRelease": 0.01}
        for kv in args.set_env:
            param_name, val_str = kv.split("=", 1)
            mod["Env0"]["plainParams"][param_name] = float(val_str)
    for rk in ("FXRack0", "FXRack1", "FXRack2"):
        if rk in mod and isinstance(mod[rk], dict):
            for i, entry in enumerate(mod[rk].get("FX", [])):
                name, _, _ = fx_slot_info(entry)
                if name:
                    en = 1.0 if (rk == args.rack and args.only_slot is not None and i == args.only_slot) else 0.0
                    ensure_pp(entry[name])["kParamEnable"] = en
    if args.only_slot is not None:
        slot = mod[args.rack]["FX"][args.only_slot]
        name, _, _ = fx_slot_info(slot)
        if args.bare:
            slot[name]["plainParams"] = {"kParamEnable": 1.0}
        for kv in args.set_fx_param:
            param_name, val_str = kv.split("=", 1)
            if val_str in ("true", "false"):
                val = val_str == "true"
            elif val_str.startswith("k") or param_name == "kParamType":
                val = val_str
            else:
                val = float(val_str)
            ensure_pp(slot[name])[param_name] = val
        if args.rack != "FXRack0" and not args.in_place:
            moved = copy.deepcopy(slot)
            ensure_pp(slot[name])["kParamEnable"] = 0.0
            ensure_pp(moved[name])["kParamEnable"] = 1.0
            fx0 = mod.setdefault("FXRack0", {"FX": []}).setdefault("FX", [])
            if fx0:
                fx0[0] = moved
            else:
                fx0.append(moved)
    write_serum_cbor(args.out, raw, header_len, payload, data, fields, mod)
    print(f"wrote {args.out}")


def cmd_windows(args):
    sr, raw = wavfile.read(args.wav)
    data = raw.astype(float) / (1 << (raw.dtype.itemsize * 8 - 1)) if np.issubdtype(raw.dtype, np.integer) else raw.astype(float)
    step = int(sr * args.step_ms * 0.001)
    for start in range(0, len(data), step):
        seg = data[start : start + step]
        if len(seg) < step // 2:
            break
        l_db = 20 * np.log10(max(np.sqrt(np.mean(seg[:, 0] ** 2)), 1e-12))
        r_db = 20 * np.log10(max(np.sqrt(np.mean(seg[:, 1] ** 2)), 1e-12))
        if max(l_db, r_db) > -90.0:
            print(f"{start/sr:6.3f}s..{(start+len(seg))/sr:6.3f}s: L={l_db:+6.2f} dBFS  R={r_db:+6.2f} dBFS")


def cmd_bands(args):
    parity = load_parity_module()
    sr, ref_raw = wavfile.read(args.ref)
    sr2, test_raw = wavfile.read(args.test)
    assert sr == sr2
    def to_f(a):
        return a.astype(float) / (1 << (a.dtype.itemsize * 8 - 1)) if np.issubdtype(a.dtype, np.integer) else a.astype(float)
    ref, test = to_f(ref_raw), to_f(test_raw)
    edges = [(50, 100), (100, 200), (200, 400), (400, 800), (800, 1600), (1600, 3200), (3200, 6400), (6400, 12800), (12800, 20000)]
    def band_db(sig):
        f = np.fft.rfftfreq(len(sig), 1.0 / sr)
        p_m = np.abs(np.fft.rfft(0.5 * (sig[:, 0] + sig[:, 1]))) ** 2
        p_s = np.abs(np.fft.rfft(0.5 * (sig[:, 0] - sig[:, 1]))) ** 2
        out = []
        for lo, hi in edges:
            mask = (f >= lo) & (f < hi)
            out.append((10 * np.log10(max(np.sum(p_m[mask]), 1e-20)), 10 * np.log10(max(np.sum(p_s[mask]), 1e-20))))
        return out
    br, bt = band_db(ref), band_db(test)
    print(f"Total RMS: ref={parity.rms_db(ref):+.2f} dBFS  test={parity.rms_db(test):+.2f} dBFS  delta={parity.rms_db(test)-parity.rms_db(ref):+.2f} dB")
    print("Band (Hz)     ref_M     test_M    diff_M  |   ref_S     test_S    diff_S")
    for (lo, hi), (rm, rs), (tm, ts) in zip(edges, br, bt):
        print(f"{lo:5d}-{hi:5d}  {rm:+7.2f}   {tm:+7.2f}   {tm-rm:+7.2f}  |  {rs:+7.2f}   {ts:+7.2f}   {ts-rs:+7.2f}")


def cmd_echo_tf(args):
    sr, ref_raw = wavfile.read(args.dry)
    sr2, wet_raw = wavfile.read(args.wet)
    assert sr == sr2
    def to_f(a):
        return a.astype(float) / (1 << (a.dtype.itemsize * 8 - 1)) if np.issubdtype(a.dtype, np.integer) else a.astype(float)
    dry = to_f(ref_raw)
    wet = to_f(wet_raw)
    d0 = int(sr * args.dry_start_ms * 0.001)
    w0 = int(sr * args.wet_start_ms * 0.001)
    n = int(sr * args.len_ms * 0.001)
    ds = dry[d0 : d0 + n]
    ws = wet[w0 : w0 + n]
    for ch_i, ch_name in enumerate(["L", "R"]):
        d_rms = np.sqrt(np.mean(ds[:, ch_i] ** 2))
        w_rms = np.sqrt(np.mean(ws[:, ch_i] ** 2))
        print(f"{ch_name}: dry={20*np.log10(max(d_rms,1e-12)):+.3f} dBFS  wet={20*np.log10(max(w_rms,1e-12)):+.3f} dBFS  delta={20*np.log10(max(w_rms,1e-12)/max(d_rms,1e-12)):+.3f} dB  lag_corr_peak={int(np.argmax(np.correlate(ws[:, ch_i], ds[:, ch_i], mode='full')) - (n - 1))}")
    if args.find_taps:
        n_full = min(len(dry), len(wet))
        d_ref = dry[:n_full, args.dry_ch]
        d_pow = max(float(np.dot(d_ref, d_ref)), 1e-12)
        max_lag = int(sr * args.len_ms * 0.001)
        for ch_i, ch_name in enumerate(["L", "R"]):
            sig = wet[:n_full, ch_i] - (dry[:n_full, ch_i] if args.sub_dry else 0.0)
            cc = np.correlate(sig, d_ref, mode="full")
            mid = n_full - 1
            seg = cc[mid : mid + max_lag] / d_pow
            mag = np.abs(seg)
            peaks = []
            idx_sorted = np.argsort(mag)[::-1]
            for lag in idx_sorted:
                if mag[lag] < 0.03:
                    break
                if any(abs(lag - prev) < int(sr * 0.0004) for prev, _ in peaks):
                    continue
                peaks.append((int(lag), float(seg[lag])))
                if len(peaks) >= 12:
                    break
            peaks.sort()
            print(f"taps {ch_name} (ms:gain):", ", ".join(f"{1000.0*l/sr:.2f}ms:{g:+.3f}" for l, g in peaks))
    f = np.fft.rfftfreq(n, 1.0 / sr)
    fd = np.abs(np.fft.rfft(ds[:, args.dry_ch]))
    fw = np.abs(np.fft.rfft(ws[:, args.wet_ch]))
    print(f"Freq (Hz)   dry_{'LR'[args.dry_ch]}     wet_{'LR'[args.wet_ch]}     gain_dB")
    for lo, hi in [(60, 120), (120, 250), (250, 500), (500, 1000), (1000, 2000), (2000, 4000), (4000, 8000), (8000, 16000)]:
        m = (f >= lo) & (f < hi)
        ed = 10 * np.log10(max(np.sum(fd[m] ** 2), 1e-20))
        ew = 10 * np.log10(max(np.sum(fw[m] ** 2), 1e-20))
        print(f"{lo:5d}-{hi:5d} {ed:+7.2f}   {ew:+7.2f}   {ew-ed:+7.2f}")
    if getattr(args, "harmonics", False):
        zd = np.fft.rfft(ds[:, args.dry_ch])
        zw = np.fft.rfft(ws[:, args.wet_ch])
        mags = np.abs(zd)
        df = f[1] - f[0]
        min_step = max(int(100.0 / df), 1)
        peaks = []
        order = np.argsort(mags)[::-1]
        for k in order:
            if f[k] < 100.0 or mags[k] < np.max(mags) * 0.008:
                continue
            if any(abs(int(k) - p) < min_step for p in peaks):
                continue
            peaks.append(int(k))
            if len(peaks) >= 40:
                break
        for k in sorted(peaks):
            gain = float(np.abs(zw[k]) / mags[k])
            ang = float(np.angle(zw[k] / zd[k], deg=True))
            print(f"  f={f[k]:7.1f} Hz  |H|={20*np.log10(max(gain,1e-6)):+6.2f} dB ({gain:5.2f}x)  ang={ang:+6.1f} deg")


def cmd_report_query(args):
    files = sorted(args.dir.rglob("*.report.json"))
    for p in files:
        r = json.load(p.open())
        matches = [
            e for e in r.get("entries", [])
            if args.pattern in e.get("path", "") and (args.all or e.get("kind") != "ignored")
        ]
        if not matches:
            continue
        print(f"=== {p.parent.name}/{p.stem.replace('.report', '')} ===")
        for e in matches:
            print(f"  {e.get('kind',''):12s} {e.get('impact',''):8s} {e.get('path',''):52s} val={str(e.get('value','')):12s} -> {e.get('key',''):22s} = {str(e.get('ours','')):12s} ({e.get('detail','')})")


def cmd_dump_fx(args):
    _, _, _, data, _ = decode_serum_cbor(args.preset)
    for rack_name in ["FXRack0", "FXRack1", "FXRack2"]:
        if rack_name not in data:
            continue
        slots = data[rack_name].get("FX", [])
        for i, sl in enumerate(slots):
            for k, v in sl.items():
                if k.startswith("FX") and isinstance(v, dict):
                    pp = v.get("plainParams", {})
                    if args.raw and (k == "FXHyperD" or args.raw_type == k):
                        print(f"{rack_name}[{i}] {k}: {json.dumps(v, sort_keys=True)}")
                        continue
                    if pp.get("kParamEnable", 1.0) > 0.5 or args.all:
                        print(f"{rack_name}[{i}] {k}: {json.dumps(pp, sort_keys=True)}")


def cmd_dump_mod(args):
    """Print every ModSlot that has a source: its fields and plainParams."""
    _, _, _, data, _ = decode_serum_cbor(args.preset)
    for k in sorted((k for k in data if k.startswith("ModSlot")), key=lambda s: int(s[7:])):
        v = data[k]
        if isinstance(v, dict) and v.get("source") and (not args.only or args.only in json.dumps(v)):
            print(k, json.dumps(v, sort_keys=True, default=str))


def cmd_dump_key(args):
    """Print the top-level keys that start with PREFIX as JSON."""
    _, _, _, data, _ = decode_serum_cbor(args.preset)
    for k, v in data.items():
        if k.startswith(args.prefix):
            print(k, json.dumps(v, sort_keys=True, default=str)[: args.width])


def cmd_reverb_stats(args):
    for p in args.wavs:
        sr, raw = wavfile.read(p)
        d = raw.astype(float) / (1 << (raw.dtype.itemsize * 8 - 1)) if np.issubdtype(raw.dtype, np.integer) else raw.astype(float)
        if d.ndim == 1:
            d = np.stack([d, d], 1)
        def rms(a, b):
            s = d[int(a * sr) : int(b * sr)]
            return 20 * np.log10(max(np.sqrt(np.mean(s ** 2)), 1e-12)) if len(s) else -240.0
        m = 0.5 * (d[:, 0] + d[:, 1])
        s = 0.5 * (d[:, 0] - d[:, 1])
        sm = 20 * np.log10(max(np.sqrt(np.mean(s ** 2)), 1e-12)) - 20 * np.log10(max(np.sqrt(np.mean(m ** 2)), 1e-12))
        e05 = rms(0.05, 0.25)
        e51 = rms(0.5, 1.0)
        e115 = rms(1.0, 1.5)
        e152 = rms(1.5, 2.0)
        slope = (e152 - e51)  # dB per 1.0s
        t60 = -60.0 / slope if slope < -1.0 else 0.0
        print(f"{p.stem:14s} tot={rms(0, len(d)/sr):+6.2f} S/M={sm:+5.2f} [0.05-0.25]={e05:+6.2f} [0.5-1]={e51:+6.2f} [1-1.5]={e115:+6.2f} [1.5-2]={e152:+6.2f} T60={t60:5.2f}s")


def _read_wav_float(path: Path):
    rate, raw = wavfile.read(path)
    arr = raw.astype(float) / (1 << (raw.dtype.itemsize * 8 - 1)) if np.issubdtype(raw.dtype, np.integer) else raw.astype(float)
    return rate, arr


def cmd_score_rack(args):
    import re
    parity = load_parity_module()
    replay_bin = str(args.replay)
    cases = [c.strip() for c in args.cases.split(",") if c.strip()]
    for case in cases:
        imp_dir = args.work_dir / "baseline-imports" / case
        ref_dir = args.work_dir / f"item3-{case}" / "ref"
        out_dir = args.work_dir / f"item3-{case}" / "replay"
        out_dir.mkdir(parents=True, exist_ok=True)
        sbpresets = list(imp_dir.glob("*.sbpreset"))
        if not sbpresets:
            print(f"{case}: missing .sbpreset in {imp_dir}")
            continue
        sb_path = sbpresets[0]
        sb = json.loads(sb_path.read_text())
        params = sb["state"]["params"]
        content_dir = imp_dir / "content"
        pool = []
        for s in range(1, 17):
            t = int(round(params.get(f"fxi{s:02d}.type", 0)))
            on = params.get(f"fxi{s:02d}.on", 0) > 0.5
            if t > 0 and on:
                pool.append((int(round(params.get(f"fxi{s:02d}.rack", 0))), int(round(params.get(f"fxi{s:02d}.order", 0))), s, t))
        pool.sort()

        # Check which slots have mod matrix routes in the imported sbpreset
        mod_targets = set()
        for k, v in params.items():
            if isinstance(k, str) and k.endswith(".destination") and isinstance(v, str) and v:
                mod_targets.add(v.split(".")[0])

        stages = []
        for p in ref_dir.glob("up-to-*.wav"):
            m = re.match(r"up-to-(?:R(\d+)-)?(\d+)-(.+)\.wav$", p.name)
            if m:
                stages.append((int(m.group(1) or 0), int(m.group(2)), m.group(3), p))
        stages.sort()

        print(f"=== {case} ({sb_path.name}, pool={len(pool)}, stages={len(stages)}) ===")
        prev_wav = ref_dir / "prefx.wav"
        pool_idx = 0
        for rack, pos, fx_type, ref_wav in stages:
            label = f"R{rack}-{pos}-{fx_type}"
            if fx_type == "FXSplitMS":
                rate_r, ref = _read_wav_float(ref_wav)
                rate_t, tst = _read_wav_float(prev_wav)
                met = parity.metrics(ref, tst, rate_r)
                ch = met["stereo"]
                ok = (met["spectrum_db"] <= 1.0 and met["envelope_db"] <= 1.0 and abs(met["level_delta_db"]) <= 1.0 and abs(ch["side_mid_delta_db"]) <= 2.0)
                tag = "PASS" if ok else "FAIL"
                print(f"  [{tag}] {label:22s} slot=-- t=MS spec={met['spectrum_db']:5.2f} env={met['envelope_db']:5.2f} lvl={met['level_delta_db']:+5.2f} sm={ch['side_mid_delta_db']:+6.2f} rms={met['relative_rms_percent']:6.1f}% (passthrough)")
                prev_wav = ref_wav
                continue
            if fx_type == "FXConv":
                slot = 0
                ftype = 0
                is_mod = "convolve" in mod_targets
            else:
                if pool_idx >= len(pool):
                    print(f"  [ERR ] {label:22s} pool exhausted!")
                    prev_wav = ref_wav
                    continue
                prack, _, slot, ftype = pool[pool_idx]
                pool_idx += 1
                if prack != rack:
                    print(f"  [WARN] {label:22s} rack mismatch pool rack={prack} vs R{rack}")
                is_mod = f"fxi{slot:02d}" in mod_targets

            out_wav = out_dir / f"{label}.wav"
            out_wav.unlink(missing_ok=True)
            cmd = [replay_bin, str(sb_path), str(slot), str(prev_wav), str(out_wav), "--bpm", str(args.bpm)]
            if content_dir.exists():
                cmd += ["--content-dir", str(content_dir)]
            subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            rate_r, ref = _read_wav_float(ref_wav)
            rate_t, tst = _read_wav_float(out_wav)
            met = parity.metrics(ref, tst, rate_r)
            ch = met["stereo"]
            ok = (met["spectrum_db"] <= 1.0 and met["envelope_db"] <= 1.0 and abs(met["level_delta_db"]) <= 1.0 and abs(ch["side_mid_delta_db"]) <= 2.0)
            tag = "PASS" if ok else "FAIL"
            mod_s = " MOD" if is_mod else ""
            print(f"  [{tag}] {label:22s} slot={slot:2d} t={ftype:2d} spec={met['spectrum_db']:5.2f} env={met['envelope_db']:5.2f} lvl={met['level_delta_db']:+5.2f} sm={ch['side_mid_delta_db']:+6.2f} rms={met['relative_rms_percent']:6.1f}%{mod_s}")
            prev_wav = ref_wav


def cmd_chain_check(args):
    """Replay our own render of stage N-1 through the unit that stage N adds and compare with our render of stage N (render path against replay path)."""
    import re
    parity = load_parity_module()
    stages = []
    for p in (args.dir / args.render_sub).glob("up-to-*.wav"):
        m = re.match(r"up-to-(?:R(\d+)-)?(\d+)-(.+)\.wav$", p.name)
        if m:
            stages.append((int(m.group(1) or 0), int(m.group(2)), m.group(3), p))
    stages.sort()
    if not stages:
        raise SystemExit(f"no up-to-*.wav in {args.dir / args.render_sub}")
    last = stages[-1][3].stem
    sb_path = next((args.dir / "imp" / last / "presets").glob("*.sbpreset"))
    content_dir = args.dir / "imp" / last / "content"
    params = json.loads(sb_path.read_text())["state"]["params"]
    pool = []
    for s in range(1, 17):
        t = int(round(params.get(f"fxi{s:02d}.type", 0)))
        if t > 0 and params.get(f"fxi{s:02d}.on", 0) > 0.5:
            pool.append((int(round(params.get(f"fxi{s:02d}.rack", 0))), int(round(params.get(f"fxi{s:02d}.order", 0))), s, t))
    pool.sort()
    prev = args.dir / args.render_sub / "prefx.wav"
    idx = 0
    out_dir = args.dir / "chain-check"
    out_dir.mkdir(exist_ok=True)
    print("stage                    slot  render-vs-replay (spec env level s/m)   source-vs-ours (spec env level)")
    for rack, pos, fx_type, wav in stages:
        label = f"R{rack}-{pos}-{fx_type}"
        if fx_type == "FXSplitMS" or (fx_type != "FXConv" and idx >= len(pool)):
            prev = wav
            continue
        slot = 0 if fx_type == "FXConv" else pool[idx][2]
        if fx_type != "FXConv":
            idx += 1
        out = out_dir / f"{label}.wav"
        out.unlink(missing_ok=True)
        cmd = [str(args.replay), str(sb_path), str(slot), str(prev), str(out), "--bpm", str(args.bpm)]
        if content_dir.exists():
            cmd += ["--content-dir", str(content_dir)]
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        rate, mine = _read_wav_float(wav)
        _, replayed = _read_wav_float(out)
        n = min(len(mine), len(replayed))
        start = int(args.start * rate)
        met = parity.metrics(mine[start:n], replayed[start:n], rate)
        line = f"{label:24s} {slot:3d}   {met['spectrum_db']:5.2f} {met['envelope_db']:5.2f} {met['level_delta_db']:+6.2f} {met['stereo']['side_mid_delta_db']:+6.2f}"
        ref = args.dir / args.ref_sub / wav.name
        if ref.is_file():
            _, src = _read_wav_float(ref)
            m2 = parity.metrics(src[start:n], mine[start:n], rate)
            line += f"        {m2['spectrum_db']:5.2f} {m2['envelope_db']:5.2f} {m2['level_delta_db']:+6.2f}"
        print(line)
        prev = wav


def cmd_compare(args):
    parity = load_parity_module()
    rate_ref, ref_raw = wavfile.read(args.ref)
    rate_nat, nat_raw = wavfile.read(args.test)
    if rate_ref != rate_nat:
        raise SystemExit(f"sample rate mismatch: {rate_ref} vs {rate_nat}")
    if ref_raw.shape != nat_raw.shape:
        raise SystemExit(f"shape mismatch: {ref_raw.shape} vs {nat_raw.shape}")
    ref = ref_raw.astype(float) / (1 << (ref_raw.dtype.itemsize * 8 - 1)) if np.issubdtype(ref_raw.dtype, np.integer) else ref_raw.astype(float)
    nat = nat_raw.astype(float) / (1 << (nat_raw.dtype.itemsize * 8 - 1)) if np.issubdtype(nat_raw.dtype, np.integer) else nat_raw.astype(float)
    if args.shift_ms:
        shift = int(rate_ref * args.shift_ms * 0.001)
        n = len(ref) - shift
        ref, nat = ref[:n], nat[shift : shift + n]
    m = parity.metrics(ref, nat, rate_ref)
    al = parity.aligned_waveform(ref, nat, rate_ref)
    ch = m["stereo"]
    out = {
        "spectrum_db": m["spectrum_db"],
        "envelope_db": m["envelope_db"],
        "level_delta_db": m["level_delta_db"],
        "side_mid_delta_db": ch["side_mid_delta_db"],
        "relative_rms_percent": m["relative_rms_percent"],
        "aligned_lag_samples": al["lag_samples"],
        "aligned_rms_percent": al["relative_rms_percent"],
        "lr_correlation": ch["lr_correlation"],
        "ref_dbfs": parity.rms_db(ref),
        "test_dbfs": parity.rms_db(nat),
    }
    print(json.dumps(out, indent=2))
    if args.detail:
        from scipy.signal import stft
        from scipy.ndimage import uniform_filter1d
        normalized = [a / max(float(np.sqrt(np.mean(a ** 2))), 1e-12) for a in (ref, nat)]
        nfft = round(rate_ref * .064)
        spectra = []
        for a in normalized:
            f, _, transform = stft(a.T, fs=rate_ref, nperseg=nfft, noverlap=round(nfft * .8125))
            power = np.mean(abs(transform) ** 2, axis=0)
            bands = np.array([power[(f >= lo) & (f < hi)].sum(axis=0) for lo, hi in zip(parity.BAND_EDGES, parity.BAND_EDGES[1:])])
            spectra.append(10 * np.log10(np.maximum(uniform_filter1d(bands, 5, axis=1), 1e-9)))
        weight = np.clip((spectra[0] + 55) / 38, 0, 1) ** 1.5
        err = np.minimum(abs(spectra[1] - spectra[0]), 38)
        wsum = float(np.sum(weight))
        signed = spectra[1] - spectra[0]
        print("Band (Hz)     weight%  wMeanErr  signedMean")
        for b, (lo, hi) in enumerate(zip(parity.BAND_EDGES, parity.BAND_EDGES[1:])):
            bw = float(np.sum(weight[b]))
            if bw <= 0:
                continue
            print(f"{lo:5.0f}-{hi:5.0f}   {100.0 * bw / wsum:6.2f}%    {float(np.sum(err[b] * weight[b]) / bw):5.2f}     {float(np.sum(signed[b] * weight[b]) / bw):+6.2f}")
        block = round(rate_ref * .05)
        env = [10 * np.log10(np.maximum(np.mean(a[:len(a) // block * block].reshape(-1, block, 2) ** 2, axis=(1, 2)), 1e-12)) for a in normalized]
        active = np.where(env[0] > -37)[0]
        diffs = [(abs(float(env[1][k] - env[0][k])), k, float(env[1][k] - env[0][k])) for k in active]
        print("Worst 8 active 50ms env blocks:")
        for _, k, d in sorted(diffs, reverse=True)[:8]:
            print(f"  t={k*0.05:4.2f}s  ref={env[0][k]:+6.2f}  test={env[1][k]:+6.2f}  diff={d:+6.2f}")


def cmd_rescore(args):
    """Import every *.SerumPreset of a probe directory, render it with the imported engine and score it against DIR/ref/<id>.wav."""
    import tempfile
    rows = []
    for preset in sorted(args.dir.glob("*.SerumPreset")):
        if args.only and args.only not in preset.stem:
            continue
        ref = args.dir / "ref" / f"{preset.stem}.wav"
        if not ref.is_file():
            continue
        imp = args.dir / "imp" / preset.stem
        (imp / "presets").mkdir(parents=True, exist_ok=True)
        cmd = [str(args.importer), "--in", str(preset), "--out", str(imp / "presets"), "--content-dir", str(imp / "content"),
               "--report", "--serum-root", str(args.serum_root)]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            sys.stderr.write(f"import failed for {preset}:\n{res.stderr}\n")
            continue
        sbp = imp / "presets" / f"{preset.stem}.sbpreset"
        for rule in args.patch:
            old, _, new = rule.partition("=>")
            sbp.write_text(sbp.read_text().replace(old, new))
        out = args.dir / f"rep-{args.tier}" / f"{preset.stem}.wav"
        out.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.NamedTemporaryFile("w", suffix=".tsv", delete=False) as tsv:
            tsv.write("\t".join([preset.stem, str(imp / "presets" / f"{preset.stem}.sbpreset"), args.notes, str(args.duration), str(out)]) + "\n")
        res = subprocess.run([str(args.render), "--manifest", tsv.name, "--user-dir", str(imp), "--tier", args.tier,
                              "--sr", "48000", "--bpm", str(args.bpm)] + (["--fx-budget", str(args.fx_budget)] if args.fx_budget >= 0 else []), capture_output=True, text=True)
        os.unlink(tsv.name)
        if res.returncode != 0 or not out.is_file():
            sys.stderr.write(f"render failed for {preset.stem}:\n{res.stderr}\n")
            continue
        parity = load_parity_module()
        rate, a = wavfile.read(ref)
        _, b = wavfile.read(out)
        to_f = lambda x: x.astype(float) / (1 << (x.dtype.itemsize * 8 - 1)) if np.issubdtype(x.dtype, np.integer) else x.astype(float)
        skip = int(round(args.skip * rate))
        n = min(len(a), len(b))
        m = parity.metrics(to_f(a)[skip:n], to_f(b)[skip:n], rate)
        rows.append((preset.stem, m["spectrum_db"], m["envelope_db"], m["level_delta_db"], m["stereo"]["side_mid_delta_db"]))
        print(f"{preset.stem:24s} spec {m['spectrum_db']:6.3f} env {m['envelope_db']:6.3f} level {m['level_delta_db']:+7.3f} s/m {m['stereo']['side_mid_delta_db']:+7.3f}")


def cmd_stereo_stats(args):
    """Per WAV: L, R, mid and side level (dBFS), side-mid ratio and L/R correlation over a time window, optionally side-mid per octave band."""
    edges = [(50, 100), (100, 200), (200, 400), (400, 800), (800, 1600), (1600, 3200), (3200, 6400), (6400, 12800)]
    for p in args.wavs:
        rate, d = _read_wav_float(p)
        seg = d[int(args.start * rate) : int(args.end * rate)] if args.end > 0 else d[int(args.start * rate):]
        db = lambda x: 20 * np.log10(max(float(np.sqrt(np.mean(x ** 2))), 1e-12))
        m, s = 0.5 * (seg[:, 0] + seg[:, 1]), 0.5 * (seg[:, 0] - seg[:, 1])
        corr = float(np.corrcoef(seg[:, 0], seg[:, 1])[0, 1]) if db(seg[:, 0]) > -100 and db(seg[:, 1]) > -100 else 0.0
        line = f"{p.stem:18s} L {db(seg[:, 0]):+7.2f} R {db(seg[:, 1]):+7.2f} M {db(m):+7.2f} S {db(s):+7.2f} S/M {db(s) - db(m):+7.2f} corr {corr:+.3f}"
        if args.bands:
            f = np.fft.rfftfreq(len(seg), 1.0 / rate)
            pm, ps = np.abs(np.fft.rfft(m)) ** 2, np.abs(np.fft.rfft(s)) ** 2
            line += " | " + " ".join(f"{10 * np.log10(max(ps[(f >= lo) & (f < hi)].sum(), 1e-20) / max(pm[(f >= lo) & (f < hi)].sum(), 1e-20)):+6.1f}" for lo, hi in edges)
        print(line)


def cmd_score_set(args):
    """Score every replay WAV of REPDIR against the reference WAV of the same name in REFDIR: spectrum, envelope, level and side-mid error, then the mean of the absolute values."""
    parity = load_parity_module()
    rows = []
    for rep in sorted(args.repdir.glob(args.glob)):
        ref = args.refdir / rep.name
        if not ref.is_file():
            continue
        rate, a = _read_wav_float(ref)
        _, b = _read_wav_float(rep)
        lo = int(args.start * rate)
        n = min(len(a), len(b)) if args.end <= 0 else min(len(a), len(b), int(args.end * rate))
        try:
            m = parity.metrics(a[lo:n], b[lo:n], rate)
        except ValueError:
            continue   # a silent reference window cannot be scored
        rows.append((rep.stem, m["spectrum_db"], m["envelope_db"], m["level_delta_db"], m["stereo"]["side_mid_delta_db"]))
        if not args.quiet:
            print(f"{rep.stem:20s} spec {rows[-1][1]:6.2f} env {rows[-1][2]:6.2f} level {rows[-1][3]:+7.2f} s/m {rows[-1][4]:+7.2f}")
    if rows:
        mean = lambda i: sum(abs(r[i]) for r in rows) / len(rows)
        print(f"mean of {len(rows)}: spec {mean(1):6.2f} env {mean(2):6.2f} |level| {mean(3):6.2f} |s/m| {mean(4):6.2f}")


def _route_notes(spec):
    notes = []
    for part in spec.split(","):
        n, v, start, length = part.split(":")
        notes.append((int(n), int(v), float(start), float(length)))
    return sorted(notes, key=lambda x: x[2])


def _route_env(t, note, args):
    # attack / decay / sustain / release envelope of a note, 0 .. 1; t is seconds since the note start
    on = note[3]
    if t < 0.0:
        return 0.0
    if t >= on:
        base = _route_env(on - 1e-9, note, args) if on > 0 else 0.0
        return max(0.0, base * (1.0 - (t - on) / args.release)) if args.release > 0 else 0.0
    if t < args.attack:
        return t / args.attack if args.attack > 0 else 1.0
    if t < args.attack + args.decay:
        return 1.0 + (args.sustain - 1.0) * (t - args.attack) / args.decay
    return args.sustain


def cmd_route_script(args):
    notes = _route_notes(args.notes)
    end = args.end if args.end > 0 else max(n[2] + n[3] for n in notes) + (args.release if args.source == "env" else 0.0) + 0.5
    times = []
    t = 0.0
    while t <= end + 1e-9:
        times.append(round(t, 6))
        t += args.step
    lines = []
    for t in times:
        started = [n for n in notes if n[2] <= t]
        last = started[-1] if started else None
        if args.source == "velocity":
            src = (last[1] / 127.0) if last else 0.0
        elif args.source == "env":
            src = _route_env(t - last[2], last, args) if last else 0.0
            src = src if last is not None else 0.0
        else:
            src = 0.5 + 0.5 * math.sin(2.0 * math.pi * (args.rate * t + args.phase)) if args.shape == "sine" else 1.0 - abs(2.0 * ((args.rate * t + args.phase) % 1.0) - 1.0)
        if args.notehz:
            span_, offs_ = (float (x) for x in args.notehz.split (":"))
            n = min (1.0, max (0.0, args.base + args.amount * src))
            value = 440.0 * 2.0 ** ((span_ * n - 69.0 + offs_) / 12.0)
        elif args.norm:
            lo_, hi_, skew_ = (float (x) for x in args.norm.split (":"))
            n = ((args.base - lo_) / (hi_ - lo_)) ** skew_ + args.amount * src
            value = lo_ + (hi_ - lo_) * min (1.0, max (0.0, n)) ** (1.0 / skew_)
        else:
            value = args.base + args.amount * src
        lines.append((t, min(args.max, max(args.min, value))))
    with open(args.out, "w") as f:
        for t, v in lines:
            f.write(f"{t:.6f} {v:.6f}\n")
    print(f"wrote {len(lines)} lines to {args.out} (replay with: synthyboy_fx_replay ... --script MODULE.KEY={args.out})")


def cmd_band_decay(args):
    """Per octave band: energy (dB) in consecutive windows and the decay time T60 (s) from the slope between --from and the point where the band has fallen --drop dB."""
    edges = [(50, 100), (100, 200), (200, 400), (400, 800), (800, 1600), (1600, 3200), (3200, 6400), (6400, 12800), (12800, 20000)]
    print("band Hz       " + "".join(f"{p.stem[:12]:>14s}" for p in args.wavs))
    cols = []
    for p in args.wavs:
        rate, d = _read_wav_float(p)
        m = 0.5 * (d[:, 0] + d[:, 1])
        n = int(args.win * rate)
        frames = [m[i : i + n] * np.hanning(n) for i in range(int(args.start * rate), len(m) - n, n)]
        spec = np.array([np.abs(np.fft.rfft(f)) ** 2 for f in frames])
        f = np.fft.rfftfreq(n, 1.0 / rate)
        col = []
        for lo, hi in edges:
            e = 10 * np.log10(np.maximum(spec[:, (f >= lo) & (f < hi)].sum(axis=1), 1e-20))
            top = int(np.argmax(e))
            end = top
            while end + 1 < len(e) and e[end + 1] > e[top] - args.drop:
                end += 1
            if end - top >= 2:
                slope = np.polyfit(np.arange(top, end + 1) * args.win, e[top : end + 1], 1)[0]
                col.append(-60.0 / slope if slope < -0.5 else 99.0)
            else:
                col.append(0.0)
        cols.append(col)
    for i, (lo, hi) in enumerate(edges):
        print(f"{lo:5d}-{hi:5d}   " + "".join(f"{c[i]:14.2f}" for c in cols))


def cmd_replay_slots(args):
    """Replay item3-<case>/ref/prefx.wav through an imported slot and score it against DIR/ref/<name>.wav (SPEC = name:case:slot)."""
    parity = load_parity_module()
    for spec in args.specs:
        name, case, slot = spec.split(":")
        imp = args.work_dir / "baseline-imports" / case
        sb = next(imp.glob("*.sbpreset"))
        out = args.dir / "rep" / f"{name}.wav"
        out.parent.mkdir(parents=True, exist_ok=True)
        out.unlink(missing_ok=True)
        cmd = [str(args.replay), str(sb), slot, str(args.work_dir / f"item3-{case}" / "ref" / "prefx.wav"), str(out), "--bpm", str(args.bpm)]
        if (imp / "content").exists():
            cmd += ["--content-dir", str(imp / "content")]
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        rate, ref = _read_wav_float(args.dir / "ref" / f"{name}.wav")
        _, tst = _read_wav_float(out)
        m = parity.metrics(ref, tst, rate)
        print(f"{name:14s} slot {slot:>2s} spec {m['spectrum_db']:6.3f} env {m['envelope_db']:6.3f} level {m['level_delta_db']:+7.3f} s/m {m['stereo']['side_mid_delta_db']:+7.3f} rms {m['relative_rms_percent']:6.1f}%")


def cmd_deconv(args):
    """Print deconvolved L/R impulse tap delays (ms:amp) across sliding time windows."""
    sr_d, dry = _read_wav_float(args.dry)
    _, wet = _read_wav_float(args.wet)
    if dry.ndim == 1:
        dry = np.stack([dry, dry], 1)
    if wet.ndim == 1:
        wet = np.stack([wet, wet], 1)
    win = int(round(args.len_ms * 1e-3 * sr_d))
    max_lag = int(round(args.max_ms * 1e-3 * sr_d))
    hann = np.hanning(win)
    t = args.start_ms
    while t <= args.end_ms + 1e-6:
        i0 = int(round(t * 1e-3 * sr_d))
        if i0 + win > min(len(dry), len(wet)):
            break
        parts = []
        for ch, cname in ((0, "L"), (1, "R")):
            x = 0.5 * (dry[i0 : i0 + win, 0] + dry[i0 : i0 + win, 1]) if args.side else dry[i0 : i0 + win, ch]
            if args.side and ch == 1:
                continue
            y_src = 0.5 * (wet[i0 : i0 + win, 0] - wet[i0 : i0 + win, 1]) if args.side else wet[i0 : i0 + win, ch]
            x = x * hann
            y = y_src * hann
            X = np.fft.rfft(x)
            Y = np.fft.rfft(y)
            pwr = np.abs(X) ** 2
            eps = 1e-3 * float(np.mean(pwr) + 1e-24)
            h = np.fft.irfft(Y * np.conj(X) / (pwr + eps), n=win)
            seg = h[:max_lag]
            # Find top 3 peaks (excluding lag 0) and print lag 0 separately
            idx_sort = np.argsort(np.abs(seg[2 : max_lag - 1]))[::-1] + 2
            chosen = []
            for k in idx_sort:
                if all(abs(k - c) > 3 for c in chosen):
                    chosen.append(int(k))
                    if len(chosen) >= args.peaks:
                        break
            pstrs = []
            for k in chosen:
                a, b, c = seg[k - 1], seg[k], seg[k + 1]
                denom = a - 2.0 * b + c
                delta = 0.5 * (a - c) / denom if abs(denom) > 1e-12 else 0.0
                ms = (k + max(-0.5, min(0.5, delta))) * 1000.0 / sr_d
                pstrs.append(f"{ms:5.2f}:{b:+.3f}")
            parts.append(f"{('S' if args.side else cname)}[0:{seg[0]:+.3f} " + " ".join(pstrs) + "]")
        print(f"t={t:6.1f}ms  " + "  ".join(parts))
        t += args.step_ms


def cmd_wav_sub(args):
    """Write A - B (sample by sample, shorter length) as a 32-bit float WAV; the difference of two captures of the same deterministic render isolates what one setting adds."""
    sr, a = _read_wav_float(args.a)
    sr_b, b = _read_wav_float(args.b)
    if sr != sr_b:
        raise SystemExit("sample rates differ")
    n = min(len(a), len(b))
    wavfile.write(args.out, sr, (a[:n] - b[:n]).astype(np.float32))
    print(f"wrote {args.out} ({n} frames, peak {float(np.max(np.abs(a[:n] - b[:n]))):.4f})")


def cmd_tf(args):
    """Print smoothed octave/third-octave transfer function dB (b relative to a) across 60 Hz .. 18 kHz."""
    sr, a = _read_wav_float(args.a)
    _, b = _read_wav_float(args.b)
    if a.ndim == 1: a = np.stack([a, a], 1)
    if b.ndim == 1: b = np.stack([b, b], 1)
    i0 = int(round(args.start * sr))
    i1 = min(len(a), len(b)) if args.end <= 0 else min(len(a), len(b), int(round(args.end * sr)))
    seg_a = 0.5 * (a[i0:i1, 0] + a[i0:i1, 1]) if args.mid else a[i0:i1, 0]
    seg_b = 0.5 * (b[i0:i1, 0] + b[i0:i1, 1]) if args.mid else b[i0:i1, 0]
    win = np.hanning(len(seg_a))
    A = np.abs(np.fft.rfft(seg_a * win)) ** 2
    B = np.abs(np.fft.rfft(seg_b * win)) ** 2
    f = np.fft.rfftfreq(len(seg_a), 1.0 / sr)
    freqs = [50, 71, 100, 141, 200, 283, 400, 566, 800, 1131, 1600, 2263, 3200, 4525, 6400, 9051, 12800, 16000, 18000]
    out = []
    for fc in freqs:
        m = (f >= fc / 1.1892) & (f < fc * 1.1892)
        ea = float(np.sum(A[m])) + 1e-24
        eb = float(np.sum(B[m])) + 1e-24
        out.append(f"{fc:5d}:{10 * math.log10(eb / ea):+6.2f}")
    print("  ".join(out))


def cmd_hall_fit(args):
    """Fit RBJ shelf curves for Hall Freq (low shelf) and FreqB (high shelf) against ref WAVs."""
    from scipy.optimize import minimize

    freqs = np.array([50, 71, 100, 141, 200, 283, 400, 566, 800, 1131, 1600, 2263, 3200, 4525, 6400, 9051, 12800, 16000, 18000], dtype=float)
    def tf_curve(p_a, p_b):
        sr, a = _read_wav_float(p_a)
        _, b = _read_wav_float(p_b)
        i0, i1 = int(0.3 * sr), int(3.0 * sr)
        sa = 0.5 * (a[i0:i1, 0] + a[i0:i1, 1]) if a.ndim > 1 else a[i0:i1]
        sb = 0.5 * (b[i0:i1, 0] + b[i0:i1, 1]) if b.ndim > 1 else b[i0:i1]
        win = np.hanning(len(sa))
        A = np.abs(np.fft.rfft(sa * win)) ** 2
        B = np.abs(np.fft.rfft(sb * win)) ** 2
        f = np.fft.rfftfreq(len(sa), 1.0 / sr)
        vals = []
        for fc in freqs:
            m = (f >= fc / 1.1892) & (f < fc * 1.1892)
            vals.append(10.0 * math.log10((float(np.sum(B[m])) + 1e-24) / (float(np.sum(A[m])) + 1e-24)))
        return sr, np.array(vals)

    def rbj_mag_db(sr, fc, S, gain_db, high=False):
        A = 10.0 ** (gain_db / 40.0)
        w0 = 2.0 * math.pi * fc / sr
        cw, sw = math.cos(w0), math.sin(w0)
        alpha = sw * 0.5 * math.sqrt(max(1e-6, (A + 1.0 / A) * (1.0 / S - 1.0) + 2.0))
        sqA2 = 2.0 * math.sqrt(A) * alpha
        if not high:
            b0 = A * ((A + 1) - (A - 1) * cw + sqA2)
            b1 = 2 * A * ((A - 1) - (A + 1) * cw)
            b2 = A * ((A + 1) - (A - 1) * cw - sqA2)
            a0 = (A + 1) + (A - 1) * cw + sqA2
            a1 = -2 * ((A - 1) + (A + 1) * cw)
            a2 = (A + 1) + (A - 1) * cw - sqA2
        else:
            b0 = A * ((A + 1) + (A - 1) * cw + sqA2)
            b1 = -2 * A * ((A - 1) + (A + 1) * cw)
            b2 = A * ((A + 1) + (A - 1) * cw - sqA2)
            a0 = (A + 1) - (A - 1) * cw + sqA2
            a1 = 2 * ((A - 1) - (A + 1) * cw)
            a2 = (A + 1) - (A - 1) * cw - sqA2
        z = np.exp(-1j * 2.0 * math.pi * freqs / sr)
        h = (b0 + b1 * z + b2 * z * z) / (a0 + a1 * z + a2 * z * z)
        return 20.0 * np.log10(np.maximum(np.abs(h), 1e-9))

    d = args.dir / "ref"
    sr, _ = _read_wav_float(d / "fq0.wav")
    fq_cases = [(0.15, "fq15"), (0.30, "fq30"), (0.45, "fq45"), (0.60, "fq60"), (0.80, "fq80"), (1.00, "fq100")]
    fq_ref = [(x, tf_curve(d / "fq0.wav", d / f"{n}.wav")[1]) for x, n in fq_cases]
    res_lo = minimize(lambda p: sum(float(np.mean((rbj_mag_db(sr, p[0], p[1], p[2] * (x ** p[3]), False) - y) ** 2)) for x, y in fq_ref), [350.0, 0.55, -25.0, 2.0], bounds=[(50, 2000), (0.1, 2.0), (-40, -5), (1.0, 4.0)])
    print(f"FQ RBJ lowShelf: fc={res_lo.x[0]:.2f} Hz  S={res_lo.x[1]:.4f}  G={res_lo.x[2]:.3f} dB  pow={res_lo.x[3]:.3f}  rms_err={math.sqrt(res_lo.fun / len(fq_ref)):.3f} dB")

    fb_cases = [(0.25, "fb25"), (0.35, "fb35"), (0.50, "fb50"), (0.75, "fb75"), (1.00, "fb100")]
    fb_ref = [(x, tf_curve(d / "fb0.wav", d / f"{n}.wav")[1]) for x, n in fb_cases]
    res_hi = minimize(lambda p: sum(float(np.mean((rbj_mag_db(sr, p[0], p[1], p[2] * (x ** p[3]), True) - y) ** 2)) for x, y in fb_ref), [1600.0, 0.5, -24.0, 2.0], bounds=[(200, 8000), (0.1, 2.0), (-40, -5), (1.0, 4.0)])
    print(f"FB RBJ highShelf: fc={res_hi.x[0]:.2f} Hz  S={res_hi.x[1]:.4f}  G={res_hi.x[2]:.3f} dB  pow={res_hi.x[3]:.3f}  rms_err={math.sqrt(res_hi.fun / len(fb_ref)):.3f} dB")

    def fo_mag_db(sr, fc, gain_db, high=False):
        r = 10.0 ** (gain_db / 40.0)
        t0 = math.tan(math.pi * fc / sr)
        if high:
            b0, b1 = t0 + r, t0 - r
            a0, a1 = t0 + 1.0 / r, t0 - 1.0 / r
        else:
            b0, b1 = r * t0 + 1.0, r * t0 - 1.0
            a0, a1 = t0 / r + 1.0, t0 / r - 1.0
        z = np.exp(-1j * 2.0 * math.pi * freqs / sr)
        h = (b0 + b1 * z) / (a0 + a1 * z)
        return 20.0 * np.log10(np.maximum(np.abs(h), 1e-9))

    res_lo1 = minimize(lambda p: sum(float(np.mean((fo_mag_db(sr, p[0], p[1] * (x ** p[2]), False) - y) ** 2)) for x, y in fq_ref), [350.0, -25.0, 2.0], bounds=[(50, 2000), (-40, -5), (1.0, 4.0)])
    print(f"FQ 1st-order LS:  fc={res_lo1.x[0]:.2f} Hz  G={res_lo1.x[1]:.3f} dB  pow={res_lo1.x[2]:.3f}  rms_err={math.sqrt(res_lo1.fun / len(fq_ref)):.3f} dB")
    res_hi1 = minimize(lambda p: sum(float(np.mean((fo_mag_db(sr, p[0], p[1] * (x ** p[2]), True) - y) ** 2)) for x, y in fb_ref), [1600.0, -24.0, 2.0], bounds=[(200, 8000), (-40, -5), (1.0, 4.0)])
    print(f"FB 1st-order HS:  fc={res_hi1.x[0]:.2f} Hz  G={res_hi1.x[1]:.3f} dB  pow={res_hi1.x[2]:.3f}  rms_err={math.sqrt(res_hi1.fun / len(fb_ref)):.3f} dB")


def cmd_nl_curve(args):
    """Compare a saturated wet capture against a scaled linear reference sample-by-sample and fit common saturators."""
    sr_r, lin = _read_wav_float(args.lin)
    sr_w, sat = _read_wav_float(args.sat)
    n = min(len(lin), len(sat))
    i0 = int(round(args.start * sr_r))
    i1 = n if args.end <= 0 else min(n, int(round(args.end * sr_r)))
    gain = 10.0 ** (args.gain_db / 20.0)
    master = 10.0 ** (args.master_db / 20.0)
    x = (lin[i0:i1] / master) * gain
    y = sat[i0:i1] / master
    if args.dump_count > 0:
        if args.dump_start < 0:
            imax = int(np.argmax(x[:, 0]))
            imin = int(np.argmin(x[:, 0]))
            half = args.dump_count // 2
            for label, center in [("max +x", imax), ("min -x", imin)]:
                d0 = max(0, center - half)
                d1 = min(len(x), center + half)
                print(f"Around {label} (frame {center}, frames {d0}..{d1-1}):")
                for k in range(d0, d1):
                    r_str = f"  Rx={x[k,1]:+8.4f} Ry={y[k,1]:+8.4f}" if x.shape[1] > 1 else ""
                    print(f"  [{k:5d}] Lx={x[k,0]:+9.5f} Ly={y[k,0]:+9.5f} d={y[k,0]-x[k,0]:+8.5f}{r_str}")
        else:
            d0 = max(0, args.dump_start)
            d1 = min(len(x), d0 + args.dump_count)
            print(f"Samples {d0}..{d1-1}:")
            for k in range(d0, d1):
                r_str = f"  Rx={x[k,1]:+8.4f} Ry={y[k,1]:+8.4f}" if x.shape[1] > 1 else ""
                print(f"  [{k:5d}] Lx={x[k,0]:+9.5f} Ly={y[k,0]:+9.5f} d={y[k,0]-x[k,0]:+8.5f}{r_str}")
    if args.check_clip:
        from scipy.signal import lfilter
        fc = 12.0
        dc = math.tan(math.pi * fc / sr_r)
        b_hp = np.array([1.0, -1.0]) / (1.0 + dc)
        a_hp = np.array([1.0, (dc - 1.0) / (1.0 + dc)])
        # Test roundtrip: estimate pre-HPF input via leaky inverse or compare L channel y_max/y_min context
        ymax_i = int(np.argmax(y[:, 0]))
        ymin_i = int(np.argmin(y[:, 0]))
        for label, ci in [("argmax y", ymax_i), ("argmin y", ymin_i)]:
            s0, s1 = max(0, ci - 6), min(len(y), ci + 7)
            print(f"Around {label} (frame {ci}, L ch):")
            for k in range(s0, s1):
                print(f"  [{k:5d}] x={x[k,0]:+9.5f}  y={y[k,0]:+9.5f}  d={y[k,0]-x[k,0]:+9.5f}")
        # Grid search clamp C followed by 12 Hz HPF on (inv_hp(x)): since H(inv_hp(x)) == x, integrate x with R_inv=(1-dc)/(1+dc)?
        # Note x = H(u), and exact u recovery (up to DC=0): u[n] = (1+dc)*x[n] - (dc-1)*x_prev? No: (1+dc)*y[n] + (dc-1)*y[n-1] = x[n] - x[n-1], so u[n] = cumsum((1+dc)*x[n] + (dc-1)*x[n-1])? Wait: y[n]*(1+dc) + y[n-1]*(dc-1) = u[n] - u[n-1].
        # Exact inverse of b=(1,-1)/(1+dc), a=(1,(dc-1)/(1+dc)) assuming u[-1]=y[-1]=0:
        u = np.cumsum((1.0 + dc) * x[:, 0] + (dc - 1.0) * np.concatenate([[0.0], x[:-1, 0]]))
        v = np.cumsum((1.0 + dc) * y[:, 0] + (dc - 1.0) * np.concatenate([[0.0], y[:-1, 0]]))
        lin_mask = np.abs(u) > 0.05
        lin_mask &= np.abs(u) < 1.2
        if np.any(lin_mask):
            slope = float(np.dot(u[lin_mask], v[lin_mask]) / np.dot(u[lin_mask], u[lin_mask]))
            print(f"Linear pre-HPF slope v/u (0.05<|u|<1.2): {slope:.6f} ({20*math.log10(slope):+.4f} dB rel)")
        au = np.abs(u)
        sv = np.sign(u) * v
        print("Binned u vs v = invHPF(y) (pre-HPF transfer curve):")
        for lo, hi in [(1.5,1.8),(1.8,2.0),(2.0,2.1),(2.1,2.2),(2.2,2.25),(2.25,2.3),(2.3,2.33),(2.33,2.36),(2.36,2.4),(2.4,2.5),(2.5,2.7),(2.7,3.0),(3.0,4.0),(4.0,6.0),(6.0,10.0),(10.0,22.0)]:
            m = (au >= lo) & (au < hi)
            if np.sum(m) >= 5:
                print(f"  |u| [{lo:5.2f},{hi:5.2f}) n={int(np.sum(m)):5d}  med|u|={float(np.median(au[m])):7.4f}  med(v)={float(np.median(sv[m])):7.4f}  std(v)={float(np.std(sv[m])):6.4f}")
        best_c, best_rmse = 0.0, 1e9
        for c in np.linspace(1.5, 3.5, 401):
            pred = lfilter(b_hp, a_hp, np.clip(u, -c, c))
            err = float(np.sqrt(np.mean((pred - y[:, 0]) ** 2)))
            if err < best_rmse:
                best_c, best_rmse = float(c), err
        pred = lfilter(b_hp, a_hp, np.clip(u, -best_c, best_c))
        resid = y[:, 0] - pred
        print(f"HPF(clamp(u, ±{best_c:.4f})): rmse={best_rmse:.5f}  max|resid|={np.max(np.abs(resid)):.5f} at frame {int(np.argmax(np.abs(resid)))}")
        top = np.argsort(-np.abs(resid))[:10]
        print("Top 10 |y - HPF(clamp)| frames:")
        for k in top:
            print(f"  [{int(k):5d}] x={x[k,0]:+9.5f}  u={u[k]:+9.5f}  y={y[k,0]:+9.5f}  pred={pred[k]:+9.5f}  resid={resid[k]:+9.5f}")
    xf = x.reshape(-1)
    yf = y.reshape(-1)
    ax = np.abs(xf)
    print(f"Samples={len(xf)} peak|x|={np.max(ax):.4f} rms(x)={np.sqrt(np.mean(xf*xf)):.4f} peak|y|={np.max(np.abs(yf)):.4f} rms(y)={np.sqrt(np.mean(yf*yf)):.4f}")
    edges = np.linspace(0.0, float(np.percentile(ax, 99.95)), args.bins + 1)
    for b in range(args.bins):
        lo, hi = edges[b], edges[b + 1]
        m = (ax >= lo) & (ax < hi)
        if np.sum(m) < 20:
            continue
        xm = float(np.median(ax[m]))
        ym = float(np.median(np.sign(xf[m]) * yf[m]))
        ratio = ym / xm if xm > 1e-9 else 1.0
        print(f"  |x| [{lo:6.3f},{hi:6.3f}) n={int(np.sum(m)):6d}  med|x|={xm:7.4f}  med(y)={ym:7.4f}  y/x={ratio:7.4f}")
    for name, fn in [
        ("tanh(x/T)*T", lambda x, t: t * np.tanh(x / t)),
        ("T*x/(T+|x|)", lambda x, t: t * x / (t + np.abs(x))),
        ("T*2/pi*atan(pi*x/(2T))", lambda x, t: (2.0 * t / math.pi) * np.arctan((math.pi / (2.0 * t)) * x)),
        ("clamp(x,-T,T)", lambda x, t: np.clip(x, -t, t)),
    ]:
        best_t, best_err = 0.0, 1e9
        for t in np.linspace(0.5, 20.0, 391):
            err = float(np.sqrt(np.mean((fn(xf, float(t)) - yf) ** 2)))
            if err < best_err:
                best_t, best_err = float(t), err
        print(f"Fit {name:24s}: T={best_t:7.4f} ({20*math.log10(best_t):+6.2f} dBFS)  rmse={best_err:.5f}")


def cmd_find_unit(args):
    """Print `PRESET RACK SLOT` of factory presets that hold an enabled unit of the type, never a preset of the survey or holdout manifests."""
    skip = set()
    for mf in sorted((Path(__file__).resolve().parent.parent / "tools" / "preset-render").glob("serum-factory-*.json")):
        for c in json.loads(mf.read_text()).get("cases", []):
            skip.add(c.get("preset"))
    root = args.serum_root / "Presets" / "Factory"
    found = 0
    for path in sorted(root.rglob("*.SerumPreset")):
        rel = str(path.relative_to(root))
        if rel in skip:
            continue
        try:
            _, _, _, data, _ = decode_serum_cbor(path)
        except Exception:
            continue
        for rk in ("FXRack0", "FXRack1", "FXRack2"):
            for i, entry in enumerate(data.get(rk, {}).get("FX", []) if isinstance(data.get(rk), dict) else []):
                try:
                    name, on, _ = fx_slot_info(entry)
                except AttributeError:   # a unit whose plainParams is not a map (an empty unit): not a template
                    continue
                if name and name.rstrip("0123456789") == args.unit and on:
                    print(f"{rel}\t{rk}\t{i}")
                    found += 1
        if found >= args.count:
            break
    sys.exit(0 if found else 1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_ins = sub.add_parser("inspect", help="Inspect FX racks and import reports for manifest cases")
    p_ins.add_argument("--manifest", type=Path, default=Path("tools/preset-render/serum-factory-holdout.json"))
    p_ins.add_argument("--preset-root", type=Path, default=SERUM_ROOT_DEFAULT / "Presets/Factory")
    p_ins.add_argument("--serum-root", type=Path, default=SERUM_ROOT_DEFAULT)
    p_ins.add_argument("--importer", type=Path, default=IMPORTER_DEFAULT)
    p_ins.add_argument("--out", type=Path, required=True)
    p_ins.add_argument("--case", help="Single case id")
    p_ins.add_argument("--verbose", "-v", action="store_true")
    p_ins.set_defaults(func=cmd_inspect)

    p_stg = sub.add_parser("stages", help="Generate cumulative stage .SerumPreset files for an FX rack")
    p_stg.add_argument("--preset", type=Path, required=True)
    p_stg.add_argument("--rack", default="FXRack0")
    p_stg.add_argument("--all-racks", action="store_true")
    p_stg.add_argument("--no-fx-mod", action="store_true")
    p_stg.add_argument("--set-top", action="append", default=[], help="TopKey.kParamName=value on a top-level module")
    p_stg.add_argument("--set-fx", action="append", default=[], help="RACK.INDEX.kParamName=value on one FX slot of every stage preset (for example FXRack0.2.kParamDimEWet=0)")
    p_stg.add_argument("--out", type=Path, required=True)
    p_stg.set_defaults(func=cmd_stages)

    p_iso = sub.add_parser("isolate", help="Isolate one FX slot and optionally override plainParams")
    p_iso.add_argument("--preset", type=Path, required=True)
    p_iso.add_argument("--rack", default="FXRack0")
    p_iso.add_argument("--only-slot", type=int, required=True)
    p_iso.add_argument("--in-place", action="store_true", help="keep a rack 1 / 2 slot in its own rack instead of moving it to rack 0")
    p_iso.add_argument("--no-mod", action="store_true")
    p_iso.add_argument("--no-fx-mod", action="store_true")
    p_iso.add_argument("--set-top", action="append", default=[], help="TopKey.kParamName=value on a top-level module of the preset (for example Global0.kParamFXBus1Dest=0 or Oscillator1.kParamEnable=0)")
    p_iso.add_argument("--set", dest="set_fx_param", action="append", default=[], help="kParamName=value")
    p_iso.add_argument("--out", type=Path, required=True)
    p_iso.set_defaults(func=cmd_isolate)

    p_cap = sub.add_parser("capture", help="Capture reference WAVs for one or more .SerumPreset files")
    p_cap.add_argument("presets", nargs="+", type=Path)
    p_cap.add_argument("--out", type=Path, required=True)
    p_cap.add_argument("--runner", type=Path, default=RUNNER_DEFAULT)
    p_cap.add_argument("--notes", default=FACTORY_NOTES)
    p_cap.add_argument("--duration", type=float, default=4.0)
    p_cap.add_argument("--rate", type=int, default=48000)
    p_cap.add_argument("--bpm", type=float, default=120.0)
    p_cap.add_argument("--playing", action="store_true")
    p_cap.add_argument("--force", action="store_true")
    p_cap.set_defaults(func=cmd_capture)

    p_res = sub.add_parser("residual", help="Analyze channel-wise dry/wet residual and lags")
    p_res.add_argument("ref", type=Path)
    p_res.add_argument("test", type=Path)
    p_res.add_argument("--dry", type=Path)
    p_res.set_defaults(func=cmd_residual)

    p_mc = sub.add_parser("make-clean", help="Build a clean deterministic single-oscillator probe preset")
    p_mc.add_argument("--template", type=Path, required=True)
    p_mc.add_argument("--rack", default="FXRack0")
    p_mc.add_argument("--only-slot", type=int, default=None)
    p_mc.add_argument("--pan", type=float, default=0.0, help="-50 L, 0 center, +50 R")
    p_mc.add_argument("--keep-fx-mod", action="store_true", help="keep the ModSlots that target the isolated FX slot and the routes into the Macros (a Wet route that reads a macro keeps its velocity and mod wheel inputs)")
    p_mc.add_argument("--sustain", action="store_true", help="Full sustain Env0 instead of 40ms burst")
    p_mc.add_argument("--noise", action="store_true", help="use NoiseOsc3 white noise instead of sawtooth Oscillator0")
    p_mc.add_argument("--set", dest="set_fx_param", action="append", default=[], help="kParamName=value")
    p_mc.add_argument("--osc-volume", type=float, default=0.5, help="volume of the probe oscillator (the level of the probe signal; default 0.5)")
    p_mc.add_argument("--table", default="", help="wavetable of the probe oscillator, a path under SERUM_ROOT/Tables (default: the sawtooth); the table replaces the embedded one")
    p_mc.add_argument("--embed", default="", help="WAV file whose samples become the one-frame table of the probe oscillator (a clean sine: scripts/serum-make-table.py OUT.wav --shape sine --amp A)")
    p_mc.add_argument("--osc1", default="", help="VOLUME:OCTAVE:COARSE, a second probe saw oscillator (Oscillator1) with that volume, octave and semitone offset against the played note")
    p_mc.add_argument("--move-slot", action="append", default=[], help="FROM:TO, move the slot FROM of --rack to position TO (the list keeps its length; --only-slot counts after the move)")
    p_mc.add_argument("--keep-routing", action="store_true", help="keep the template routing slot of oscillator 1 (destination and bus sends)")
    p_mc.add_argument("--in-place", action="store_true", help="keep the isolated slot in its own rack (default: move a rack 1 / 2 slot to rack 0)")
    p_mc.add_argument("--route", dest="set_route", action="append", default=[], help="oscillator 1 routing slot parameter, kParamName=value (e.g. kParamFXBus1Level=50)")
    p_mc.add_argument("--global", dest="set_global", action="append", default=[], help="global parameter, kParamName=value (e.g. kParamFXBus1Vol=0.5)")
    p_mc.add_argument("--env", dest="set_env", action="append", default=[], help="Env0 parameter, kParamName=value (e.g. kParamSustain=0.1)")
    p_mc.add_argument("--bare", action="store_true", help="the isolated unit keeps only kParamEnable: every other parameter is absent, so the instrument takes its own default (the --set values are applied after)")
    p_mc.add_argument("--out", type=Path, required=True)
    p_mc.set_defaults(func=cmd_make_clean)

    p_win = sub.add_parser("windows", help="Print L/R RMS dBFS in time windows")
    p_win.add_argument("wav", type=Path)
    p_win.add_argument("--step-ms", type=float, default=250.0)
    p_win.set_defaults(func=cmd_windows)

    p_bnd = sub.add_parser("bands", help="Compare mid/side octave-band energy between two WAVs")
    p_bnd.add_argument("ref", type=Path)
    p_bnd.add_argument("test", type=Path)
    p_bnd.set_defaults(func=cmd_bands)

    p_cmp = sub.add_parser("compare", help="Compare reference and test stereo WAVs")
    p_cmp.add_argument("ref", type=Path)
    p_cmp.add_argument("test", type=Path)
    p_cmp.add_argument("--shift-ms", type=float, default=0.0, help="compare ref from 0 with test from this offset (the test is the same material played later)")
    p_cmp.add_argument("--detail", action="store_true", help="print per-band weighted spectrum_db and worst 50ms envelope errors")
    p_cmp.set_defaults(func=cmd_compare)

    p_etf = sub.add_parser("echo-tf", help="Measure gain and frequency response of one delayed window vs dry")
    p_etf.add_argument("dry", type=Path)
    p_etf.add_argument("wet", type=Path)
    p_etf.add_argument("--dry-start-ms", type=float, default=0.0)
    p_etf.add_argument("--wet-start-ms", type=float, default=250.0)
    p_etf.add_argument("--len-ms", type=float, default=250.0)
    p_etf.add_argument("--dry-ch", type=int, default=0)
    p_etf.add_argument("--wet-ch", type=int, default=0)
    p_etf.add_argument("--find-taps", action="store_true")
    p_etf.add_argument("--sub-dry", action="store_true")
    p_etf.add_argument("--harmonics", action="store_true")
    p_etf.set_defaults(func=cmd_echo_tf)

    p_rq = sub.add_parser("report-query", help="Query entries in report.json files matching a substring")
    p_rq.add_argument("dir", type=Path)
    p_rq.add_argument("pattern")
    p_rq.add_argument("--all", action="store_true")
    p_rq.set_defaults(func=cmd_report_query)

    p_dk = sub.add_parser("dump-key", help="Print the top-level keys with a prefix (Macro, Env, LFO, ...)")
    p_dk.add_argument("preset", type=Path)
    p_dk.add_argument("prefix")
    p_dk.add_argument("--width", type=int, default=400)
    p_dk.set_defaults(func=cmd_dump_key)

    p_dm = sub.add_parser("dump-mod", help="Print the ModSlots that have a source")
    p_dm.add_argument("preset", type=Path)
    p_dm.add_argument("--only", default="", help="substring filter, e.g. FXDelay")
    p_dm.set_defaults(func=cmd_dump_mod)

    p_dfx = sub.add_parser("dump-fx", help="Print enabled FX plainParams of a .SerumPreset")
    p_dfx.add_argument("preset", type=Path)
    p_dfx.add_argument("--all", action="store_true")
    p_dfx.add_argument("--raw", action="store_true", help="print the whole FXHyperD block (every field, not only plainParams)")
    p_dfx.add_argument("--raw-type", default="", help="with --raw, also print the whole block of this module type (for example FXReverb)")
    p_dfx.set_defaults(func=cmd_dump_fx)

    p_rs = sub.add_parser("reverb-stats", help="Print total RMS, S/M, windowed decay and T60 for WAVs")
    p_rs.add_argument("wavs", nargs="+", type=Path)
    p_rs.set_defaults(func=cmd_reverb_stats)

    p_sr = sub.add_parser("score-rack", help="Replay and score all captured stages for cases")
    p_sr.add_argument("--work-dir", type=Path, default=WORK_DIR_DEFAULT)
    p_sr.add_argument("--cases", default="pad,keys,bass,bell,chord,pluck,lead,brass")
    p_sr.add_argument("--replay", type=Path, default=Path("build-dev/tools/preset-render/synthyboy_fx_replay"))
    p_sr.add_argument("--bpm", type=float, default=120.0)
    p_sr.set_defaults(func=cmd_score_rack)

    p_cc = sub.add_parser("chain-check", help="Replay our render of stage N-1 through the unit stage N adds and compare with our render of stage N (after rescore of a stages directory)")
    p_cc.add_argument("dir", type=Path)
    p_cc.add_argument("--render-sub", default="rep-high")
    p_cc.add_argument("--ref-sub", default="ref")
    p_cc.add_argument("--start", type=float, default=3.0, help="skip the first seconds (the lead-in)")
    p_cc.add_argument("--replay", type=Path, default=Path("build-dev/tools/preset-render/synthyboy_fx_replay"))
    p_cc.add_argument("--bpm", type=float, default=120.0)
    p_cc.set_defaults(func=cmd_chain_check)

    p_rs2 = sub.add_parser("rescore", help="Import, render and score every probe preset of a directory against its ref/ captures")
    p_rs2.add_argument("dir", type=Path)
    p_rs2.add_argument("--only", default="")
    p_rs2.add_argument("--tier", default="high", choices=["low", "medium", "high"])
    p_rs2.add_argument("--fx-budget", type=int, default=-1, help="replace the FX budget of the tier (percent of a block, 0 = unlimited); a measurement option, the budget table is not changed")
    p_rs2.add_argument("--notes", default=FACTORY_NOTES)
    p_rs2.add_argument("--duration", type=float, default=4.0)
    p_rs2.add_argument("--bpm", type=float, default=120.0)
    p_rs2.add_argument("--skip", type=float, default=0.0, help="seconds cut from the start of both captures before the metrics (the lead-in of a take)")
    p_rs2.add_argument("--importer", type=Path, default=IMPORTER_DEFAULT)
    p_rs2.add_argument("--render", type=Path, default=Path("build-dev/tools/preset-render/synthyboy_ref_render"))
    p_rs2.add_argument("--serum-root", type=Path, default=SERUM_ROOT_DEFAULT)
    p_rs2.add_argument("--patch", action="append", default=[], help="FROM=>TO text replaced in every imported .sbpreset before it is rendered (a measurement of a changed value, for example \"bus1.destination\":1=>\"bus1.destination\":0)")
    p_rs2.set_defaults(func=cmd_rescore)

    p_rp = sub.add_parser("replay-slots", help="Replay a case prefx capture through imported slots and score against DIR/ref captures")
    p_rp.add_argument("dir", type=Path)
    p_rp.add_argument("specs", nargs="+", help="name:case:slot")
    p_rp.add_argument("--work-dir", type=Path, default=WORK_DIR_DEFAULT)
    p_rp.add_argument("--replay", type=Path, default=Path("build-dev/tools/preset-render/synthyboy_fx_replay"))
    p_rp.add_argument("--bpm", type=float, default=120.0)
    p_rp.set_defaults(func=cmd_replay_slots)

    p_ss = sub.add_parser("stereo-stats", help="Print L, R, mid, side level, side-mid ratio and L/R correlation of WAVs over a time window")
    p_ss.add_argument("wavs", nargs="+", type=Path)
    p_ss.add_argument("--start", type=float, default=0.3)
    p_ss.add_argument("--end", type=float, default=1.2)
    p_ss.add_argument("--bands", action="store_true", help="append the side-mid ratio per octave band (50 Hz .. 12.8 kHz)")
    p_ss.set_defaults(func=cmd_stereo_stats)

    p_sc = sub.add_parser("score-set", help="Score every replay WAV of a directory against the same-named reference WAV of another directory")
    p_sc.add_argument("refdir", type=Path)
    p_sc.add_argument("repdir", type=Path)
    p_sc.add_argument("--glob", default="*.wav")
    p_sc.add_argument("--start", type=float, default=0.25, help="skip the first seconds")
    p_sc.add_argument("--end", type=float, default=0.0, help="score only up to this time in seconds (0 = the whole file)")
    p_sc.add_argument("--quiet", action="store_true", help="print only the mean line")
    p_sc.set_defaults(func=cmd_score_set)

    p_bd = sub.add_parser("band-decay", help="Per octave band decay time T60 of the mid signal of WAVs (tail of a burst)")
    p_bd.add_argument("wavs", nargs="+", type=Path)
    p_bd.add_argument("--start", type=float, default=0.2)
    p_bd.add_argument("--win", type=float, default=0.1)
    p_bd.add_argument("--drop", type=float, default=30.0, help="fit until the band energy has fallen this many dB below its peak")
    p_bd.set_defaults(func=cmd_band_decay)

    p_rt = sub.add_parser("route-script", help="Write the --script file of synthyboy_fx_replay for a modulation route (velocity, env or lfo) over the note script of the probe")
    p_rt.add_argument("--source", choices=["velocity", "env", "lfo"], required=True)
    p_rt.add_argument("--notes", default=FACTORY_NOTES, help="note:velocity:start:length,... as in capture --notes")
    p_rt.add_argument("--base", type=float, required=True, help="plain value of the module key when the source is 0")
    p_rt.add_argument("--amount", type=float, required=True, help="plain value added when the source is 1 (negative lowers it)")
    p_rt.add_argument("--min", type=float, default=-1e9)
    p_rt.add_argument("--max", type=float, default=1e9)
    p_rt.add_argument("--step", type=float, default=0.01, help="seconds between the lines")
    p_rt.add_argument("--end", type=float, default=0.0, help="last time in seconds (0 = after the last note off plus the release)")
    p_rt.add_argument("--attack", type=float, default=0.0, help="env: seconds")
    p_rt.add_argument("--decay", type=float, default=0.0, help="env: seconds")
    p_rt.add_argument("--sustain", type=float, default=1.0, help="env: level 0 .. 1")
    p_rt.add_argument("--release", type=float, default=0.1, help="env: seconds")
    p_rt.add_argument("--rate", type=float, default=1.0, help="lfo: Hz")
    p_rt.add_argument("--phase", type=float, default=0.0, help="lfo: start phase in periods")
    p_rt.add_argument("--shape", choices=["sine", "tri"], default="sine")
    p_rt.add_argument("--notehz", default="", metavar="SPAN:OFFSET", help="note scale parameter (importer Conv::noteHz): --base and --amount are in the knob domain 0..1, value = 440 * 2 ^ ((SPAN * knob - 69 + OFFSET) / 12) Hz")
    p_rt.add_argument("--norm", default="", metavar="MIN:MAX:SKEW", help="exp_skew parameter: --base is the plain value, --amount a normalised amount (0.2588 for 25.88 percent); normalised = ((plain - MIN) / (MAX - MIN)) ^ SKEW")
    p_rt.add_argument("--out", type=Path, required=True)
    p_rt.set_defaults(func=cmd_route_script)

    p_dc = sub.add_parser("deconv", help="Deconvolve impulse taps (lag ms : gain) across time windows")
    p_dc.add_argument("dry", type=Path)
    p_dc.add_argument("wet", type=Path)
    p_dc.add_argument("--start-ms", type=float, default=150.0)
    p_dc.add_argument("--step-ms", type=float, default=100.0)
    p_dc.add_argument("--end-ms", type=float, default=1900.0)
    p_dc.add_argument("--len-ms", type=float, default=80.0)
    p_dc.add_argument("--max-ms", type=float, default=12.0)
    p_dc.add_argument("--peaks", type=int, default=3)
    p_dc.add_argument("--side", action="store_true", help="deconvolve Side 0.5*(L-R) against Mid dry")
    p_dc.set_defaults(func=cmd_deconv)

    p_nl = sub.add_parser("nl-curve", help="Sample-by-sample saturation curve fit between linear ref WAV and saturated WAV")
    p_nl.add_argument("lin", type=Path)
    p_nl.add_argument("sat", type=Path)
    p_nl.add_argument("--gain-db", type=float, required=True, help="extra IR gain applied in sat relative to lin (dB)")
    p_nl.add_argument("--master-db", type=float, default=0.0, help="master gain already baked into WAVs (dB)")
    p_nl.add_argument("--start", type=float, default=0.25)
    p_nl.add_argument("--end", type=float, default=0.0)
    p_nl.add_argument("--bins", type=int, default=16)
    p_nl.add_argument("--dump-start", type=int, default=0, help="frame index relative to --start to print sample pairs (-1 = around max +x and min -x)")
    p_nl.add_argument("--dump-count", type=int, default=0, help="number of frames to print from --dump-start")
    p_nl.add_argument("--check-clip", action="store_true", help="check peak|y| locations and test clamp + 12 Hz HPF residuals")
    p_nl.set_defaults(func=cmd_nl_curve)

    p_ws = sub.add_parser("wav-sub", help="Write A minus B (sample by sample) as a float WAV")
    p_ws.add_argument("a", type=Path)
    p_ws.add_argument("b", type=Path)
    p_ws.add_argument("out", type=Path)
    p_ws.set_defaults(func=cmd_wav_sub)

    p_tf = sub.add_parser("tf", help="Third-octave transfer function dB (wav b minus wav a) across 50 Hz .. 18 kHz")
    p_tf.add_argument("a", type=Path)
    p_tf.add_argument("b", type=Path)
    p_tf.add_argument("--start", type=float, default=0.0)
    p_tf.add_argument("--end", type=float, default=0.0)
    p_tf.add_argument("--mid", action="store_true", help="use 0.5*(L+R) instead of L only")
    p_tf.set_defaults(func=cmd_tf)

    p_hf = sub.add_parser("hall-fit", help="Fit RBJ and 1st-order shelf curves for Hall fq/fb sweeps in DIR/ref")
    p_hf.add_argument("dir", type=Path)
    p_hf.set_defaults(func=cmd_hall_fit)

    p_fu = sub.add_parser("find-unit", help="List factory presets (not of the survey or holdout manifests) with an enabled unit of a type: PRESET RACK SLOT")
    p_fu.add_argument("unit", help="module type without the instance number, for example FXReverb")
    p_fu.add_argument("--serum-root", type=Path, default=SERUM_ROOT_DEFAULT)
    p_fu.add_argument("--count", type=int, default=1)
    p_fu.set_defaults(func=cmd_find_unit)

    args = parser.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Inspect and create modified .SerumPreset variants for voice-path parity isolation."""

import argparse
import copy
import json
import struct
import subprocess
from pathlib import Path


def decode_cbor(payload: bytes):
    """Decode CBOR bytes into Python objects."""
    offset = 0

    def read(n: int) -> bytes:
        nonlocal offset
        if offset + n > len(payload):
            raise ValueError(f"truncated CBOR at {offset}")
        val = payload[offset:offset + n]
        offset += n
        return val

    def get():
        first = read(1)[0]
        major = first >> 5
        ai = first & 31
        if major == 7:
            if ai in (25, 26, 27):
                fmt = {25: "e", 26: "f", 27: "d"}[ai]
                return struct.unpack(">" + fmt, read(struct.calcsize(fmt)))[0]
            if ai == 20:
                return False
            if ai == 21:
                return True
            if ai in (22, 23):
                return None
            if ai == 24:
                read(1)
                return None
            raise ValueError(f"unsupported simple CBOR ai={ai}")
        n = ai
        if 24 <= ai <= 27:
            n = int.from_bytes(read(1 << (ai - 24)), "big")
        elif ai >= 28:
            raise ValueError(f"unsupported CBOR ai={ai}")
        if major == 0:
            return n
        if major == 1:
            return -1 - n
        if major == 2:
            return read(n)
        if major == 3:
            return read(n).decode("utf-8", errors="replace")
        if major == 4:
            return [get() for _ in range(n)]
        if major == 5:
            return {get(): get() for _ in range(n)}
        if major == 6:
            return ("__cbor_tag__", n, get())
        raise ValueError(f"unsupported CBOR major={major}")

    obj = get()
    if offset != len(payload):
        raise ValueError(f"trailing CBOR bytes: {offset} != {len(payload)}")
    return obj


def _cbor_head(major: int, n: int) -> bytes:
    if n < 24:
        return bytes(((major << 5) | n,))
    if n < 256:
        return bytes(((major << 5) | 24, n))
    if n < 65536:
        return bytes(((major << 5) | 25,)) + struct.pack(">H", n)
    if n < 4294967296:
        return bytes(((major << 5) | 26,)) + struct.pack(">I", n)
    return bytes(((major << 5) | 27,)) + struct.pack(">Q", n)


def encode_cbor(x) -> bytes:
    """Encode Python objects into CBOR bytes."""
    if x is None:
        return b"\xf6"
    if isinstance(x, bool):
        return b"\xf5" if x else b"\xf4"
    if isinstance(x, int):
        return _cbor_head(0, x) if x >= 0 else _cbor_head(1, -1 - x)
    if isinstance(x, float):
        return b"\xfb" + struct.pack(">d", x)
    if isinstance(x, str):
        raw = x.encode("utf-8")
        return _cbor_head(3, len(raw)) + raw
    if isinstance(x, (bytes, bytearray)):
        return _cbor_head(2, len(x)) + bytes(x)
    if isinstance(x, tuple) and len(x) == 3 and x[0] == "__cbor_tag__":
        return _cbor_head(6, x[1]) + encode_cbor(x[2])
    if isinstance(x, list):
        return _cbor_head(4, len(x)) + b"".join(encode_cbor(v) for v in x)
    if isinstance(x, dict):
        return _cbor_head(5, len(x)) + b"".join(encode_cbor(k) + encode_cbor(v) for k, v in x.items())
    raise TypeError(f"cannot CBOR-encode {type(x)}")


def load_preset(path: Path):
    """Load a .SerumPreset and return (raw_header_prefix, format_u32, data_dict)."""
    raw = path.read_bytes()
    if not raw.startswith(b"XferJson\0"):
        raise ValueError(f"{path} is not XferJson")
    hdr_len = int.from_bytes(raw[9:17], "little")
    hdr_end = 17 + hdr_len
    fmt = int.from_bytes(raw[hdr_end + 4:hdr_end + 8], "little")
    if fmt != 2:
        raise ValueError(f"{path} has format={fmt}, expected 2 (zstd+CBOR)")
    payload = subprocess.run(["zstd", "-dc"], input=raw[hdr_end + 8:], check=True, capture_output=True).stdout
    data = decode_cbor(payload)
    return raw[:hdr_end], raw[hdr_end + 4:hdr_end + 8], data


def save_preset(path: Path, prefix: bytes, fmt_bytes: bytes, data: dict):
    """Write a modified .SerumPreset."""
    body = encode_cbor(data)
    packed = subprocess.run(["zstd", "-qc"], input=body, check=True, capture_output=True).stdout
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(prefix + len(body).to_bytes(4, "little") + fmt_bytes + packed)


def ensure_plain(module: dict) -> dict:
    pp = module.get("plainParams")
    if not isinstance(pp, dict):
        pp = {}
        module["plainParams"] = pp
    return pp


def disable_all_fx(data: dict):
    """Disable every FX unit across FXRack0..2 and bypass any ModSlot modulating FX enables."""
    for rack_idx in range(3):
        rack_key = f"FXRack{rack_idx}"
        rack = data.get(rack_key)
        if not isinstance(rack, dict):
            continue
        fx_list = rack.get("FX")
        if not isinstance(fx_list, list):
            continue
        for slot in fx_list:
            if not isinstance(slot, dict):
                continue
            for k, v in slot.items():
                if k.startswith("FX") and isinstance(v, dict):
                    ensure_plain(v)["kParamEnable"] = 0.0
    for k in range(64):
        ms = data.get(f"ModSlot{k}")
        if isinstance(ms, dict) and ms.get("destModuleTypeString", "").startswith("FX"):
            if ms.get("destModuleParamName") in ("kParamEnable", "kParamBypass"):
                ensure_plain(ms)["kParamBypass"] = 1.0


def apply_modifications(data: dict, disable_fx=False, disable_mod=False,
                        disable_filter1=False, disable_filter2=False, only_source=None):
    """Apply requested isolation modifications to decoded preset dict."""
    out = copy.deepcopy(data)
    if disable_fx:
        disable_all_fx(out)
    if disable_mod:
        for k in range(64):
            ms = out.get(f"ModSlot{k}")
            if isinstance(ms, dict):
                src = ms.get("source")
                if isinstance(src, list) and any(x != 0 for x in src):
                    ensure_plain(ms)["kParamBypass"] = 1.0
    if disable_filter1 and isinstance(out.get("VoiceFilter0"), dict):
        ensure_plain(out["VoiceFilter0"])["kParamEnable"] = 0.0
    if disable_filter2 and isinstance(out.get("VoiceFilter1"), dict):
        ensure_plain(out["VoiceFilter1"])["kParamEnable"] = 0.0
    if only_source is not None:
        # Valid only_source: osc0, osc1, osc2, noise (Oscillator3), sub (Oscillator4)
        idx_map = {"osc0": 0, "osc1": 1, "osc2": 2, "noise": 3, "sub": 4}
        keep = idx_map[only_source]
        for i in range(5):
            okey = f"Oscillator{i}"
            if isinstance(out.get(okey), dict):
                ensure_plain(out[okey])["kParamEnable"] = 1.0 if i == keep else 0.0
    return out


def summarize_preset(path: Path) -> dict:
    """Return a concise summary of voice-path & FX modules in a .SerumPreset."""
    _, _, data = load_preset(path)
    summary = {"file": str(path), "oscillators": {}, "filters": {}, "fx_racks": {}, "mod_slots": []}
    for i in range(5):
        okey = f"Oscillator{i}"
        osc = data.get(okey)
        if not isinstance(osc, dict):
            continue
        pp = osc.get("plainParams", {})
        if pp == "default":
            pp = {}
        rs = data.get(f"RoutingSlot{i}", {})
        rsp = rs.get("plainParams", {}) if isinstance(rs, dict) else {}
        if rsp == "default":
            rsp = {}
        entry = {
            "enable": pp.get("kParamEnable", 1.0 if i == 0 else 0.0),
            "type": pp.get("kParamType", "kOsc_WT" if i < 3 else ("Noise" if i == 3 else "Sub")),
            "volume": pp.get("kParamVolume"),
            "unison": pp.get("kParamUnison"),
            "detune": pp.get("kParamDetune"),
            "dest": rsp.get("kParamRoutingDest"),
            "filt_bal": rsp.get("kParamFilterBalance"),
            "via_env1": rsp.get("kParamViaEnv1"),
            "bus1": rsp.get("kParamFXBus1Level"),
            "bus2": rsp.get("kParamFXBus2Level"),
        }
        for subk in ("WTOsc", "SampleOsc", "MultiSampleOsc", "GranularOsc", "SpectralOsc", "NoiseOsc", "SubOsc"):
            blk = osc.get(f"{subk}{i}")
            if isinstance(blk, dict):
                bpp = blk.get("plainParams", {})
                if bpp == "default":
                    bpp = {}
                entry["subblock"] = subk
                entry["sub_plain"] = bpp
                for extra in ("relativePathToWT", "samplePathRelative", "relativePathToNoiseSample",
                              "tableDisplayName", "numFrames", "baseNote", "zones"):
                    if extra in blk:
                        entry[extra] = f"list[{len(blk[extra])}]" if isinstance(blk[extra], list) else blk[extra]
                if "embeddedWTData" in blk:
                    entry["embeddedWTData"] = len(blk["embeddedWTData"]) if isinstance(blk["embeddedWTData"], list) else True
                if "embeddedNoiseData" in blk:
                    entry["embeddedNoiseData"] = len(blk["embeddedNoiseData"]) if isinstance(blk["embeddedNoiseData"], list) else True
        summary["oscillators"][okey] = entry
    for i in range(2):
        fkey = f"VoiceFilter{i}"
        flt = data.get(fkey)
        if isinstance(flt, dict):
            pp = flt.get("plainParams", {})
            if pp == "default":
                pp = {}
            rs = data.get(f"RoutingSlot{5 + i}", {})
            rsp = rs.get("plainParams", {}) if isinstance(rs, dict) else {}
            if rsp == "default":
                rsp = {}
            summary["filters"][fkey] = {"plain": pp, "routing": rsp}
    for r in range(3):
        rack = data.get(f"FXRack{r}")
        if isinstance(rack, dict) and isinstance(rack.get("FX"), list):
            units = []
            for slot in rack["FX"]:
                if isinstance(slot, dict):
                    for k, v in slot.items():
                        if k.startswith("FX") and isinstance(v, dict):
                            pp = v.get("plainParams", {})
                            if pp == "default":
                                pp = {}
                            units.append({"name": k, "enable": pp.get("kParamEnable", 1.0)})
            summary["fx_racks"][f"FXRack{r}"] = units
    for k in range(64):
        ms = data.get(f"ModSlot{k}")
        if isinstance(ms, dict):
            src = ms.get("source")
            if isinstance(src, list) and any(x != 0 for x in src):
                pp = ms.get("plainParams", {})
                if pp == "default":
                    pp = {}
                summary["mod_slots"].append({
                    "slot": k,
                    "source": src,
                    "destType": ms.get("destModuleTypeString"),
                    "destId": ms.get("destModuleID"),
                    "destParam": ms.get("destModuleParamName"),
                    "amount": pp.get("kParamAmount"),
                    "bipolar": pp.get("kParamBipolar"),
                    "bypass": pp.get("kParamBypass"),
                    "aux_out": pp.get("kParamOut"),
                })
    g0 = data.get("Global0", {})
    summary["global"] = g0.get("plainParams", {}) if isinstance(g0, dict) else {}
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_insp = sub.add_parser("inspect", help="Inspect one preset or all cases in a manifest")
    p_insp.add_argument("target", type=Path)
    p_insp.add_argument("--serum-root", type=Path, default=Path("/Library/Audio/Presets/Xfer Records/Serum 2 Presets"))
    p_insp.add_argument("--keys", nargs="*", help="Dump full CBOR for specific top-level keys of a single preset")

    p_fxoff = sub.add_parser("make-fx-off", help="Generate FX-off presets and a parity manifest")
    p_fxoff.add_argument("manifest", type=Path)
    p_fxoff.add_argument("--out-dir", type=Path, required=True)
    p_fxoff.add_argument("--serum-root", type=Path, default=Path("/Library/Audio/Presets/Xfer Records/Serum 2 Presets"))
    p_fxoff.add_argument("--repeats", type=int, default=1, help="1 = single-run manifest (no repeats), >1 = experiment repeats")

    p_var = sub.add_parser("variant", help="Create an isolated variant of one .SerumPreset")
    p_var.add_argument("preset", type=Path)
    p_var.add_argument("--out", type=Path, required=True)
    p_var.add_argument("--disable-fx", action="store_true")
    p_var.add_argument("--disable-mod", action="store_true")
    p_var.add_argument("--disable-filter1", action="store_true")
    p_var.add_argument("--disable-filter2", action="store_true")
    p_var.add_argument("--only-source", choices=("osc0", "osc1", "osc2", "noise", "sub"))

    args = parser.parse_args()
    if args.cmd == "inspect":
        if args.keys:
            _, _, data = load_preset(args.target)
            def scrub(v):
                if isinstance(v, list) and len(v) > 32 and all(isinstance(x, (int, float)) for x in v[:10]):
                    return f"<float_array len={len(v)}>"
                if isinstance(v, bytes):
                    return f"<bytes len={len(v)}>"
                if isinstance(v, dict):
                    return {str(kk): scrub(vv) for kk, vv in v.items()}
                if isinstance(v, list):
                    return [scrub(vv) for vv in v]
                return v
            keys = list(data.keys()) if args.keys == ["TOP"] else args.keys
            if args.keys == ["TOP"]:
                print(json.dumps({str(k): type(data[k]).__name__ for k in keys}, indent=2))
            else:
                print(json.dumps({k: scrub(data.get(k)) for k in keys}, indent=2))
        elif args.target.suffix == ".json":
            m = json.loads(args.target.read_text())
            out = {}
            for c in m["cases"]:
                p = args.serum_root / "Presets/Factory" / c["preset"]
                out[c["id"]] = summarize_preset(p)
            print(json.dumps(out, indent=2))
        else:
            print(json.dumps(summarize_preset(args.target), indent=2))
    elif args.cmd == "make-fx-off":
        m = json.loads(args.manifest.read_text())
        out_dir = args.out_dir.resolve()
        presets_dir = out_dir / "presets"
        presets_dir.mkdir(parents=True, exist_ok=True)
        new_cases = []
        for c in m["cases"]:
            src = args.serum_root / "Presets/Factory" / c["preset"]
            prefix, fmt_bytes, data = load_preset(src)
            mod = apply_modifications(data, disable_fx=True)
            dst = presets_dir / f"{c['id']}-fxoff.SerumPreset"
            save_preset(dst, prefix, fmt_bytes, mod)
            nc = {"id": c["id"], "preset": str(dst.relative_to(out_dir)),
                  "notes": c["notes"], "duration": c["duration"]}
            if args.repeats > 1:
                nc["cohort"] = c["cohort"]
                nc["phase"] = c["phase"]
            new_cases.append(nc)
        out_manifest = {"default_thresholds": m.get("default_thresholds", {}), "cases": new_cases}
        if args.repeats > 1:
            out_manifest["repeats"] = args.repeats
            if "lead_ins" in m:
                out_manifest["lead_ins"] = m["lead_ins"]
            if "fidelity_targets_db" in m:
                out_manifest["fidelity_targets_db"] = m["fidelity_targets_db"]
        mpath = out_dir / "fxoff-manifest.json"
        mpath.write_text(json.dumps(out_manifest, indent=2) + "\n")
        print(f"Wrote {mpath} with {len(new_cases)} FX-off cases")
    elif args.cmd == "variant":
        prefix, fmt_bytes, data = load_preset(args.preset)
        mod = apply_modifications(data, disable_fx=args.disable_fx, disable_mod=args.disable_mod,
                                  disable_filter1=args.disable_filter1, disable_filter2=args.disable_filter2,
                                  only_source=args.only_source)
        save_preset(args.out, prefix, fmt_bytes, mod)
        print(f"Wrote {args.out}")


if __name__ == "__main__":
    main()

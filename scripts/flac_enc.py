#!/usr/bin/env python3
# SynthyBoy - pure Python + numpy lossless FLAC encoder and self-check decoder (RFC 9639).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Deterministic 16-bit mono FLAC encoder (block size 2048, CONSTANT/VERBATIM/FIXED 0..4/LPC,
optimal Rice partitions, exact STREAMINFO MD5, frame CRC-8 and CRC-16) plus a pure-Python
RFC 9639 decoder for bit-exact self-checking."""

import hashlib
import struct
import sys

import numpy as np

DEFAULT_BLOCK_SIZE = 2048
DEFAULT_LPC_ORDERS = (6, 8, 12)

# RFC 9639 Table 16: predefined block sizes (code -> size)
_PREDEFINED_BLOCK_SIZES = {
    192: 1,
    576: 2,
    1152: 3,
    2304: 4,
    4608: 5,
    256: 8,
    512: 9,
    1024: 10,
    2048: 11,
    4096: 12,
    8192: 13,
    16384: 14,
    32768: 15,
}
_CODE_TO_BLOCK_SIZE = {v: k for k, v in _PREDEFINED_BLOCK_SIZES.items()}

# RFC 9639 Table 17: predefined sample rates (Hz -> code)
_PREDEFINED_SAMPLE_RATES = {
    88200: 1,
    176400: 2,
    192000: 3,
    8000: 4,
    16000: 5,
    22050: 6,
    24000: 7,
    32000: 8,
    44100: 9,
    48000: 10,
    96000: 11,
}


def _make_crc8_table():
    t = [0] * 256
    for i in range(256):
        c = i
        for _ in range(8):
            c = ((c << 1) ^ 0x07) & 0xFF if (c & 0x80) else ((c << 1) & 0xFF)
        t[i] = c
    return tuple(t)


def _make_crc16_table():
    t = [0] * 256
    for i in range(256):
        c = i << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x8005) & 0xFFFF if (c & 0x8000) else ((c << 1) & 0xFFFF)
        t[i] = c
    return tuple(t)


_CRC8_TABLE = _make_crc8_table()
_CRC16_TABLE = _make_crc16_table()
_HANN_CACHE = {}


def crc8(data: bytes) -> int:
    c = 0
    tbl = _CRC8_TABLE
    for b in data:
        c = tbl[c ^ b]
    return c


def crc16(data: bytes) -> int:
    c = 0
    tbl = _CRC16_TABLE
    for b in data:
        c = ((c << 8) ^ tbl[((c >> 8) ^ b) & 0xFF]) & 0xFFFF
    return c


def _encode_utf8_number(v: int) -> bytes:
    if v < 0x80:
        return bytes((v,))
    if v < 0x800:
        return bytes((0xC0 | (v >> 6), 0x80 | (v & 0x3F)))
    if v < 0x10000:
        return bytes((0xE0 | (v >> 12), 0x80 | ((v >> 6) & 0x3F), 0x80 | (v & 0x3F)))
    if v < 0x200000:
        return bytes((0xF0 | (v >> 18), 0x80 | ((v >> 12) & 0x3F), 0x80 | ((v >> 6) & 0x3F), 0x80 | (v & 0x3F)))
    if v < 0x4000000:
        return bytes((0xF8 | (v >> 24), 0x80 | ((v >> 18) & 0x3F), 0x80 | ((v >> 12) & 0x3F),
                      0x80 | ((v >> 6) & 0x3F), 0x80 | (v & 0x3F)))
    if v < 0x80000000:
        return bytes((0xFC | (v >> 30), 0x80 | ((v >> 24) & 0x3F), 0x80 | ((v >> 18) & 0x3F),
                      0x80 | ((v >> 12) & 0x3F), 0x80 | ((v >> 6) & 0x3F), 0x80 | (v & 0x3F)))
    return bytes((0xFE, 0x80 | ((v >> 30) & 0x3F), 0x80 | ((v >> 24) & 0x3F),
                  0x80 | ((v >> 18) & 0x3F), 0x80 | ((v >> 12) & 0x3F),
                  0x80 | ((v >> 6) & 0x3F), 0x80 | (v & 0x3F)))


class _BitWriter:
    __slots__ = ("buf", "acc", "nbits")

    def __init__(self):
        self.buf = bytearray()
        self.acc = 0
        self.nbits = 0

    def write_bits(self, val: int, count: int) -> None:
        if count <= 0:
            return
        acc = (self.acc << count) | (val & ((1 << count) - 1))
        nbits = self.nbits + count
        if nbits >= 8:
            buf = self.buf
            while nbits >= 8:
                nbits -= 8
                buf.append((acc >> nbits) & 0xFF)
            acc &= (1 << nbits) - 1
        self.acc = acc
        self.nbits = nbits

    def write_sbits(self, val: int, count: int) -> None:
        if count > 0:
            self.write_bits(val & ((1 << count) - 1), count)

    def write_zeros(self, count: int) -> None:
        if count <= 0:
            return
        if self.nbits > 0:
            rem = 8 - self.nbits
            if count < rem:
                self.acc <<= count
                self.nbits += count
                return
            self.buf.append((self.acc << rem) & 0xFF)
            self.acc = 0
            self.nbits = 0
            count -= rem
        if count >= 8:
            q, count = divmod(count, 8)
            self.buf.extend(b"\x00" * q)
        if count > 0:
            self.acc = 0
            self.nbits = count

    def write_unary(self, q: int) -> None:
        self.write_zeros(q)
        self.write_bits(1, 1)

    def align(self) -> None:
        if self.nbits > 0:
            self.buf.append((self.acc << (8 - self.nbits)) & 0xFF)
            self.acc = 0
            self.nbits = 0


def _raw_widths_per_part(pr_2d: np.ndarray, counts: np.ndarray) -> np.ndarray:
    """Computes minimal signed bit width for each row of pr_2d (row 0 has `order` leading zeros)."""
    rmin = pr_2d.min(axis=1)
    rmax = pr_2d.max(axis=1)
    widths = np.zeros(len(counts), dtype=np.int64)
    for idx in range(len(counts)):
        lo = int(rmin[idx])
        hi = int(rmax[idx])
        if lo == 0 and hi == 0:
            w = 0
        else:
            wp = (hi.bit_length() + 1) if hi > 0 else 1
            wn = ((-lo - 1).bit_length() + 1) if lo < 0 else 1
            w = wp if wp >= wn else wn
        widths[idx] = w
    return widths


def _best_rice_plan(res: np.ndarray, block_size: int, order: int):
    """Vectorized search for the minimum-bit Rice coding plan (bits, method, part_order, specs)."""
    n_res = block_size - order
    if n_res == 0:
        return 10, 0, 0, [(False, 0)]

    u = np.where(res >= 0, res << 1, (-res << 1) - 1)
    max_u = int(u.max()) if u.size > 0 else 0
    max_k = min(30, max_u.bit_length()) if max_u > 0 else 0

    # Pad `order` zeros at front so total length == block_size and all partitions align cleanly
    if order > 0:
        u_pad = np.concatenate((np.zeros(order, dtype=np.int64), u))
        r_pad = np.concatenate((np.zeros(order, dtype=np.int64), res))
    else:
        u_pad = u
        r_pad = res

    ks = np.arange(max_k + 1, dtype=np.int64)
    best_bits = None
    best_plan = None

    # Partition orders 0..8 (for 2048 samples, partitions of size 2048..8; smaller partitions cost more header bits than they can save)
    p = 0
    while (1 << p) <= block_size and p <= 8:
        parts = 1 << p
        if block_size % parts == 0 and (block_size >> p) >= max(order, 1):
            base_part = block_size >> p
            counts = np.full(parts, base_part, dtype=np.int64)
            counts[0] -= order

            pu_2d = u_pad.reshape(parts, base_part)
            pr_2d = r_pad.reshape(parts, base_part)

            # Bit cost for every (partition, k): counts[:, None] * (1 + ks) + sum_over_part(pu >> k)
            # Dummy leading zeros in part 0 contribute 0 to (pu >> k) and are excluded by counts[0].
            q_sums = np.empty((parts, max_k + 1), dtype=np.int64)
            for k in range(max_k + 1):
                q_sums[:, k] = (pu_2d >> k).sum(axis=1)
            k_costs = counts[:, None] * (1 + ks[None, :]) + q_sums
            best_k_idx = np.argmin(k_costs, axis=1)
            best_k_cost = k_costs[np.arange(parts), best_k_idx]

            raw_w = _raw_widths_per_part(pr_2d, counts)
            esc_cost = 5 + counts * raw_w

            use_esc = esc_cost < best_k_cost
            part_costs = np.where(use_esc, esc_cost, best_k_cost)

            need_m1 = bool(np.any((~use_esc) & (best_k_idx >= 15)))
            method = 1 if need_m1 else 0
            p_bits = 5 if method == 1 else 4
            total_bits = 6 + parts * p_bits + int(part_costs.sum())

            if best_bits is None or total_bits < best_bits:
                best_bits = total_bits
                specs = [
                    (True, int(raw_w[i])) if use_esc[i] else (False, int(best_k_idx[i]))
                    for i in range(parts)
                ]
                best_plan = (best_bits, method, p, specs)
        p += 1

    return best_plan


def _write_residual(bw: _BitWriter, res: np.ndarray, block_size: int, order: int, method: int, part_order: int, specs) -> None:
    bw.write_bits(method, 2)
    bw.write_bits(part_order, 4)
    parts = 1 << part_order
    base_part = block_size >> part_order
    c0 = base_part - order
    escape = 15 if method == 0 else 31
    p_bits = 4 if method == 0 else 5

    buf = bw.buf
    acc = bw.acc
    nbits = bw.nbits

    for part_idx in range(parts):
        start = 0 if part_idx == 0 else c0 + (part_idx - 1) * base_part
        end = c0 if part_idx == 0 else start + base_part
        is_esc, param = specs[part_idx]
        if is_esc:
            acc = (acc << p_bits) | escape
            nbits += p_bits
            acc = (acc << 5) | param
            nbits += 5
            while nbits >= 8:
                nbits -= 8
                buf.append((acc >> nbits) & 0xFF)
            acc &= (1 << nbits) - 1
            if param > 0:
                mask = (1 << param) - 1
                for val in res[start:end].tolist():
                    acc = (acc << param) | (val & mask)
                    nbits += param
                    while nbits >= 8:
                        nbits -= 8
                        buf.append((acc >> nbits) & 0xFF)
                    acc &= (1 << nbits) - 1
        else:
            acc = (acc << p_bits) | param
            nbits += p_bits
            while nbits >= 8:
                nbits -= 8
                buf.append((acc >> nbits) & 0xFF)
            acc &= (1 << nbits) - 1
            mask = (1 << param) - 1
            k1 = param + 1
            for val in res[start:end].tolist():
                u = (val << 1) if val >= 0 else ((-val << 1) - 1)
                q = u >> param
                rem = u & mask
                if q <= 24:
                    acc = (acc << (q + k1)) | (1 << param) | rem
                    nbits += q + k1
                    while nbits >= 8:
                        nbits -= 8
                        buf.append((acc >> nbits) & 0xFF)
                    acc &= (1 << nbits) - 1
                else:
                    bw.acc = acc
                    bw.nbits = nbits
                    bw.write_unary(q)
                    bw.write_bits(rem, param)
                    acc = bw.acc
                    nbits = bw.nbits

    bw.acc = acc
    bw.nbits = nbits


def _fixed_residuals(s: np.ndarray, order: int) -> np.ndarray:
    if order == 0:
        return s
    if order == 1:
        return s[1:] - s[:-1]
    if order == 2:
        return s[2:] - 2 * s[1:-1] + s[:-2]
    if order == 3:
        return s[3:] - 3 * s[2:-1] + 3 * s[1:-2] - s[:-3]
    if order == 4:
        return s[4:] - 4 * s[3:-1] + 6 * s[2:-2] - 4 * s[1:-3] + s[:-4]
    raise ValueError(order)


def _lpc_autocorr_coefs(s: np.ndarray, order: int, precision: int = 12):
    """Deterministic Hann-windowed autocorrelation + Levinson-Durbin + quantized LP coefficients."""
    n = len(s)
    if n <= order:
        return None
    w = _HANN_CACHE.get(n)
    if w is None:
        w = 0.5 - 0.5 * np.cos(2.0 * np.pi * np.arange(n, dtype=np.float64) / (n - 1 if n > 1 else 1))
        _HANN_CACHE[n] = w
    xw = s.astype(np.float64) * w
    r = np.array([float(np.dot(xw[:n - k], xw[k:])) for k in range(order + 1)], dtype=np.float64)
    if r[0] <= 0.0:
        return None
    a = np.zeros(order, dtype=np.float64)
    err = r[0]
    for k in range(order):
        acc = r[k + 1]
        for j in range(k):
            acc -= a[j] * r[k - j]
        if err <= 1e-18:
            break
        rc = acc / err
        if abs(rc) >= 0.9999:
            return None
        new_a = a.copy()
        new_a[k] = rc
        for j in range(k):
            new_a[j] = a[j] - rc * a[k - 1 - j]
        a = new_a
        err *= (1.0 - rc * rc)

    max_abs = float(np.max(np.abs(a)))
    if max_abs == 0.0:
        return None
    max_q = (1 << (precision - 1)) - 1
    shift = int(np.floor(np.log2(max_q / max_abs)))
    shift = max(0, min(15, shift))
    q = np.rint(a * (1 << shift)).astype(np.int64)
    q = np.clip(q, -(1 << (precision - 1)), max_q)
    pred = np.zeros(n - order, dtype=np.int64)
    for j in range(order):
        pred += q[j] * s[order - 1 - j:n - 1 - j]
    res = s[order:] - (pred >> shift)
    return precision, shift, q, res


def _encode_frame(frame_idx: int, block: np.ndarray, sample_rate: int, bps: int = 16, lpc_orders=DEFAULT_LPC_ORDERS) -> bytes:
    """Encodes one mono block (1..65536 samples) into a complete FLAC frame with CRC-8 and CRC-16."""
    block_size = len(block)
    s = block.astype(np.int64)

    is_const = bool(np.all(s == s[0]))
    wasted = 0
    if not is_const:
        or_all = int(np.bitwise_or.reduce(np.abs(s)))
        if or_all != 0:
            tz = (or_all & -or_all).bit_length() - 1
            if tz > 0 and tz < bps:
                wasted = tz
                s = s >> wasted
    sb = bps - wasted

    if block_size in _PREDEFINED_BLOCK_SIZES:
        bs_code = _PREDEFINED_BLOCK_SIZES[block_size]
        extra_bs = b""
    elif block_size <= 256:
        bs_code = 6
        extra_bs = bytes((block_size - 1,))
    else:
        bs_code = 7
        extra_bs = struct.pack(">H", block_size - 1)

    if sample_rate in _PREDEFINED_SAMPLE_RATES:
        rate_code = _PREDEFINED_SAMPLE_RATES[sample_rate]
        extra_rate = b""
    elif sample_rate % 10 == 0 and 1 <= sample_rate // 10 <= 65535:
        rate_code = 14
        extra_rate = struct.pack(">H", sample_rate // 10)
    elif sample_rate <= 65535:
        rate_code = 13
        extra_rate = struct.pack(">H", sample_rate)
    else:
        raise ValueError(f"Unsupported sample rate for FLAC: {sample_rate}")

    size_code = {8: 1, 12: 2, 16: 4, 20: 5, 24: 6, 32: 7}.get(bps, 0)
    hdr = bytearray()
    hdr.append(0xFF)
    hdr.append(0xF8)
    hdr.append((bs_code << 4) | rate_code)
    hdr.append((0 << 4) | (size_code << 1) | 0)
    hdr.extend(_encode_utf8_number(frame_idx))
    hdr.extend(extra_bs)
    hdr.extend(extra_rate)
    hdr.append(crc8(hdr))

    wasted_bits_hdr = (1 + wasted) if wasted > 0 else 1

    candidates = []
    if is_const:
        candidates.append((8 + sb, "const", int(s[0]), None))
    else:
        candidates.append((7 + wasted_bits_hdr + block_size * sb, "verbatim", None, None))
        for order in range(5):
            if order > block_size:
                break
            res = _fixed_residuals(s, order)
            res_bits, method, part_order, specs = _best_rice_plan(res, block_size, order)
            total = 7 + wasted_bits_hdr + order * sb + res_bits
            candidates.append((total, "fixed", order, (res, method, part_order, specs)))
        for order in lpc_orders:
            if order >= block_size:
                continue
            lpc = _lpc_autocorr_coefs(s, order)
            if lpc is None:
                continue
            precision, shift, coefs, res = lpc
            res_bits, method, part_order, specs = _best_rice_plan(res, block_size, order)
            total = 7 + wasted_bits_hdr + order * sb + 4 + 5 + order * precision + res_bits
            candidates.append((total, "lpc", (order, precision, shift, coefs), (res, method, part_order, specs)))

    best = min(candidates, key=lambda c: c[0])
    _, kind, arg, rplan = best

    bw = _BitWriter()
    bw.buf.extend(hdr)

    bw.write_bits(0, 1)
    if kind == "const":
        bw.write_bits(0, 6)
        bw.write_bits(0, 1)
        bw.write_sbits(arg, sb)
    elif kind == "verbatim":
        bw.write_bits(1, 6)
        if wasted == 0:
            bw.write_bits(0, 1)
        else:
            bw.write_bits(1, 1)
            bw.write_unary(wasted - 1)
        for val in s.tolist():
            bw.write_sbits(val, sb)
    elif kind == "fixed":
        order = arg
        bw.write_bits(8 + order, 6)
        if wasted == 0:
            bw.write_bits(0, 1)
        else:
            bw.write_bits(1, 1)
            bw.write_unary(wasted - 1)
        for val in s[:order].tolist():
            bw.write_sbits(val, sb)
        res, method, part_order, specs = rplan
        _write_residual(bw, res, block_size, order, method, part_order, specs)
    elif kind == "lpc":
        order, precision, shift, coefs = arg
        bw.write_bits(31 + order, 6)
        if wasted == 0:
            bw.write_bits(0, 1)
        else:
            bw.write_bits(1, 1)
            bw.write_unary(wasted - 1)
        for val in s[:order].tolist():
            bw.write_sbits(val, sb)
        bw.write_bits(precision - 1, 4)
        bw.write_sbits(shift, 5)
        for c in coefs.tolist():
            bw.write_sbits(c, precision)
        res, method, part_order, specs = rplan
        _write_residual(bw, res, block_size, order, method, part_order, specs)

    bw.align()
    frame_crc = crc16(bw.buf)
    bw.buf.extend(struct.pack(">H", frame_crc))
    return bytes(bw.buf)


def encode_flac(samples, sample_rate: int = 44100, block_size: int = DEFAULT_BLOCK_SIZE, lpc_orders=DEFAULT_LPC_ORDERS) -> bytes:
    """Encodes 1D int16 mono PCM samples into deterministic RFC 9639 FLAC bytes."""
    pcm = np.asarray(samples, dtype=np.int16).reshape(-1)
    if pcm.size == 0:
        raise ValueError("Cannot encode empty audio to FLAC")
    if block_size < 1 or block_size > 65535:
        raise ValueError(f"Invalid block_size: {block_size}")

    frames = []
    block_sizes = []
    for idx, off in enumerate(range(0, pcm.size, block_size)):
        blk = pcm[off:off + block_size]
        block_sizes.append(len(blk))
        frames.append(_encode_frame(idx, blk, sample_rate, bps=16, lpc_orders=lpc_orders))

    min_bs = min(block_sizes)
    max_bs = max(block_sizes)
    frame_lens = [len(f) for f in frames]
    min_fs = min(frame_lens)
    max_fs = max(frame_lens)

    md5 = hashlib.md5(pcm.astype("<i2").tobytes()).digest()
    packed_rates = (
        ((sample_rate & 0xFFFFF) << 44)
        | (0 << 41)
        | (15 << 36)
        | (int(pcm.size) & 0xFFFFFFFFF)
    )
    streaminfo = (
        struct.pack(">HH", min_bs, max_bs)
        + min_fs.to_bytes(3, "big")
        + max_fs.to_bytes(3, "big")
        + packed_rates.to_bytes(8, "big")
        + md5
    )

    out = bytearray(b"fLaC")
    out.append(0x80)
    out.extend(len(streaminfo).to_bytes(3, "big"))
    out.extend(streaminfo)
    for f in frames:
        out.extend(f)
    return bytes(out)


# --------------------------------------------------------------------------------------------------------- Self-check pure-Python decoder
class _BitReader:
    __slots__ = ("data", "bpos", "acc", "nbits", "n")

    def __init__(self, data: bytes, offset: int = 0):
        self.data = data
        self.bpos = offset
        self.acc = 0
        self.nbits = 0
        self.n = len(data)

    def _fill(self, need: int) -> None:
        data = self.data
        bpos = self.bpos
        acc = self.acc
        nbits = self.nbits
        n = self.n
        while nbits < need:
            if bpos >= n:
                raise ValueError("Truncated FLAC bitstream")
            acc = (acc << 8) | data[bpos]
            bpos += 1
            nbits += 8
        self.bpos = bpos
        self.acc = acc
        self.nbits = nbits

    def read_bits(self, count: int) -> int:
        if count == 0:
            return 0
        if self.nbits < count:
            self._fill(count)
        self.nbits -= count
        v = (self.acc >> self.nbits) & ((1 << count) - 1)
        self.acc &= (1 << self.nbits) - 1
        return v

    def read_sbits(self, count: int) -> int:
        if count == 0:
            return 0
        v = self.read_bits(count)
        sign = 1 << (count - 1)
        return (v ^ sign) - sign

    def read_unary(self) -> int:
        q = 0
        while True:
            if self.nbits == 0:
                self._fill(8)
            if self.acc == 0:
                q += self.nbits
                self.nbits = 0
                continue
            bl = self.acc.bit_length()
            zeros = self.nbits - bl
            q += zeros
            self.nbits = bl - 1
            self.acc &= (1 << self.nbits) - 1
            return q

    def align(self) -> None:
        if self.nbits > 0:
            if self.acc != 0:
                raise ValueError("Non-zero padding before CRC-16")
            self.nbits = 0

    def byte_pos(self) -> int:
        assert self.nbits == 0
        return self.bpos


def _read_residual(br: _BitReader, block_size: int, order: int):
    method = br.read_bits(2)
    if method > 1:
        raise ValueError(f"Unsupported residual method {method}")
    part_order = br.read_bits(4)
    parts = 1 << part_order
    if block_size % parts != 0 or (block_size >> part_order) < order:
        raise ValueError("Invalid Rice partition order")
    escape = 15 if method == 0 else 31
    p_bits = 4 if method == 0 else 5
    res = []
    read_bits = br.read_bits
    read_sbits = br.read_sbits
    read_unary = br.read_unary
    for part in range(parts):
        param = read_bits(p_bits)
        cnt = (block_size >> part_order) - (order if part == 0 else 0)
        if param == escape:
            raw = read_bits(5)
            for _ in range(cnt):
                res.append(read_sbits(raw))
        else:
            for _ in range(cnt):
                q = read_unary()
                v = (q << param) | read_bits(param)
                res.append((v >> 1) ^ -(v & 1))
    return res


def _read_subframe(br: _BitReader, block_size: int, bps: int):
    if br.read_bits(1) != 0:
        raise ValueError("Invalid subframe pad bit")
    stype = br.read_bits(6)
    wasted = 0
    if br.read_bits(1):
        wasted = 1 + br.read_unary()
    sb = bps - wasted
    if sb <= 0:
        raise ValueError("Invalid effective subframe bit depth")

    if stype == 0:
        v = br.read_sbits(sb)
        out = [v] * block_size
    elif stype == 1:
        out = [br.read_sbits(sb) for _ in range(block_size)]
    elif 8 <= stype <= 12:
        order = stype - 8
        out = [br.read_sbits(sb) for _ in range(order)]
        res = _read_residual(br, block_size, order)
        for i in range(order, block_size):
            if order == 0:
                pred = 0
            elif order == 1:
                pred = out[i - 1]
            elif order == 2:
                pred = 2 * out[i - 1] - out[i - 2]
            elif order == 3:
                pred = 3 * out[i - 1] - 3 * out[i - 2] + out[i - 3]
            else:
                pred = 4 * out[i - 1] - 6 * out[i - 2] + 4 * out[i - 3] - out[i - 4]
            out.append(pred + res[i - order])
    elif 32 <= stype <= 63:
        order = stype - 31
        out = [br.read_sbits(sb) for _ in range(order)]
        prec = br.read_bits(4) + 1
        if prec == 16:
            raise ValueError("Invalid LPC precision")
        shift = br.read_sbits(5)
        if shift < 0:
            raise ValueError("Negative LPC shift")
        coefs = [br.read_sbits(prec) for _ in range(order)]
        res = _read_residual(br, block_size, order)
        for i in range(order, block_size):
            s = sum(coefs[j] * out[i - 1 - j] for j in range(order))
            out.append((s >> shift) + res[i - order])
    else:
        raise ValueError(f"Unsupported subframe type {stype}")

    if wasted:
        out = [x << wasted for x in out]
    return out


def decode_flac(data: bytes, verify_crc: bool = True, verify_md5: bool = True):
    """Decodes FLAC bytes into (int16 numpy array, sample_rate, channels). Checks CRCs and MD5."""
    if len(data) < 42 or data[:4] != b"fLaC":
        raise ValueError("Not a FLAC stream")
    pos = 4
    last = False
    info = None
    while not last:
        if len(data) - pos < 4:
            raise ValueError("Truncated metadata block header")
        hdr = data[pos]
        last = (hdr & 0x80) != 0
        mtype = hdr & 0x7F
        mlen = int.from_bytes(data[pos + 1:pos + 4], "big")
        pos += 4
        if len(data) - pos < mlen:
            raise ValueError("Truncated metadata block")
        if mtype == 0:
            if mlen != 34:
                raise ValueError("Invalid STREAMINFO length")
            s = data[pos:pos + 34]
            packed = int.from_bytes(s[10:18], "big")
            sr = (packed >> 44) & 0xFFFFF
            ch = ((packed >> 41) & 0x7) + 1
            bps = ((packed >> 36) & 0x1F) + 1
            total_samples = packed & 0xFFFFFFFFF
            md5 = s[18:34]
            info = (sr, ch, bps, total_samples, md5)
        pos += mlen

    if info is None:
        raise ValueError("Missing STREAMINFO")
    sr, ch, bps, total_samples, md5_expected = info
    if bps != 16:
        raise ValueError(f"Unsupported bps in self-check decoder: {bps}")

    channels_out = [[] for _ in range(ch)]
    while pos < len(data):
        frame_start = pos
        br = _BitReader(data, pos)
        if br.read_bits(14) != 0x3FFE:
            raise ValueError("Bad frame sync")
        if br.read_bits(1) != 0:
            raise ValueError("Bad frame reserved bit")
        _blocking = br.read_bits(1)
        bs_code = br.read_bits(4)
        rate_code = br.read_bits(4)
        ch_code = br.read_bits(4)
        size_code = br.read_bits(3)
        if br.read_bits(1) != 0:
            raise ValueError("Bad frame header reserved bit")

        first = br.read_bits(8)
        if first < 0x80:
            extra = 0
        elif first < 0xC0:
            raise ValueError("Invalid UTF-8 frame number")
        elif first < 0xE0:
            extra = 1
        elif first < 0xF0:
            extra = 2
        elif first < 0xF8:
            extra = 3
        elif first < 0xFC:
            extra = 4
        elif first < 0xFE:
            extra = 5
        else:
            extra = 6
        for _ in range(extra):
            br.read_bits(8)

        if bs_code in _CODE_TO_BLOCK_SIZE:
            block_size = _CODE_TO_BLOCK_SIZE[bs_code]
        elif bs_code == 6:
            block_size = br.read_bits(8) + 1
        elif bs_code == 7:
            block_size = br.read_bits(16) + 1
        else:
            raise ValueError("Reserved blocksize code")

        if rate_code == 12:
            br.read_bits(8)
        elif rate_code in (13, 14):
            br.read_bits(16)
        elif rate_code == 15:
            raise ValueError("Forbidden sample rate code 15")

        hdr_end = br.byte_pos()
        got_crc8 = br.read_bits(8)
        if verify_crc and got_crc8 != crc8(data[frame_start:hdr_end]):
            raise ValueError("Frame CRC-8 mismatch")

        frame_bps = {0: bps, 1: 8, 2: 12, 4: 16, 5: 20, 6: 24, 7: 32}.get(size_code, 0)
        if frame_bps == 0:
            raise ValueError("Reserved sample size code")
        nch = ch_code + 1 if ch_code < 8 else 2
        if ch_code > 10 or nch != ch:
            raise ValueError("Channel count mismatch")

        sub = []
        for c in range(nch):
            sb = frame_bps + (1 if (ch_code == 8 and c == 1) or (ch_code == 9 and c == 0) or (ch_code == 10 and c == 1) else 0)
            sub.append(_read_subframe(br, block_size, sb))

        if ch_code == 8:
            sub[1] = [sub[0][i] - sub[1][i] for i in range(block_size)]
        elif ch_code == 9:
            sub[0] = [sub[0][i] + sub[1][i] for i in range(block_size)]
        elif ch_code == 10:
            for i in range(block_size):
                mid = (sub[0][i] << 1) | (sub[1][i] & 1)
                side = sub[1][i]
                sub[0][i] = (mid + side) >> 1
                sub[1][i] = (mid - side) >> 1

        br.align()
        crc16_at = br.byte_pos()
        got_crc16 = br.read_bits(16)
        if verify_crc and got_crc16 != crc16(data[frame_start:crc16_at]):
            raise ValueError("Frame CRC-16 mismatch")

        for c in range(nch):
            channels_out[c].extend(sub[c])
        pos = br.byte_pos()

    if ch == 1:
        arr = np.array(channels_out[0], dtype=np.int16)
        raw_bytes = arr.astype("<i2").tobytes()
    else:
        arr = np.column_stack([np.array(c, dtype=np.int16) for c in channels_out])
        raw_bytes = arr.astype("<i2").tobytes()

    if total_samples and len(channels_out[0]) != total_samples:
        raise ValueError(f"Sample count mismatch: STREAMINFO {total_samples}, decoded {len(channels_out[0])}")
    if verify_md5 and md5_expected != b"\x00" * 16:
        if hashlib.md5(raw_bytes).digest() != md5_expected:
            raise ValueError("STREAMINFO MD5 mismatch")
    return arr, sr, ch


def flac_to_canonical_wav(flac_bytes: bytes) -> bytes:
    """Decodes FLAC bytes and rebuilds the canonical 44-byte RIFF/WAVE 16-bit mono PCM bytes."""
    pcm, sr, ch = decode_flac(flac_bytes)
    if ch != 1:
        raise ValueError(f"Expected mono FLAC, got {ch} channels")
    payload = pcm.astype("<i2").tobytes()
    fmt = struct.pack("<HHIIHH", 1, 1, sr, sr * 2, 2, 16)
    chunks = b"fmt " + struct.pack("<I", 16) + fmt + b"data" + struct.pack("<I", len(payload)) + payload
    return b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks


def _self_test() -> int:
    rng = np.random.default_rng(42)
    cases = [
        ("zeros_1frame", np.zeros(2048, dtype=np.int16)),
        ("const_nonzero", np.full(2048, -12345, dtype=np.int16)),
        ("even_bits", (rng.integers(-1000, 1000, size=2048, dtype=np.int16) * 4).astype(np.int16)),
        ("sine_4frames", np.rint(28000.0 * np.sin(2.0 * np.pi * 7.0 * np.arange(4 * 2048) / 2048.0)).astype(np.int16)),
        ("ramp_odd_len", np.arange(-1000, 1050, dtype=np.int16)),
        ("noise_fullscale", rng.integers(-32768, 32768, size=4096, dtype=np.int16)),
        ("mixed_blocks", np.concatenate([
            np.zeros(2048, dtype=np.int16),
            np.rint(30000.0 * np.sin(np.linspace(0, 20 * np.pi, 2048, endpoint=False))).astype(np.int16),
            rng.integers(-32768, 32768, size=2048, dtype=np.int16),
        ])),
    ]
    for name, pcm in cases:
        enc1 = encode_flac(pcm)
        enc2 = encode_flac(pcm)
        if enc1 != enc2:
            print(f"FAIL {name}: non-deterministic", file=sys.stderr)
            return 1
        dec, sr, ch = decode_flac(enc1)
        if sr != 44100 or ch != 1 or not np.array_equal(dec, pcm):
            print(f"FAIL {name}: roundtrip mismatch", file=sys.stderr)
            return 1
    print(f"flac_enc self-test OK ({len(cases)} cases)")
    return 0


if __name__ == "__main__":
    sys.exit(_self_test())

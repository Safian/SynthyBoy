# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

"""Synthesis sources for the factory WAV samples, SFZ instruments and impulses."""

import hashlib

import numpy as np

from content_audio import SR, formant_gain, smooth_step, vowel_formants, vowel_mix, wav_bytes

ROOT_NOTE = 60  # middle C, the default root for samples tuned to it
PEAK = 0.891                   # -1 dBFS: the headroom of the samples


def rng_for(name):
    return np.random.default_rng(int.from_bytes(hashlib.sha256(name.encode()).digest()[:8], "little"))


def normalise(x, peak=PEAK):
    m = np.max(np.abs(x))
    return x * (peak / m) if m > 0 else x


def seconds(t):
    return np.arange(int(round(t * SR))) / SR


def tune_hz(note):
    return 440.0 * 2.0 ** ((note - 69) / 12.0)


def fft_filter(x, gain_fn):
    """Zero phase filter of a real signal by its spectrum: gain_fn(frequencies in Hz) -> gain."""
    n = len(x)
    spec = np.fft.rfft(x)
    f = np.fft.rfftfreq(n, 1.0 / SR)
    return np.fft.irfft(spec * gain_fn(f), n)


def bandpass_gain(lo, hi, slope=2.0):
    def g(f):
        f = np.maximum(f, 1.0)
        return 1.0 / (1.0 + (lo / f) ** (2 * slope)) / (1.0 + (f / hi) ** (2 * slope))
    return g


def lowpass_gain(fc, slope=2.0):
    return lambda f: 1.0 / (1.0 + (np.maximum(f, 0) / fc) ** (2 * slope))


def highpass_gain(fc, slope=2.0):
    return lambda f: 1.0 / (1.0 + (fc / np.maximum(f, 1.0)) ** (2 * slope))


def noise(rng, n):
    return rng.standard_normal(n)


# --------------------------------------------------------------------------------------------------------------------------------------- samples
def partials_signal(t, freqs, amps, taus, phases=None):
    """Sum of exponentially decaying sines: amplitude amps[i] * exp(-t / taus[i])."""
    y = np.zeros(len(t))
    for i, (f, a, tau) in enumerate(zip(freqs, amps, taus)):
        if f >= SR / 2 * 0.95:
            continue
        ph = 0.0 if phases is None else phases[i]
        y += a * np.exp(-t / tau) * np.sin(2 * np.pi * f * t + ph)
    return y


def make_pluck(name, note, length=2.5, bright=1.0, seed=None):
    f0 = tune_hz(note)
    t = seconds(length)
    rng = rng_for(seed or name)
    ks = np.arange(1, 60)
    pos = 0.17
    freqs = ks * f0 * np.sqrt(1 + 6e-5 * ks ** 2)
    amps = (1.0 / ks) * np.abs(np.sin(np.pi * ks * pos)) * np.exp(-(ks / (28.0 * bright)) ** 2)
    taus = (1.3 * (f0 / 130.0) ** -0.35) / (1.0 + 0.12 * (ks - 1) ** 1.25)
    y = partials_signal(t, freqs, amps, taus, rng.uniform(0, 2 * np.pi, len(ks)) * 0.15)
    pick = fft_filter(noise(rng, len(t)), bandpass_gain(1500, 6000)) * np.exp(-t / 0.006)
    y = y / np.max(np.abs(y)) + 0.12 * bright * pick / max(np.max(np.abs(pick)), 1e-9)
    y *= np.minimum(1.0, t / 0.0008)
    fade = np.minimum(1.0, (t[-1] - t) / 0.08)
    return normalise(y * fade)


def make_mallet(name, note, length=1.8, hard=1.0, seed=None):
    f0 = tune_hz(note)
    t = seconds(length)
    rng = rng_for(seed or name)
    ratios = [1.0, 3.99, 10.1, 17.9]
    amps = [1.0, 0.45 * hard, 0.22 * hard ** 1.5, 0.08 * hard ** 2]
    taus = [1.1 * (110.0 / f0) ** 0.3, 0.28, 0.09, 0.04]
    y = partials_signal(t, [f0 * r for r in ratios], amps, taus, [0, 0.5, 1.0, 0.2])
    knock = fft_filter(noise(rng, len(t)), bandpass_gain(300, 2500 + 2000 * hard)) * np.exp(-t / 0.012)
    y = y / np.max(np.abs(y)) + 0.16 * hard * knock / max(np.max(np.abs(knock)), 1e-9)
    y *= np.minimum(1.0, t / 0.0006)
    return normalise(y * np.minimum(1.0, (t[-1] - t) / 0.06))


def make_glass(name, note, length=3.0, seed=None):
    f0 = tune_hz(note)
    t = seconds(length)
    rng = rng_for(seed or name)
    ratios = [1.0, 2.32, 4.25, 6.63, 9.38, 12.6]
    amps = [1.0, 0.5, 0.33, 0.2, 0.12, 0.07]
    taus = [2.4, 1.3, 0.8, 0.5, 0.33, 0.2]
    y = partials_signal(t, [f0 * r for r in ratios], amps, taus, [0, 1.1, 2.0, 0.4, 1.7, 0.9])
    y += 0.55 * np.exp(-t / 2.1) * np.sin(2 * np.pi * (f0 + 0.45) * t + 0.6)          # the beating twin of the first partial
    y += 0.30 * np.exp(-t / 1.1) * np.sin(2 * np.pi * (f0 * 2.32 - 0.7) * t + 0.3)
    ping = fft_filter(noise(rng, len(t)), highpass_gain(4500)) * np.exp(-t / 0.004)
    y = y / np.max(np.abs(y)) + 0.09 * ping / max(np.max(np.abs(ping)), 1e-9)
    y *= np.minimum(1.0, t / 0.0005)
    return normalise(y * np.minimum(1.0, (t[-1] - t) / 0.1))


def make_breath():
    t = seconds(1.2)
    rng = rng_for("breath_noise_burst")
    n = noise(rng, len(t))
    out = np.zeros(len(t))
    # three overlapping bands: the air (4 kHz), the tube (1.4 kHz) and the hollow (500 Hz), the air moves up while the burst dies
    for lo, hi, a in ((2500, 6500, 0.5), (900, 2200, 1.0), (300, 800, 0.7)):
        out += a * fft_filter(n, bandpass_gain(lo, hi, 1.5))
    env = (1 - np.exp(-t / 0.045)) * np.exp(-t / 0.42)
    return normalise(out * env * np.minimum(1.0, (t[-1] - t) / 0.1))


LOOP_SECONDS = 2.0             # the sustained samples loop over exactly this length: every partial frequency is a multiple of 1 / 2 s, so the loop closes without a crossfade
LOOP_F0 = 261.5                # = 523 * 0.5 Hz, 0.83 cent under MIDI 60 (261.626 Hz)


def make_bowed():
    attack, rel = 0.45, 0.7
    L = LOOP_SECONDS
    t = seconds(attack + L + rel)
    n0 = int(round(attack * SR))
    nl = int(round(L * SR))
    ks = np.arange(1, 40)
    rng = rng_for("bowed_tone")
    vib = 5.0
    vdepth = 0.0035
    ph = 2 * np.pi * LOOP_F0 * t + vdepth * LOOP_F0 / vib * np.sin(2 * np.pi * vib * t)   # the phase of the fundamental: periodic in L (vib * L = 10 cycles, LOOP_F0 * L integer)
    y = np.zeros(len(t))
    bright = 0.35 + 0.65 * smooth_step(t / attack)
    for k in ks:
        a = 1.0 / k ** 1.05 * (1 + 0.25 * np.sin(k * 1.3))
        y += a * np.sin(k * ph + 0.2 * k * k) * np.where(k <= 4, 1.0, bright ** (k / 6.0))
    nz = fft_filter(noise(rng, nl), bandpass_gain(2500, 9000))   # circular: the tile closes
    nz = nz / np.max(np.abs(nz))
    tile = np.tile(nz, 3)[:len(t)]
    env = smooth_step(t / attack)
    end = n0 + nl
    env = np.where(np.arange(len(t)) >= end, np.exp(-(np.arange(len(t)) - end) / (0.22 * SR)), env)
    y = y / np.max(np.abs(y)) + 0.05 * tile
    return normalise(y * env), (ROOT_NOTE, n0, end - 1)


def make_vowel_pad():
    """Three voices a few cents apart, all with the vowel A -> O drifting (the loop closes: only the first 0.5 s sweep from A to O, the sustain holds the O/A mixture still)."""
    attack, rel = 0.9, 1.2
    L = LOOP_SECONDS
    t = seconds(attack + L + rel)
    n0 = int(round(attack * SR))
    nl = int(round(L * SR))
    end = n0 + nl
    rng = rng_for("vowel_pad")
    y = np.zeros(len(t))
    ks = np.arange(1, 70)
    bright = smooth_step(t / attack)
    mix_a = np.exp(-0.5 * ((ks[:, None] * LOOP_F0 - 800) / 250.0) ** 2)
    for v, (f0, vphase) in enumerate(((LOOP_F0, 0.0), (LOOP_F0 - 1.0, 1.7), (LOOP_F0 + 1.0, 3.1))):
        vib = 5.0
        ph = 2 * np.pi * f0 * t + 0.004 * f0 / vib * np.sin(2 * np.pi * vib * t + vphase)
        for ki, k in enumerate(ks):
            fk = k * f0
            if fk > 9000:
                break
            amp = float(formant_gain(np.array([fk]), vowel_formants("a" if v != 1 else "o"))[0]) / k ** 0.9
            y += amp * np.sin(k * ph + vphase * k) * (bright ** (1 + k / 12.0))
    breath = fft_filter(noise(rng, nl), bandpass_gain(800, 5000))
    breath = np.tile(breath / np.max(np.abs(breath)), 3)[:len(t)]
    y = y / np.max(np.abs(y)) + 0.05 * breath * bright
    env = smooth_step(t / attack)
    idx = np.arange(len(t))
    env = np.where(idx >= end, np.exp(-(idx - end) / (0.35 * SR)), env)
    return normalise(y * env), (ROOT_NOTE, n0, end - 1)


def make_vinyl():
    n = int(round(4.0 * SR))
    rng = rng_for("vinyl_noise_bed")
    out = np.zeros((n, 2))
    for ch in range(2):
        hiss = fft_filter(noise(rng, n), highpass_gain(2200, 1.5))
        hiss = hiss / np.std(hiss) * 0.05
        rumble = fft_filter(noise(rng, n), lowpass_gain(55, 2))
        rumble = rumble / np.std(rumble) * 0.08
        hum = 0.012 * np.sin(2 * np.pi * 50.0 * np.arange(n) / SR + ch)       # 50 Hz: 200 whole cycles in 4 s, the loop closes
        crackle = np.zeros(n)
        for _ in range(60):   # about 15 a second
            pos = int(rng.integers(0, n))
            amp = float(rng.exponential(0.25)) * (1 if rng.random() < 0.5 else -1)
            length = int(rng.integers(30, 140))
            tail = np.exp(-np.arange(length) / (length * 0.25)) * np.cos(np.arange(length) * rng.uniform(0.2, 1.2))
            idx = (pos + np.arange(length)) % n
            crackle[idx] += amp * tail
        for _ in range(5):    # pops
            pos = int(rng.integers(0, n))
            length = 900
            tail = np.exp(-np.arange(length) / 140.0) * np.sin(2 * np.pi * rng.uniform(80, 240) * np.arange(length) / SR)
            crackle[(pos + np.arange(length)) % n] += 0.55 * tail * (1 if rng.random() < 0.5 else -1)
        out[:, ch] = hiss + rumble + hum + crackle
    return normalise(out), (ROOT_NOTE, 0, n - 1)


def make_drums():
    """Two bars of 4/4 at 120 BPM (4.000 s exactly): kick, snare, closed and open hats, 16 steps a bar."""
    n = int(round(4.0 * SR))
    step = int(round(0.125 * SR))
    out = np.zeros(n)
    rng = rng_for("drum_loop_120")
    hat_noise = fft_filter(noise(rng, n), highpass_gain(7000, 2))
    snare_noise = fft_filter(noise(rng, n), bandpass_gain(1200, 7000, 1.5))

    def add(sig, pos, gain=1.0):
        idx = (pos + np.arange(len(sig))) % n         # tails wrap round: the loop closes
        out[idx] += gain * sig

    tk = np.arange(int(0.45 * SR)) / SR
    kick = np.sin(2 * np.pi * np.cumsum(46.0 + 120.0 * np.exp(-tk / 0.035)) / SR) * np.exp(-tk / 0.16) * np.minimum(1.0, tk / 0.0006)
    kick += 0.35 * fft_filter(noise(rng, len(tk)), lowpass_gain(3000)) * np.exp(-tk / 0.004)
    ts = np.arange(int(0.35 * SR)) / SR
    snare = 0.55 * np.sin(2 * np.pi * np.cumsum(180.0 + 70.0 * np.exp(-ts / 0.02)) / SR) * np.exp(-ts / 0.07)
    snare += 0.9 * snare_noise[:len(ts)] / np.std(snare_noise) * 0.35 * np.exp(-ts / 0.09)
    th = np.arange(int(0.05 * SR)) / SR
    hat = hat_noise[:len(th)] / np.std(hat_noise) * 0.25 * np.exp(-th / 0.012)
    to = np.arange(int(0.35 * SR)) / SR
    ohat = hat_noise[1000:1000 + len(to)] / np.std(hat_noise) * 0.22 * np.exp(-to / 0.1)
    kicks = [0, 6, 10, 16, 20, 24, 26, 30]
    snares = [4, 12, 20, 28]
    ghost = [15, 31]
    for s in kicks:
        add(kick, s * step, 1.0)
    for s in snares:
        add(snare, s * step, 1.0)
    for s in ghost:
        add(snare, s * step, 0.28)
    for s in range(0, 32, 2):
        add(hat, s * step, 1.0 if s % 4 == 0 else 0.6)
    for s in (14, 30):
        add(ohat, s * step, 1.0)
    return normalise(out), (ROOT_NOTE, 0, n - 1)


def make_rising_texture():
    t = seconds(6.0)
    n = len(t)
    rng = rng_for("rising_texture")
    u = t / t[-1]
    # a band of noise whose centre climbs from 250 Hz to 7 kHz (done in 24 overlapping slices of the spectrum, each moving through its own gain curve), a harmonic stack that rises two octaves
    spec = np.fft.rfft(noise(rng, n))
    f = np.fft.rfftfreq(n, 1.0 / SR)
    out = np.zeros(n)
    slices = 24
    edges = 250.0 * (7000.0 / 250.0) ** (np.arange(slices + 2) / (slices + 1))
    for i in range(slices):
        band = np.fft.irfft(spec * bandpass_gain(edges[i], edges[i + 2], 2)(f), n)
        centre = (i + 0.5) / slices
        out += band * np.exp(-0.5 * ((u - centre) / 0.12) ** 2)
    out = out / np.std(out) * 0.5
    glide = 65.4 * 2 ** (2.0 * u)                      # C2 -> C4 (a glide of the fundamental)
    ph = 2 * np.pi * np.cumsum(glide) / SR
    tone = np.zeros(n)
    for k in range(1, 13):
        tone += np.sin(k * ph) / k ** 0.8 * smooth_step(u * 3 - 0.15 * k)
    tone = tone / np.max(np.abs(tone)) * 0.35
    air = fft_filter(noise(rng, n), highpass_gain(6000)) * u ** 3
    air = air / np.std(air) * 0.25
    y = (out + tone + air) * (smooth_step(u * 5) * (1 - smooth_step((u - 0.94) / 0.06)))
    return normalise(y)


def make_chord_pad():
    """Four chords of two seconds each (Cmaj7, Am7, Fmaj7, G6) crossfaded over half a second: scanning through the file is a chord progression."""
    t = seconds(8.0)
    n = len(t)
    chords = [(48, 52, 55, 59, 64), (45, 52, 55, 60, 64), (41, 48, 52, 57, 64), (43, 50, 55, 59, 64)]
    rng = rng_for("chord_pad")
    out = np.zeros(n)
    for ci, notes in enumerate(chords):
        centre = (ci + 0.5) * 2.0
        env = smooth_step((t - (centre - 1.25)) / 0.5) * (1 - smooth_step((t - (centre + 0.75)) / 0.5))
        sig = np.zeros(n)
        for ni, note in enumerate(notes):
            for det in (-0.07, 0.0, 0.07):
                f0 = tune_hz(note + det)
                ph0 = rng.uniform(0, 2 * np.pi)
                trem = 1 + 0.08 * np.sin(2 * np.pi * (0.3 + 0.07 * ni) * t + ph0)
                for k in range(1, 12):
                    sig += trem * np.sin(2 * np.pi * k * f0 * t + ph0 * k) / k ** 1.4
        out += sig * env
    out = fft_filter(out, lowpass_gain(7000, 1.5))
    return normalise(out * np.minimum(1.0, t / 0.05) * np.minimum(1.0, (t[-1] - t) / 0.05))


def make_gong():
    t = seconds(4.0)
    rng = rng_for("gong_metal")
    f0 = tune_hz(36)
    ratios = [1.0, 1.47, 2.09, 2.56, 2.99, 3.62, 4.10, 4.66, 5.42, 6.63, 7.51, 9.28, 11.7]
    amps = rng.uniform(0.4, 1.0, len(ratios)) * (0.85 ** np.arange(len(ratios)))
    taus = 2.4 / (1 + 0.25 * np.arange(len(ratios)))
    y = np.zeros(len(t))
    for r, a, tau in zip(ratios, amps, taus):
        for d in (-0.6, 0.6):          # every mode a close pair: the slow beating of a real gong
            y += 0.5 * a * np.exp(-t / tau) * np.sin(2 * np.pi * (f0 * r + d * r * 0.4) * t + rng.uniform(0, 6.28))
    sizzle = fft_filter(noise(rng, len(t)), bandpass_gain(2000, 9000)) * (1 - np.exp(-t / 0.35)) * np.exp(-t / 1.3)
    y = y / np.max(np.abs(y)) + 0.15 * sizzle / np.max(np.abs(sizzle))
    return normalise(y * np.minimum(1.0, t / 0.002) * np.minimum(1.0, (t[-1] - t) / 0.2))


def make_voice_sweep():
    """A male voice at 130.8 Hz singing a - e - i - o - u in five seconds (a little vibrato, breath), the formants gliding between the vowels."""
    t = seconds(5.0)
    n = len(t)
    rng = rng_for("voice_sweep_aeiou")
    u = t / t[-1]
    f0 = 130.8 * (1 + 0.004 * np.sin(2 * np.pi * 5.2 * t)) * (1 + 0.02 * np.exp(-t / 0.15))
    ph = 2 * np.pi * np.cumsum(f0) / SR
    seq = ["a", "e", "i", "o", "u"]
    # the vowel at each time, a smooth crossing between neighbours
    pos = np.clip(u * (len(seq) - 1), 0, len(seq) - 1.0001)
    idx = pos.astype(int)
    frac = smooth_step(pos - idx)
    y = np.zeros(n)
    block = 2048                      # the formant filter follows in blocks: the amplitude of every harmonic is looked up once per block and interpolated
    ks = np.arange(1, 60)
    prev = None
    amps_blocks = []
    centres = []
    for b0 in range(0, n, block):
        c = min(b0 + block // 2, n - 1)
        fm = vowel_mix(seq[idx[c]], seq[min(idx[c] + 1, len(seq) - 1)], float(frac[c]))
        fk = ks * float(f0[c])
        amps_blocks.append(formant_gain(fk, fm) / ks ** 0.9 * (fk < 9000))
        centres.append(c)
    amps_arr = np.array(amps_blocks)
    centres = np.array(centres)
    for ki, k in enumerate(ks):
        a = np.interp(np.arange(n), centres, amps_arr[:, ki])
        y += a * np.sin(k * ph)
    breath = fft_filter(noise(rng, n), bandpass_gain(1000, 6000))
    y = y / np.max(np.abs(y)) + 0.045 * breath / np.max(np.abs(breath))
    env = smooth_step(t / 0.08) * (1 - smooth_step((t - 4.6) / 0.4))
    return normalise(y * env)


SAMPLES = [   # file, function -> data or (data, smpl)
    ("pluck_string.wav", lambda: (make_pluck("pluck_string", 60), (ROOT_NOTE, -1, -1))),
    ("mallet_marimba.wav", lambda: (make_mallet("mallet_marimba", 60), (ROOT_NOTE, -1, -1))),
    ("glass_ping.wav", lambda: (make_glass("glass_ping", 72), (72, -1, -1))),
    ("breath_noise_burst.wav", lambda: (make_breath(), None)),
    ("bowed_tone.wav", make_bowed),
    ("vowel_pad.wav", make_vowel_pad),
    ("vinyl_noise_bed.wav", make_vinyl),
    ("drum_loop_120bpm.wav", make_drums),
    ("rising_texture.wav", lambda: (make_rising_texture(), None)),
    ("chord_pad_sections.wav", lambda: (make_chord_pad(), (ROOT_NOTE, -1, -1))),
    ("gong_metal.wav", lambda: (make_gong(), (36, -1, -1))),
    ("voice_sweep_aeiou.wav", lambda: (make_voice_sweep(), (48, -1, -1))),
]


# ------------------------------------------------------------------------------------------------------------------------------------ instruments
def instrument_pluck_nylon():
    zones = [(24, 40, 36), (41, 49, 45), (50, 58, 54), (59, 67, 63), (68, 76, 72), (77, 108, 81)]
    files, regions = {}, []
    for lo, hi, root in zones:
        fn = f"samples/pluck_{root}.wav"
        files[fn] = wav_bytes(make_pluck(f"pluck_nylon_{root}", root, length=1.5, bright=1.0 if root < 70 else 0.8), smpl=(root, -1, -1))
        regions.append(f"<region> sample={fn} lokey={lo} hikey={hi} pitch_keycenter={root}")
    head = "// SynthyBoy factory instrument: nylon string plucks, six zones, made by scripts/gen-content-pack.py (CC0-1.0)\n<control>\n<group> loop_mode=no_loop ampeg_release=0.35 ampeg_attack=0.0\n"
    return "pluck_nylon", head + "\n".join(regions) + "\n", files


def instrument_marimba():
    zones = [(24, 52, 48), (53, 61, 57), (62, 70, 66), (71, 79, 75), (80, 108, 84)]
    files, regions = {}, []
    for lo, hi, root in zones:
        for layer, (lv, hv, hard) in enumerate(((1, 84, 0.45), (85, 127, 1.0))):
            fn = f"samples/marimba_{root}_v{layer + 1}.wav"
            files[fn] = wav_bytes(make_mallet(f"marimba_{root}_{layer}", root, length=1.1, hard=hard), smpl=(root, -1, -1))
            regions.append(f"<region> sample={fn} lokey={lo} hikey={hi} lovel={lv} hivel={hv} pitch_keycenter={root}")
    head = "// SynthyBoy factory instrument: marimba bars, five zones in two velocity layers, made by scripts/gen-content-pack.py (CC0-1.0)\n<control>\n<group> loop_mode=no_loop ampeg_release=0.25 ampeg_attack=0.0\n"
    return "mallet_marimba", head + "\n".join(regions) + "\n", files


def instrument_glass_bells():
    zones = [(24, 53, 48), (54, 65, 60), (66, 77, 72), (78, 108, 84)]
    files, regions = {}, []
    for lo, hi, root in zones:
        fn = f"samples/glass_{root}.wav"
        files[fn] = wav_bytes(make_glass(f"glass_bell_{root}", root, length=2.4), smpl=(root, -1, -1))
        regions.append(f"<region> sample={fn} lokey={lo} hikey={hi} pitch_keycenter={root}")
    head = "// SynthyBoy factory instrument: struck glass, four zones, made by scripts/gen-content-pack.py (CC0-1.0)\n<control>\n<group> loop_mode=no_loop ampeg_release=0.6 ampeg_attack=0.0\n"
    return "glass_bells", head + "\n".join(regions) + "\n", files


INSTRUMENTS = [instrument_pluck_nylon, instrument_marimba, instrument_glass_bells]


# ------------------------------------------------------------------------------------------------------------------------------ impulse responses
def ir_stereo(name, length, rt60, early, lp_hz, hp_hz, density_ramp, seed_extra=""):
    """A noise tail with an exponential decay (RT60 in seconds), early reflections (list of (time s, gain)), a low pass that closes with time and a high pass; L2 norm 0.5."""
    n = int(round(length * SR))
    t = np.arange(n) / SR
    out = np.zeros((n, 2))
    for ch in range(2):
        rng = rng_for(name + str(ch) + seed_extra)
        tail = noise(rng, n) * np.exp(-6.9078 * t / rt60) * smooth_step(t / density_ramp)
        # the damping: the tail's spectrum falls with time: three versions through a low pass at 1, 1/2, 1/4 of lp_hz, cross faded by the time
        a = fft_filter(tail, lowpass_gain(lp_hz, 2))
        b = fft_filter(tail, lowpass_gain(lp_hz * 0.45, 2))
        c = fft_filter(tail, lowpass_gain(lp_hz * 0.2, 2))
        w = np.clip(t / (rt60 * 0.7), 0, 1)
        tail = a * (1 - w) ** 2 + b * 2 * w * (1 - w) + c * w ** 2
        tail = fft_filter(tail, highpass_gain(hp_hz, 2))
        for (te, ge) in early:
            idx = int((te + (0.0007 if ch else 0.0)) * SR)
            if idx < n:
                out[idx, ch] += ge * (1 if (idx + ch) % 3 else -1)
        out[:, ch] += tail
    out[0, :] += 0.0
    return out


def make_ir_room():
    early = [(0.0, 0.6), (0.0071, 0.42), (0.0113, -0.35), (0.0167, 0.3), (0.0229, -0.25), (0.0291, 0.22), (0.0372, -0.17), (0.0463, 0.13)]
    y = ir_stereo("ir_small_room", 0.7, 0.42, early, 5200, 90, 0.02)
    y[:, :] = y / np.sqrt((y ** 2).sum() / 2)
    return y


def make_ir_plate():
    y = ir_stereo("ir_plate", 1.45, 1.25, [(0.0, 0.2)], 9000, 160, 0.004)
    # a plate sounds bright and dense from the first millisecond: an extra high band that lasts a short while
    rng = rng_for("ir_plate_sheen")
    n = y.shape[0]
    t = np.arange(n) / SR
    for ch in range(2):
        sheen = fft_filter(noise(rng, n), highpass_gain(5000)) * np.exp(-t / 0.35)
        y[:, ch] += 0.5 * sheen / max(np.std(sheen), 1e-9) * np.std(y[:, ch][:SR // 4])
    y = y / np.sqrt((y ** 2).sum() / 2)
    return y


def make_ir_cabinet():
    """A guitar cabinet colour: 80 Hz open back resonance, the presence hump at 2.5 kHz, a low pass at 5 kHz, 90 ms long, the two channels two different 'microphone' positions."""
    n = int(round(0.09 * SR))
    t = np.arange(n) / SR
    out = np.zeros((n, 2))
    for ch, (fc, q, hump) in enumerate(((2500.0, 1.4, 1.0), (3300.0, 1.2, 0.8))):
        rng = rng_for("ir_cabinet" + str(ch))
        x = np.zeros(n)
        x[0] = 1.0
        spec = np.fft.rfft(x)
        f = np.fft.rfftfreq(n, 1.0 / SR)
        h = (1.0 / np.sqrt(1 + ((np.maximum(f, 1.0) / 70.0) ** -4))) / np.sqrt(1 + (f / 5200.0) ** 8)   # the open back's roll off at the bottom and the speaker's top
        h = h * (1 + hump * formant_gain(f, [(fc, fc / q, 0.0)]) * 0.9) * (1 + 1.2 * formant_gain(f, [(95.0, 40.0, 0.0)]) * 0.4)
        y = np.fft.irfft(spec * h, n)
        y = y * np.exp(-t / 0.022) + 0.012 * noise(rng, n) * np.exp(-t / 0.02)
        out[:, ch] = y
    out = out / np.sqrt((out ** 2).sum() / 2) * 1.0
    return out


IMPULSES = [("small_room.wav", make_ir_room), ("plate.wav", make_ir_plate), ("cabinet_colour.wav", make_ir_cabinet)]


def samples_files():
    sm = {}
    for fname, fn in SAMPLES:
        r = fn()
        data, smpl = r if isinstance(r, tuple) else (r, None)
        sm[f"samples/{fname}"] = wav_bytes(data, smpl=smpl)
    for make in INSTRUMENTS:
        name, sfz, files = make()
        sm[f"instruments/{name}/{name}.sfz"] = sfz.encode("utf-8")
        for rel, b in files.items():
            sm[f"instruments/{name}/{rel}"] = b
    for fname, fn in IMPULSES:
        sm[f"impulses/{fname}"] = wav_bytes(fn(), bits=24)
    return sm

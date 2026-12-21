---
name: mpc-tab-latency
description: Measure SynthyBoy tab-switch latency (tap to overlay view arrival) on the MPC Key 61 or MPC XL over Wi-Fi SSH without screenshot overhead during timing. Use whenever tab switches or UI responsiveness on hardware are to be measured.
---

# Measure tab-switch latency on MPC Key 61 / XL

Use the [navigation prerequisites](../mpc-open-screen/SKILL.md#prerequisites). The tool verifies the screen and reads the footer with `mpc-screen.py`, then polls `/tmp/synthyboy-overlay-status.txt` on-device over multiplexed SSH.

```bash
python3 .agents/skills/mpc-tab-latency/mpc-switch-latency.py [--device k61|xl] [--passes 2] [--pages 1,2] [--raw FILE]
```

- `--device k61|xl`: target device (default `k61`).
- `--between TAB_A,TAB_B --count N`: N switches alternating between two tabs of one footer page (different footer keys).
- `--passes N`: passes over the footer pages (default 2); `--pages 1,2`: which footer pages; `--raw FILE`: keep the raw steps.
- The timed loop runs in ONE shell on the device (no SSH round trip in the timing). It measures tabs (another footer key) and sub-tabs (the same key again) as "tap until the plugin status names the new view" (detection grid 100 ms).

## Rules
1. The script takes the device lock. Use `--no-lock` only if this session already holds it.
2. No blind taps: the screen is confirmed through `mpc-screen.py` and the footer cells are read before tapping.
3. Nothing is written into the repository; SSH control sockets live in `/tmp/`.
4. Record a measured number as one row of `docs/measurements/measurements.csv`.

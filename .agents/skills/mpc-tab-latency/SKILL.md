---
name: mpc-tab-latency
description: Measure SynthyBoy tab-switch latency (tap to overlay view arrival) on the MPC Key 61 or MPC XL over Wi-Fi SSH without screenshot overhead during timing. Use whenever tab switches or UI responsiveness on hardware are to be measured.
---

# Measure tab-switch latency on MPC Key 61 / XL

Prerequisites: those of the `mpc-open-screen` skill. The tool uses `mpc-screen.py` for screen verification and footer reading, then measures tap-to-view-arrival latency over one multiplexed SSH connection (`ControlMaster`) by polling `/tmp/synthyboy-overlay-status.txt`.

```bash
python3 .agents/skills/mpc-tab-latency/mpc-switch-latency.py [--device k61|xl] [--passes 2] [--pages 1,2] [--raw FILE]
```

- `--device k61|xl`: target device (default `k61`).
- `--between TAB_A,TAB_B --count N`: N switches alternating between two tabs of one footer page (different footer keys).
- `--passes N`: passes over the footer pages (default 2); `--pages 1,2`: which footer pages; `--raw FILE`: keep the raw steps.
- The timed loop runs in ONE shell on the device (no SSH round trip in the timing). It measures tabs (another footer key) and sub-tabs (the same key again) as "tap until the plugin status names the new view" (detection grid 100 ms).

## Rules
1. Shared device: take the device lock first, as in `mpc-open-screen` (the script itself does not).
2. No blind taps: the screen is confirmed through `mpc-screen.py` and the footer cells are read before tapping.
3. Nothing is written into the repository; SSH control sockets live in `/tmp/`.
4. Record a measured number as one row of `docs/measurements/measurements.csv`.

---
name: mpc-tab-latency
description: Measure SynthyBoy tab-switch latency (tap to overlay view arrival) on the MPC Key 61 or MPC XL over Wi-Fi SSH without DRM screenshot overhead during timing. Use whenever the user asks to measure tab switches ("tabváltások", "tab switch latency") or UI responsiveness on hardware.
---

# Measure SynthyBoy tab-switch latency on MPC Key 61 / XL

Uses `.agents/skills/mpc-open-screen/mpc-screen.py` for safe screen verification and footer reading, then measures actual tap-to-view-arrival latency over a multiplexed SSH connection (`ControlMaster`) by polling `/tmp/synthyboy-overlay-status.txt`.

```bash
python3 .agents/skills/mpc-tab-latency/mpc-switch-latency.py [--device k61|xl] [--passes 2] [--pages 1,2] [--raw FILE]
```

- `--device k61|xl`: target device (`k61` default, `xl` for MPC XL).
- `--between TAB_A,TAB_B --count N`: N switches alternating between two tabs of one footer page (different footer keys), same step, same table (`scripts/xl-inpage-list-probe.sh switch`).
- `--passes N`: passes over the footer pages (default `2`); `--pages 1,2`: which footer pages; `--raw FILE`: keep the raw steps.
- The timed loop runs in ONE shell on the device (no SSH round trip in the timing); it measures tabs (another footer key) and sub-tabs (the same key again) as "tap until the plugin status names the new view" (detection grid 100 ms). 

## Rules

1. The caller takes the device lock before and releases it after (`mkdir`/`rmdir` of `DEVICE-LOCK`, `DEVICE-LOCK-XL` for the XL, in the folder `MPC_TOOLS` names, default `.hw-local/mpc-tools` next to the checkout); the script itself does not.
2. Never sends blind taps: confirms the screen via `mpc-screen.py` first and reads the current footer cells before tapping.
3. Never writes files into the repository; temporary SSH control sockets live in `/tmp/`.

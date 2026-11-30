---
name: mpc-tab-latency
description: Measure SynthyBoy tab-switch latency (tap to overlay view arrival) on the MPC Key 61 or MPC XL over Wi-Fi SSH without DRM screenshot overhead during timing. Use whenever the user asks to measure tab switches ("tabváltások", "tab switch latency") or UI responsiveness on hardware.
---

# Measure SynthyBoy tab-switch latency on MPC Key 61 / XL

Uses `.agents/skills/mpc-open-screen/mpc-screen.py` for safe screen verification and footer reading, then measures actual tap-to-view-arrival latency over a multiplexed SSH connection (`ControlMaster`) by polling `/tmp/synthyboy-overlay-status.txt`.

```bash
python3 .agents/skills/mpc-tab-latency/mpc-tab-latency.py [--device k61|xl] [--reps 3] [--tabs "Play 1,Osc A,Filter 1,Env 1,LFO 1"]
```

- `--device k61|xl`: target device (`k61` default, `xl` for MPC XL).
- `--reps N`: repetitions per tab transition (default `3`).
- `--tabs LIST`: comma-separated tab names or view ids (default: measures all visible tabs on the current/Play 1 footer page, cycling around).
- `--no-lock`: skip `DEVICE-LOCK` creation/removal when the caller already holds the lock.

## Rules

1. Acquires `/Users/szabi/Documents/Projects/Safian/.hw-local/mpc-tools/DEVICE-LOCK` (`DEVICE-LOCK-XL` for XL) and releases it on exit.
2. Never sends blind taps: confirms the screen via `mpc-screen.py` first and reads the current footer cells before tapping.
3. Never writes files into the repository; temporary SSH control sockets live in `/tmp/`.

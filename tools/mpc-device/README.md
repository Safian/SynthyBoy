# tools/mpc-device

These static helpers run on the MPC using root SSH, DRM and evdev. The [screen tool](../../.agents/skills/mpc-open-screen/SKILL.md) copies them on demand. They ship separately from the plugin.

Copyright (C) 2026 Safian Szabolcs. SPDX-License-Identifier: AGPL-3.0-or-later.

| Source | Binary | What it does |
|---|---|---|
| `drmgrab.c` | `drmgrab`, `arm64/drmgrab` | Reads the framebuffer an active DRM CRTC scans out (the host picture). Prints `W H PITCH FOURCC MODIFIER` and the raw pixels to stdout. Read-only. Usage: `drmgrab [/dev/dri/cardN]`. |
| `pgrab.c` | `pgrab-arm32`, `pgrab-arm64` | Reads the framebuffer of ONE display plane (the plugin's overlay plane). Same output format. Usage: `pgrab /dev/dri/cardN PLANE_ID`. Read-only. |
| `mtouch.c` | `mtouch` | Key 61 touch injector (`/dev/input/event0`): `tap X Y [holdms]`, `drag X1 Y1 X2 Y2 [ms]`, `info`; X, Y in the upright 1280x800 picture. |
| `xtouch.c` | `xtouch-arm64` | XL touch injector (panel rotated the other way). It identifies the built-in ILI210x touchscreen even if its event node changes at boot. `info` reports the selected node without touching the screen. |
| `uiwait.c` | `uiwait-arm32`, `uiwait-arm64` | Sleeps until the plugin reports a page (`view NAME MS`, inotify on its status file) or until the host's picture rests after a touch (`still MS CMD ...`, one look per vblank). |

## Build

```sh
tools/mpc-device/build.sh [--out DIR]
```

Needs Docker; cross-compiles with a Debian 12 toolchain, static, `-Werror`. `DIR` defaults to `$MPC_TOOLS`, else `.hw-local/mpc-tools` above the checkout; this is where `mpc-screen.py` looks for the binaries.

## Key 61 live browser view

With SSH access configured in `scripts/device-env.sh`, run this from the checkout:

```sh
python3 scripts/k61-live-screen.py
```

Open [the live screen](http://127.0.0.1:8765/). Use `--port` to choose another local port or `--fps` to limit capture requests. Close the browser tab to pause capture. Press Ctrl-C to stop the server. The viewer carries the screen image and uses read-only capture over SSH.

Install Pillow. The viewer needs `/tmp/drmgrab` and `/tmp/pgrab` on the Key 61. To copy missing binaries, use `python3 .agents/skills/mpc-open-screen/mpc-screen.py --device k61 photo /tmp/key61` after building the helpers. See [shared device configuration](../../.agents/skills/akai-mpc-ssh-deploy/SKILL.md) for SSH targets.

The capture keeps the host and SynthyBoy planes only if their framebuffer IDs agree before and after the read. It uses the same composition as `mpc-screen.py`, including for the dimmed standby picture. It uses Zstandard when the CLI is available at both ends and gzip otherwise. For scripts, `/frame.jpg` returns the next complete frame, `/stream.mjpg` streams the frames, and `/status` reports the latest capture state.

## MP4 screen recording

With SSH access, Pillow, Zstandard and FFmpeg on the Mac, build the streaming helper for the MPC you want to record:

```sh
tools/mpc-device/build.sh --recorder-only --device k61
python3 scripts/mpc-record-screen.py --device k61 --seconds 8 ~/Movies/synthyboy-key61.mp4

tools/mpc-device/build.sh --recorder-only --device xl
python3 scripts/mpc-record-screen.py --device xl --seconds 8 ~/Movies/synthyboy-xl.mp4
```

Open a SynthyBoy page with a live graph and wait for the recording message before playing or using the controls. Both the native screen and the SynthyBoy overlay are recorded. The output contains video only. The recorder takes the device lock and prepares the temporary capture helpers if needed.

The summary reports frames received from the MPC, changes to the complete image and overlay, and frames written to the MP4. The file plays at 30 fps. It repeats the previous image when no new capture is available at an output frame boundary. The streaming helper defaults to 36 source captures per second, timestamps frames on the device and sends the native background again when its pixels change. The recorder uses request-driven capture if the streaming helper has not been built. Use `--fps` to set the source rate explicitly. See the recording measurements for [Key 61](../../docs/measurements/README.md#m-682) and [XL](../../docs/measurements/README.md#m-679).

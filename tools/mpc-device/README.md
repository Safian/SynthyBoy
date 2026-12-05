# tools/mpc-device

Small static programs that run ON the MPC and that `.agents/skills/mpc-open-screen/mpc-screen.py` copies to the device on demand (it needs root over SSH and the kernel DRM / evdev interfaces; nothing here is part of the plugin).

Copyright (C) 2026 Safian Szabolcs. SPDX-License-Identifier: AGPL-3.0-or-later.

| Source | Binary | What it does |
|---|---|---|
| `drmgrab.c` | `drmgrab`, `arm64/drmgrab` | Reads the framebuffer an active DRM CRTC scans out (the host picture). Prints `W H PITCH FOURCC MODIFIER` and the raw pixels to stdout. Read-only. Usage: `drmgrab [/dev/dri/cardN]`. |
| `pgrab.c` | `pgrab-arm32`, `pgrab-arm64` | Reads the framebuffer of ONE display plane (the plugin's overlay plane). Same output format. Usage: `pgrab /dev/dri/cardN PLANE_ID`. Read-only. |
| `mtouch.c` | `mtouch` | Key 61 touch injector (`/dev/input/event0`): `tap X Y [holdms]`, `drag X1 Y1 X2 Y2 [ms]`, `info`; X, Y in the upright 1280x800 picture. |
| `xtouch.c` | `xtouch-arm64` | The same for the XL (`/dev/input/event2`, panel rotated the other way). |

## Build

```sh
tools/mpc-device/build.sh [--out DIR]
```

Needs Docker; cross-compiles with a Debian 12 toolchain, static, `-Werror`. `DIR` defaults to `$MPC_TOOLS`, else `.hw-local/mpc-tools` in the folder that holds the checkout; this is where `mpc-screen.py` looks for the binaries.

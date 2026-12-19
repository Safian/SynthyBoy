---
name: mpc-open-screen
description: Open a SynthyBoy screen on the MPC Key 61 or the MPC XL and take its picture (open the test project after an install, go to a tab or sub-tab such as Osc A, Filter 2 or Voice) with every step verified. Use before any device capture, tap sequence or check, and whenever a task says "open the screen", "go to the page" or "open the project" on the device. Never send taps to a screen that was not just confirmed.
---

# Open a screen on the MPC Key 61 or the MPC XL

## Prerequisites
- SSH key login to the device (developer mode on); the address `user@host` of each device: `MPC_K61_HOST`, `MPC_XL_HOST`, read by `scripts/device-env.sh` from the environment or from `${MPC_TOOLS}/devices.env` (`NAME=user@host` lines).
- The device tools folder `MPC_TOOLS` (default `.hw-local/mpc-tools` in the folder that holds the checkout) with the on-device binaries, built from `tools/mpc-device/` by `tools/mpc-device/build.sh` (Docker): `pgrab-arm32` / `pgrab-arm64` (overlay plane grabber), `drmgrab` / `arm64/drmgrab` (host screen grabber), `mtouch` (Key 61 touch injector), `xtouch-arm64` (XL). The tool copies them to `/tmp` on the device when missing.
- A test project named `Sbtest` on the device (see "Test project").
- The SynthyBoy package installed and the device app restarted since.
- Python 3 with Pillow.

## Use
Use this tool; do not work out tap coordinates yourself. To reach a state that needs several taps, use `scripts/device-tap-route.sh` (one call, every step confirmed and photographed); single `tap` calls only for one point.

```bash
python3 .agents/skills/mpc-open-screen/mpc-screen.py [--device xl] open "Osc A"
```

- `open <screen>`: opens the named SynthyBoy tab or view. Before entering the editor, a single two-minute deadline covers the project selector, SAMPLE NOT FOUND, Main and Instruments. The tool looks for the visible Sbtest label, taps RESOLVE on the missing-sample prompt, and uses Instruments → EDIT INSTRUMENT when Main appears.
- `open` (no screen): opens the editor and reports the visible plugin tab. It uses the plugin status file when available, or confirms both native skin markers on release builds. The tool waits without touching in unrecognised frames and saves a screenshot on timeout. A tap on standby is retried once after the same screen is confirmed awake. The selector also gets one retry if it remains visible with the same Sbtest tile after an initial tap.
- Each SSH command has a 20-second limit, including after connection. An interrupted read supplies no screen evidence. A timed-out touch reports an error and stops the command; an unfinished helper upload can be retried on the next attempt.
- `open <screen> --photo OUT`: then takes the picture: `OUT.png` is the host picture with the plugin's overlay plane composed over it (what a user sees), `OUT-host.png` the host alone. When the plane cannot be read (no plugin screen, app just restarted) the picture is the host alone and the tool says so. `photo OUT` takes the picture of what is on screen now. This is the only capture tool.
- `capture SCREEN` uses the [photo workflow](../mpc-screen-photo/SKILL.md) and saves a verified reference picture by default.
- `status`: the plugin view, a recognised startup screen, or an unknown screen with a diagnostic screenshot.
- On the XL, `status` also reports PLAY in blurred standby. To change the page from standby, the opener touches the empty PLAY background once and waits for an awake editor frame with both skin markers before reading and using the footer.
- `footer [N]`: what the six footer cells show and the plugin page; with N taps that cell if the screen shows a key or an arrow there. The footer is a sliding window: cell N is not always function key N.
- `tap X Y --page VIEW` (the building block; for any route of taps use `scripts/device-tap-route.sh` below, not repeated `tap` calls): taps one point of the 1280x800 picture, only while the plugin reports exactly the page VIEW and only inside the page body (y 110..735). `--hold MS` keeps the finger down (a long press, 100..3000 ms). `--page list` confirms the list panel from plugin status or the native SELECT drawer from the host image, including a dimmed drawer on the Key 61. It accepts any point (a row, the back arrow, the pager, or beside the drawer to end the list). Take the point from a photo first. `scripts/k61-list-probe.sh VIEW X Y PHOTO` opens one list, photographs it and closes it without choosing.
- `tap X Y --page numeric` accepts taps after recognizing the XL native numeric keypad from its fixed digits. Take the digit and confirmation positions from a photo first.
- `scripts/device-tap-route.sh DEVICE OUTDIR "X Y PAGE"...`: the way to walk a route of several taps (a type list, a folder path, a prepared state). One call runs every step with the page confirmed before each tap, saves a photo after each step and stops at the first refused step. Use it for any sequence of two or more taps; single `tap` calls are for one point only. Take the points from photos of the same start state.
- `list`: every screen with its tab name, footer key and sub-tab.

## Rules
1. Every touch requires a recognised screen. The tool reads the displayed footer before touching a function key. Startup accepts a fresh plugin status file (`/tmp/synthyboy-overlay-status.txt`, older than 10 s is stale) or an exact pair of native skin markers. The release fallback identifies the tab only. Detailed capture still requires the developer build's diagnostics.
2. A device is shared hardware: when several people or sessions use one, take a lock first (`mkdir "$MPC_TOOLS/DEVICE-LOCK"`, XL: `DEVICE-LOCK-XL`; `rmdir` when done; if it exists, wait).
3. The tool holds a copy of the tab list of `skin/TUI.json` (`TABS` in `mpc-screen.py`). When tabs or sub-tabs are added, removed, renamed or reordered, update it in the same change.
4. Default device: Key 61. `--device xl` or `MPC_DEVICE=xl`: the XL. The XL panel is rotated the other way (its own touch injector) and its footer pages as a window of four keys between "<" and ">" (Key 61: five keys and ">", then "<" and five keys); the tool reads the six footer cells before every tap and needs no model of it.
5. Diagnostic `--photo` and `photo OUT` outputs go to an external scratch folder. Use the [photo workflow](../mpc-screen-photo/SKILL.md) for the current screen library.

## Test project
- The test project is `Sbtest`. The opener checks the label in all six visible "OPEN A RECENT PROJECT" slots and leaves the selector alone if its label is missing or ambiguous. `select-project-ref.png` (Key 61) and `select-project-ref-xl.png` (XL) next to the tool recognise the host's "Select Project" screen; `host-main-ref*.png` and `host-instruments-ref.png` the main and INSTRUMENTS screens.
- The host keeps a snapshot of the Q-Link map inside a project and the snapshot wins over the skin. After the parameter numbering or `Q-Links.json` changed, reset the project at install: `scripts/device-test-project.sh [--device k61|xl] reset <Q-Links.json>` (`check` only compares; `put <file.xpj>` writes a project as `Sbtest`). `Sbtest` is disposable. Dead Q-Link knobs or "PLUGIN PARAMETER <n>" on the XL's knob displays mean a stale snapshot, not a plugin fault.

## Test
`python3 .agents/skills/mpc-open-screen/test_mpc_screen.py`: offline (device profiles, navigation against a simulated device, frame decoder, composer). Run it after every change of the tool.

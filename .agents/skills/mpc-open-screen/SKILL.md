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
Use this tool; do not work out tap coordinates yourself.

```bash
python3 .agents/skills/mpc-open-screen/mpc-screen.py [--device xl] open "Osc A"
```

- `open <screen>`: `<screen>` is a tab name (`"Osc A"`, `"Filter 2"`, `Voice`, any case) or a view id (`osca`, `filter2`, `voice`). If the device shows the project selector (after every install the app restarts), the tool opens the test project first. When the host shows its "SAMPLE NOT FOUND" dialog while the test project loads, the tool taps RESOLVE (recognised from `host-sample-missing-ref.png`). It also works from the host's main screen: the second icon from the bottom of the left menu opens INSTRUMENTS, EDIT INSTRUMENT at its bottom right opens the plugin editor. Each screen is recognised from the picture; on any other screen nothing is tapped.
- `open` (no screen): only opens the test project and waits for the plugin. On both devices, the tool recognizes the blurred Select Project, Sample Not Found and Main controls in standby. If the first tap only wakes the screen, the tool confirms the screen again before retrying.
- `open <screen> --photo OUT`: then takes the picture: `OUT.png` is the host picture with the plugin's overlay plane composed over it (what a user sees), `OUT-host.png` the host alone. When the plane cannot be read (no plugin screen, app just restarted) the picture is the host alone and the tool says so. `photo OUT` takes the picture of what is on screen now. This is the only capture tool.
- `capture SCREEN` uses the [photo workflow](../mpc-screen-photo/SKILL.md) and saves a verified reference picture by default.
- `status`: the plugin screen, the project selector, or an unknown screen (a screenshot is saved and its path printed).
- `footer [N]`: what the six footer cells show and the plugin page; with N taps that cell if the screen shows a key or an arrow there. The footer is a sliding window: cell N is not always function key N.
- `tap X Y --page VIEW`: taps one point of the 1280x800 picture, only while the plugin reports exactly the page VIEW and only inside the page body (y 110..735). `--page list` confirms the list panel from plugin status or the native SELECT drawer from the host image, including a dimmed drawer on the Key 61. It accepts any point (a row, the back arrow, the pager, or beside the drawer to end the list). Take the point from a photo first. `scripts/k61-list-probe.sh VIEW X Y PHOTO` opens one list, photographs it and closes it without choosing.
- `tap X Y --page numeric` accepts taps after recognizing the XL native numeric keypad from its fixed digits. Take the digit and confirmation positions from a photo first.
- `list`: every screen with its tab name, footer key and sub-tab.

## Rules
1. Every step is confirmed from the plugin status file (`/tmp/synthyboy-overlay-status.txt`, older than 10 s is stale) and from the footer read off the screen. On an unknown screen (host dialog, another mode) the tool stops without tapping and saves a screenshot: look at it and decide; do not retry blindly.
2. A device is shared hardware: when several people or sessions use one, take a lock first (`mkdir "$MPC_TOOLS/DEVICE-LOCK"`, XL: `DEVICE-LOCK-XL`; `rmdir` when done; if it exists, wait).
3. The tool holds a copy of the tab list of `skin/TUI.json` (`TABS` in `mpc-screen.py`). When tabs or sub-tabs are added, removed, renamed or reordered, update it in the same change.
4. Default device: Key 61. `--device xl` or `MPC_DEVICE=xl`: the XL. The XL panel is rotated the other way (its own touch injector) and its footer pages as a window of four keys between "<" and ">" (Key 61: five keys and ">", then "<" and five keys); the tool reads the six footer cells before every tap and needs no model of it.
5. Diagnostic `--photo` and `photo OUT` outputs go to an external scratch folder. Use the [photo workflow](../mpc-screen-photo/SKILL.md) for the current screen library.

## Test project
- The test project is `Sbtest` (first entry of "OPEN A RECENT PROJECT"; if another project was opened last the order changes: check with `status` and the screenshot). `select-project-ref.png` (Key 61) and `select-project-ref-xl.png` (XL) next to the tool recognise the host's "Select Project" screen; `host-main-ref*.png` and `host-instruments-ref.png` the main and INSTRUMENTS screens.
- The host keeps a snapshot of the Q-Link map inside a project and the snapshot wins over the skin. After the parameter numbering or `Q-Links.json` changed, reset the project at install: `scripts/device-test-project.sh [--device k61|xl] reset <Q-Links.json>` (`check` only compares; `put <file.xpj>` writes a project as `Sbtest`). `Sbtest` is disposable. Dead Q-Link knobs or "PLUGIN PARAMETER <n>" on the XL's knob displays mean a stale snapshot, not a plugin fault.

## Test
`python3 .agents/skills/mpc-open-screen/test_mpc_screen.py`: offline (device profiles, navigation against a simulated device, frame decoder, composer). Run it after every change of the tool.

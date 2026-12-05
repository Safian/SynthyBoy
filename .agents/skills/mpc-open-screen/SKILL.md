---
name: mpc-open-screen
description: Open a SynthyBoy screen on the MPC Key 61 or the MPC XL and take its picture (open the test project after an install, go to a tab or sub-tab such as Osc A, Filter 2 or Voice) with every step verified. Use before any device capture, tap sequence or check, and whenever a task says "open the screen", "go to the page" or "open the project" on the device. Never send taps to a screen that was not just confirmed.
---

# Open a screen on the MPC Key 61 or the MPC XL

Use the tool of this skill; do not work out tap coordinates yourself.

```bash
python3 .agents/skills/mpc-open-screen/mpc-screen.py open "Osc A"
```

- `open <screen>`: opens the screen. `<screen>` is a tab name (`"Osc A"`, `"Filter 2"`, `Voice`, any case) or a view id (`osca`, `filter2`, `voice`). If the device shows the project selector (it does after every install, because the app restarts), the tool opens the test project first.
- `open` (no screen): only opens the test project and waits for the plugin.
- `open <screen> --photo OUT`: opens the screen and then takes the picture: `OUT.png` is what the owner sees (the host picture with the plugin's own display plane composed over it), `OUT-host.png` the host alone. `photo OUT` takes the picture of what is on screen now. When the plugin plane cannot be read (no plugin screen, the app just restarted) the picture is the host alone and the tool says so. This is the ONLY capture tool: there is no separate photo script.
- `open` (any form) also works from the host's MAIN SCREEN: the second icon from the bottom of the left menu opens the INSTRUMENTS screen (the plugin switcher), EDIT INSTRUMENT at its bottom right opens the plugin's editor. The tool recognises both screens from the picture (`host-main-ref.png`, `host-instruments-ref.png`, taken on the XL; both devices share the 1280x800 layout), taps the two places (`host_menu`, `edit_button` of the profile) and nothing else; on any other screen it still taps nothing. After an install or an app restart no manual opening of the editor is needed.
- `status`: says what the device shows: the plugin screen, the project selector, or an unknown screen (it saves a screenshot and prints its path).
- `footer [N]`: what the six footer cells show and the plugin page; with N it taps that footer cell if the screen shows a key or an arrow there (diagnosis of a page the plugin does not report). The footer is a sliding window: cell N is not always function key N.
- `tap X Y --page VIEW`: taps one point of the 1280x800 picture, only while the plugin reports exactly the page VIEW and only inside the page body (y 110..735); `--page list` is for an open list panel (the plugin status says `list: open`): any point, a row, the back arrow, the pager or beside the drawer (x 1000) to end the list. Look at a photo first and take the point from it. `scripts/k61-list-probe.sh VIEW X Y PHOTO` opens one list, photographs it and closes it without choosing.
- `list`: every screen with its tab name, footer key and sub-tab.

## Rules

1. Take the device lock before and release it after: `mkdir "$MPC_TOOLS/DEVICE-LOCK"` (default folder `.hw-local/mpc-tools` next to the checkout) (the XL: `DEVICE-LOCK-XL`), then `rmdir` it. If the lock exists, another session is using the device: wait or ask.
2. The tool confirms every step from the plugin's status file and stops without tapping when the device shows something it does not know (a host dialog, another mode). Then look at the screenshot it saved and decide; do not retry blindly.
3. Using the owner's device is a hardware action: follow the project and global rules about when the device may be used.
4. The tool holds a copy of the tab list of `skin/TUI.json`. When a change adds, removes, renames or reorders tabs or sub-tabs, update the `TABS` table in `mpc-screen.py` in the same change (its header shows how to print the list).
5. The default device is the Key 61 (`MPC_K61_HOST`, user@address or the line in `$MPC_TOOLS/devices.env`); `--device xl` is the XL. Use the device the owner assigned to the work.
6. Screenshots it saves go to `MPC_SHOT_DIR` (set it to your scratch directory), never into the repository. For the screen image library use the `mpc-screen-photo` skill after the screen is open.

## Devices

- Key 61: the default (`MPC_K61_HOST`, user@address or the line in `$MPC_TOOLS/devices.env`).
- XL: `--device xl` or `MPC_DEVICE=xl` (`MPC_XL_HOST`, user@address or the line in `$MPC_TOOLS/devices.env`).

Both profiles are checked on their device: the project selector and opening the project, every kind of screen change, the photo. What differs is in the profile and in what the tool reads from the screen: the XL panel is turned the other way (picture rotation, its own touch injector `/tmp/xtouch`), and the footer pages differently (Key 61: five keys and ">", then "<" and five keys; XL: a window of four keys between "<" and ">"). The SDK does not describe the footer paging; the tool reads the six footer cells before every tap, so it needs no model of it. Use the device the owner assigned to the work, with its own lock (`DEVICE-LOCK` for the Key 61, `DEVICE-LOCK-XL` for the XL).

## What it relies on

- The device tools outside the repository: `.hw-local/mpc-tools/` next to the checkout (`pgrab-arm32` / `pgrab-arm64`, the plane grabbers, and `xtouch-arm64`, the XL touch injector: the tool copies them to the device when missing; `/tmp/mtouch` on the Key 61 and `/tmp/drmgrab` must be on the device). Override the folder with `MPC_TOOLS`.
- `select-project-ref.png` (Key 61) and `select-project-ref-xl.png` (XL) next to the tool: the top left of the host's "Select Project" screen, used to recognise it.
- The test project is always `Sbtest` and always holds the plugin as the current build defines it. The host keeps a snapshot of the Q-Link map inside a project and the snapshot wins over the skin, so after a change of the parameter numbering or of `Q-Links.json` the project is reset without asking: every install runs `scripts/device-test-project.sh [--device k61|xl] reset <Q-Links.json>` (it empties a stale stored map; `check` only compares; `put <file.xpj>` writes a project as `Sbtest`). `Sbtest` is disposable: delete, overwrite or recreate it whenever the work needs it, without asking (this covers only the project of that name on the two test devices). Dead Q-Link knobs or "PLUGIN PARAMETER <n>" on the XL's knob displays in the test project mean a stale snapshot, not a plugin fault.
- The first entry of "OPEN A RECENT PROJECT" is the test project (`Sbtest.xpj`). If another project was opened last, the order changes: check with `status` and the screenshot.
- `test_mpc_screen.py` next to the tool: the offline test (device profiles, the navigation against a simulated device, the frame decoder and the composer). Run it after every change of the tool: `python3 .agents/skills/mpc-open-screen/test_mpc_screen.py`.

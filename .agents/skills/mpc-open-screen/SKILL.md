---
name: mpc-open-screen
description: Open Sbtest, navigate verified MPC Key 61 or XL screens and capture diagnostic frames. Use before device taps and captures.
---

# Open a screen on the MPC Key 61 or the MPC XL

## Prerequisites
- Configure [SSH access](../akai-mpc-ssh-deploy/SKILL.md) and [device helpers](../../../tools/mpc-device/README.md#build). The tool copies missing helpers to `/tmp` on the MPC. Set `MPC_TOOLS` for a non-default directory.
- A test project named `Sbtest` on the device (see "Test project").
- The SynthyBoy package installed and the device app restarted since.
- Python 3 with Pillow.

## Use
Use the commands below with points from confirmed frames.

```bash
python3 .agents/skills/mpc-open-screen/mpc-screen.py [--device xl] open "Osc A"
```

- `open <screen>`: opens the named SynthyBoy tab or view. Before entering the editor, a single two-minute deadline covers the project selector, SAMPLE NOT FOUND, Main and Instruments. The tool looks for the visible Sbtest label, taps RESOLVE on the missing-sample prompt, and uses Instruments → EDIT INSTRUMENT when Main appears. When the left menu of Main was rearranged and is not recognised, it opens the grid menu (top left) and taps TRACK EDIT, wherever that icon stands on the first page.
- `open` (no screen): opens the editor and reports the visible plugin tab. It uses the plugin status file when available, or confirms both native skin markers on release builds. The tool waits without touching in unrecognised frames and saves a screenshot on timeout. A tap on standby is retried once after the same screen is confirmed awake. The selector also gets one retry if it remains visible with the same Sbtest tile after an initial tap.
- Each SSH command has a 20-second limit, including after connection. An interrupted read supplies no screen evidence. A timed-out touch reports an error and stops the command; an unfinished helper upload can be retried on the next attempt.
- `open <screen> --photo OUT`: then takes the picture: `OUT.png` is the host picture with the plugin's overlay plane composed over it (what a user sees), `OUT-host.png` the host alone. When the plane cannot be read (no plugin screen, app just restarted) the picture is the host alone and the tool says so. `photo OUT` takes the picture of what is on screen now. This is the only capture tool.
- `capture SCREEN` uses the [photo workflow](../mpc-screen-photo/SKILL.md) and saves a verified reference picture by default.
- `status`: the plugin view, a recognised startup screen, or an unknown screen with a diagnostic screenshot.
- A dimmed, blurred frame is the host's screen saver (nobody touched the device). On the project selector the opener touches the title bar once to wake it, then reads the Sbtest tile.
- On the XL, `status` also reports PLAY in blurred standby. To change the page from standby, the opener touches the empty PLAY background once and waits for an awake editor frame with both skin markers before reading and using the footer.
- `footer [N]`: what the six footer cells show and the plugin page; with N taps that cell if the screen shows a key or an arrow there. The footer is a sliding window: cell N is not always function key N.
- `tap X Y --page VIEW`: taps one point of the 1280x800 picture, only while the plugin reports exactly the page VIEW and only inside the page body (y 110..735). `--hold MS` keeps the finger down (a long press, 100..3000 ms). `--page list` confirms the list panel from plugin status or the native SELECT drawer from the host image, including a dimmed drawer on the Key 61. It accepts any point (a row, the back arrow, the pager, or beside the drawer to end the list). Take the point from a photo first. `scripts/k61-list-probe.sh VIEW X Y PHOTO` opens one list, photographs it and closes it without choosing.
- `drag X1 Y1 X2 Y2 --page VIEW` (Key 61): one finger drag between two points of the page body, only while the plugin reports exactly the page VIEW; for turning a dial or moving a handle.
- `route STEP...`: a known sequence in one call and over one connection, for example `route open:filter1 tap:700:138:filter1 tap:300:205:list --photo OUT`. Steps: `open:VIEW`, `page:VIEW` (only waits for it, after a list), `tap:X:Y:PAGE[:HOLD_MS]`, `drag:X1:Y1:X2:Y2:PAGE`. No fixed delays: `uiwait` on the device sleeps until the plugin reports the page and, after a touch, until the host's picture rests. A refused step ends the route. Prefer it to single `tap` calls.
- `tap X Y --page numeric` accepts taps after recognizing the XL native numeric keypad from its fixed digits. Take the digit and confirmation positions from a photo first.
- `scripts/device-note.sh DEVICE SECONDS NOTE...` holds notes on the MPC, for a picture of what a page shows while notes sound. Start it in the background, then take the photo.
- `scripts/device-tap-route.sh DEVICE OUTDIR "X Y PAGE"...`: the way to walk a route of several taps (a type list, a folder path, a prepared state). One call runs every step with the page confirmed before each tap, saves a photo after each step and stops at the first refused step. Use it for any sequence of two or more taps; single `tap` calls are for one point only. Take the points from photos of the same start state.
- `list`: every screen with its tab name, footer key and sub-tab.

## Rules
1. Every touch requires a recognised screen. The tool reads the displayed footer before touching a function key. Startup accepts a fresh plugin status file (`/tmp/synthyboy-overlay-status.txt`, older than 10 s is stale) or an exact pair of native skin markers. The release fallback identifies the tab only. Detailed capture still requires the developer build's diagnostics.
2. Serialize shared access. For manual navigation take `mkdir "$MPC_TOOLS/DEVICE-LOCK"` (XL uses `DEVICE-LOCK-XL`). Wait if occupied and release with `rmdir` afterwards. The `capture` command takes its own lock. Release a manual lock before invoking it.
3. The tool holds a copy of the tab list of `skin/TUI.json` (`TABS` in `mpc-screen.py`). When tabs or sub-tabs are added, removed, renamed or reordered, update it in the same change.
4. Default device: Key 61. `--device xl` or `MPC_DEVICE=xl`: the XL. The XL panel is rotated the other way (its own touch injector) and its footer pages as a window of four keys between "<" and ">" (Key 61: five keys and ">", then "<" and five keys); the tool reads the six footer cells before every tap and needs no model of it.
5. Diagnostic `--photo` and `photo OUT` outputs go to an external scratch folder. Use the [photo workflow](../mpc-screen-photo/SKILL.md) for the current screen library.

## Test project
- The test project is `Sbtest`. The opener checks the label in all six visible "OPEN A RECENT PROJECT" slots and leaves the selector alone if its label is missing or ambiguous. `select-project-ref.png` (Key 61) and `select-project-ref-xl.png` (XL) next to the tool recognise the host's "Select Project" screen; `host-main-ref*.png` and `host-instruments-ref.png` the main and INSTRUMENTS screens.
- The host keeps a snapshot of the Q-Link map inside a project and the snapshot wins over the skin. After the parameter numbering or `Q-Links.json` changed, reset the project at install: `scripts/device-test-project.sh [--device k61|xl] reset <Q-Links.json>` (`check` only compares; `put <file.xpj>` writes a project as `Sbtest`). `Sbtest` is disposable. Dead Q-Link knobs or "PLUGIN PARAMETER <n>" on the XL's knob displays can indicate a stale snapshot. Compare the map before diagnosing the plugin.

## Test
`python3 .agents/skills/mpc-open-screen/test_mpc_screen.py`: offline (device profiles, navigation against a simulated device, frame decoder, composer). Run only on request before 1.0.

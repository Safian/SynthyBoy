---
name: update-images
description: Full update of the SynthyBoy hardware screen photos - build the developer package of the checkout, install it on the MPC XL or Key 61 and capture every catalogued screen into docs/screens with the catalog and numbered manual. Use for "update the images", "refresh the screenshots", and before a push when the freshness check reports stale photos.
---

# Update every screen photo

One command builds, installs and captures:

```sh
python3 scripts/update-images.py --device xl
```

- It runs `scripts/build-xl.sh` (or `build-k61.sh`) through the build slot with four jobs, installs the package, opens `Sbtest` on Play, then calls `mpc-screen.py capture` for every row of `scripts/screen-catalog.json` and ends with `scripts/screen_freshness.py`. `--no-build` captures with the package that is already installed; screen names after the options limit the run; `--list` prints the two groups.
- This occupies the device and runs a cross build: start it only when the user named the device or asked for the update. Docker has to be running. Do not hold the device lock yourself: each capture takes `DEVICE-LOCK` / `DEVICE-LOCK-XL` and fails while it exists.
- A photo is accepted only from the package built from the current checkout, so commit or finish UI edits first; after any further UI change the affected screens are stale again.

## Plain and prepared screens

- Plain screens are opened by the tool and need nobody.
- Prepared screens (`confirm_photo`, `list_open`, `page_top` or `status_is` in the catalog) show a state the tool does not navigate to: a detail page below a tab, a Sub or FX variant, an open drawer, an oscillator type with content loaded. The state is the `note` of the screen's entry in `docs/usermanual/controls/controls.json`. In a terminal the script prints that note, waits until the state is on the device, and the capture then shows the photo path and asks for the screen name.
- Without a terminal the prepared screens are skipped and listed, and the exit code is 1. An agent then does them one by one: reach the state with `mpc-screen.py open` and one `scripts/device-tap-route.sh` call for the taps (points taken from a photo, see the [open-screen skill](../mpc-open-screen/SKILL.md)), start the capture with `scripts/capture-gated.sh` (it needs the `pty-gate` tool on the PATH), read the raw frame and the numbered preview it names, and only then confirm:

```sh
scripts/capture-gated.sh start xl NAME DIR   # prints the photo paths and waits at the prompt
scripts/capture-gated.sh save NAME DIR       # or: reject NAME DIR
```

  New prepared rows are added with `scripts/screen-catalog-add.py --view VIEW --tabs TABS NAME=TITLE...`; the installed package names every catalog screen, so build and install after adding rows. Every catalog photo needs a manual entry with markers before any capture is saved: `scripts/control-markers-set.py SCREEN IMAGE X,Y...` writes them and marks the row pending. A series of states is one `scripts/capture-route.sh` call per screen (confirm the previous photo, tap the route, start the next gated capture).

  A frame that does not show the described state is rejected, never saved. A long press (Control Modulations) is `tap X Y --page VIEW --hold 900`. The Modulation Targets page of the Mod tab opens only from the source board, so it needs an empty matrix: reinstall the same package (`scripts/xl-install.sh`) to restart with the clean test project. Loading content adds a `content` folder to PLUGIN CONTENT, so photograph a browser level before tapping a row in it.

## After the run

- Look at the changed JPGs before committing; commit `docs/screens/`, `scripts/screen-catalog.json` and the manual pages together.
- Rules for a single capture, new manual references and the manual crops: the [photo workflow](../mpc-screen-photo/SKILL.md).

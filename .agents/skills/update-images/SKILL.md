---
name: update-images
description: Refresh requested SynthyBoy hardware photos and numbered manual pages on the MPC XL or Key 61.
---

# Refresh stale screen photos

For the installed developer package use `python3 scripts/update-images.py --device xl --no-build`. Use `--device k61` for the Key 61. The default selects only stale photos. Append explicit screen names to retake them even when current, or use `--all` for the whole catalog. Use `--plain-only` for unattended screens or `--list` to see both groups.

Omit `--no-build` only for an authorized build and install. This uses Docker and the [device build command](../../../docs/MPC.md#build) with four jobs by default. Each capture takes its own device lock. The script ends with `scripts/screen_freshness.py` and exits 1 on failed, skipped or stale screens. Follow the [photo workflow](../mpc-screen-photo/SKILL.md) for package verification, markers and crops.

## Plain and prepared screens

- Inspect the catalog without a device with `python3 scripts/update-images.py --catalog [--prepared] [SCREEN...]`. The pending marker describes photo freshness, independently of preparation.
- Plain screens are opened by the tool and need nobody.
- Prepared screens (`confirm_photo`, `list_open`, `page_top` or a `yes` value in `status_is`) need a visual check of their state: a detail page below a tab, a Sub or FX variant, an open drawer, an oscillator type with content loaded. The state is the `note` of the screen's entry in `docs/usermanual/controls/controls.json`. In a terminal the script prints that note, waits until the state is on the device, and the capture then shows the photo path and asks for the screen name.
- For the six Sample and Granular photos, choose `a` or run `mpc-screen.py --device xl capture osc_sample_slice --prepare --temp` (also `k61`). This changes Osc B in the open project. Use disposable Sbtest and a verified developer build. It loads `drum_loop_120bpm.wav` and opens the requested page. Set any remaining modes in the manual note, then capture without `--prepare`. Check the image before confirming.
- Without a terminal the prepared screens are skipped and listed, and the exit code is 1. An agent then does them one by one: reach the state with `mpc-screen.py open` and one `scripts/device-tap-route.sh` call for the taps (points taken from a photo, see the [open-screen skill](../mpc-open-screen/SKILL.md)), start the capture with `scripts/capture-gated.sh` (it needs the `pty-gate` tool on the PATH), read the raw frame and the numbered preview it names, and only then confirm:

```sh
scripts/capture-gated.sh start xl NAME DIR   # prints the photo paths and waits at the prompt
scripts/capture-gated.sh save NAME DIR       # or: reject NAME DIR
```

  New prepared rows are added with `scripts/screen-catalog-add.py --view VIEW --tabs TABS NAME=TITLE...`; the installed package names every catalog screen, so new rows need a matching package before verification. Every catalog photo needs a manual entry with markers before any capture is saved: `scripts/control-markers-set.py SCREEN IMAGE X,Y...` writes them and marks the row pending. A series of states is one `scripts/capture-route.sh` call per screen (confirm the previous photo, tap the route, start the next gated capture).

  A frame that does not show the described state is rejected, never saved. A long press (Control Modulations) is `tap X Y --page VIEW --hold 900`. The Modulation Targets page of the Mod tab opens only from the source board, so use an empty matrix. If reinstallation is authorized, `scripts/xl-install.sh` restarts with the clean test project. Loading content adds a `content` folder to PLUGIN CONTENT, so photograph a browser level before tapping a row in it.

## After the run

- Look at the changed JPGs before committing; commit `docs/screens/`, `scripts/screen-catalog.json` and the manual pages together.

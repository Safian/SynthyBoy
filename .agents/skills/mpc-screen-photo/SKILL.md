---
name: mpc-screen-photo
description: Capture an MPC screen as the current SynthyBoy reference. Use for screen photos and to close any visible UI change.
---

# Current MPC screen picture

Follow the [device navigation prerequisites](../mpc-open-screen/SKILL.md). Build and install the standard developer package from the current checkout so the device publishes screen status. Open the required detail page on the MPC before capturing it.

```sh
python3 .agents/skills/mpc-open-screen/mpc-screen.py --device xl capture Play
```

By default, the command confirms the view before and after the grab, checks the installed package against the checkout and saves the host and overlay together to the [screen collection](../../../docs/screens/). It updates the catalog and numbered manual together. The Sub and FX variants share their hardware view status, so the command shows a temporary picture path and asks for visual confirmation in the terminal before saving. For changed control positions, update the [numbered control data](../../../docs/usermanual/controls/controls.json) before capturing. Show the saved JPG in the reply.

For a new manual reference, register the screen in `scripts/screen-catalog.json` with `pending: true`, its `capture_view` and `page_top` (and `status_is`, a map of plugin status keys the capture requires, e.g. `{"lfo_edit": "yes"}` for the LFO page in EDIT mode), and set the matching image name, marker positions and capture state note in `controls.json`. A pending row remains a layout-only reference until a verified capture. It fails the freshness gate even after registration is committed. Variants sharing a status view use `confirm_photo: true`. A catalogued page-owned drawer also sets `list_open: true`; the capture checks the open drawer and its page before and after the frame. A drawer the host draws hides the plugin view: the capture then recognises the host SELECT drawer before and after the frame, and such a row must also set `confirm_photo: true`. Visually confirm the group or parameter level before saving. Prepare the state described in the manual, then run `mpc-screen.py --device xl capture SCREEN` by catalog name; inspect both the raw frame and numbered preview before confirming. Publication clears `pending` and generates the image and manual together.

## Manual images

A canonical **Play** capture saves the full photo and invokes the [Play screen preparator](../../../scripts/play_screen_preparator.py) through the control-reference renderer. The [manual cover](../../../docs/usermanual/README.md) and [Play page](../../../docs/usermanual/controls/play.md) use the same full photo. The preparator cuts the Oscillator, Envelope and LFO panels from that photo and draws the control numbers in the corners. The full photo and the three panels publish together. Temporary captures leave all four manual images alone.

When the layout changes, update the Play panel rectangles and numbered marker positions in [controls.json](../../../docs/usermanual/controls/controls.json). Coordinates use the complete MPC frame. Give each radio group one number and describe its choices together. Use one number for a switch and its dial when they form one control, such as Play Smooth, or for a graph and its handles, such as the Play envelope curve. Match each number to its heading in the manual and review the crops after capture. To rebuild the crops from the existing canonical photo, run `python3 scripts/build-control-reference.py`. Use `--check` to verify the generated reference.

A screen that needs its own manual images can register a preparator in [build-control-reference.py](../../../scripts/build-control-reference.py). Return the derived images from the same verified photo before publication. Screens that use the standard numbered plate can keep that workflow.

An oscillator or Noise capture can use the host frame when diagnostics confirm the waveform is baked into the host buffers. Catalogued native detail pages can use a transparent overlay grab when the host background sentinel is visible before and after the grab.

Add `--temp` for older packages, interrupted states and comparisons. This writes to an external scratch directory and leaves the reference photos and capture records untouched.

Before closing a UI change, run `python3 scripts/screen_freshness.py --base BASE`, where `BASE` is the commit before the work. It lists the screens whose photo is stale. A stale photo is a report, not a gate: `scripts/check-merged.sh` prints it and goes on. A capture from a different UI revision stays in scratch and does not satisfy the check.

## Photos during normal work

- A screen that was photographed to show it or to check it is saved right then with `mpc-screen.py capture SCREEN` (the installed package must match the checkout); that sets the screen's photo state to fresh. Never run the whole list for it.
- A change reaching many screens does not renew them all at once. Each screen is renewed when it is next photographed anyway, or in an idle round.
- Idle round: when the user has not answered for about five minutes, no other session holds a device lock (`DEVICE-LOCK` in the tools folder) and an MPC is free, run `python3 scripts/update-images.py --device xl --no-build --plain-only` on the stale screens (prepared screens only when a path is recorded for them).
- Before a release the full list is run on the XL by script with no gate (`scripts/update-images.py --device xl`); the photos in `docs/screens` may then mix Key 61 and XL.
- Every saved photo carries a stamp in its bottom right corner: the product version (`mpc-package/version.xml`) and the source revision of the package on the device (`stamp_version` in `scripts/screen_images.py`). The manual plates are cut from the stamped photo.

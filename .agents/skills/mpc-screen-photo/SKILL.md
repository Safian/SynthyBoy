---
name: mpc-screen-photo
description: Capture an MPC screen as the current SynthyBoy reference. Use only for requested screen photos.
---

# Current MPC screen picture

Follow the [device navigation prerequisites](../mpc-open-screen/SKILL.md). Use an installed developer package that publishes screen status. Build and install only on explicit request. Open the required detail page on the MPC before capturing it.

```sh
python3 .agents/skills/mpc-open-screen/mpc-screen.py --device xl capture Play
```

The command checks the view before and after the grab and publishes the composite [photo](../../../docs/screens/), catalog and numbered manual together. Update [control positions](../../../docs/usermanual/controls/controls.json) first. Show the saved JPG in the reply.

Check package provenance. If verification fails, `scripts/screen_capture.py` warns and records the checkout revision instead. That stamp does not prove which build the device ran. Use `--temp` for mismatched packages, comparisons and interrupted states. It writes outside the repository without changing references.

After a UI change, a byte-identical JPEG needs a different verified package and a new receipt. If the previous capture was unverified, the new receipt must also contain the raw frame digest. Checkout-only fallback captures stay stale.

For a new manual reference, register the screen in `scripts/screen-catalog.json` with `pending: true`, its `capture_view` and `page_top` (and `status_is`, a map of plugin status keys the capture requires, e.g. `{"lfo_edit": "yes"}` for the LFO page in EDIT mode), and set the matching image name, marker positions and capture state note in `controls.json`. A pending row remains a layout-only reference until a verified capture. It fails the freshness gate even after registration is committed. Variants sharing a status view use `confirm_photo: true`. A catalogued page-owned drawer also sets `list_open: true`; the capture checks the open drawer and its page before and after the frame. A drawer the host draws hides the plugin view: the capture then recognises the host SELECT drawer before and after the frame, and such a row must also set `confirm_photo: true`. Visually confirm the group or parameter level before saving. Prepare the state described in the manual, then run `mpc-screen.py --device xl capture SCREEN` by catalog name; inspect both the raw frame and numbered preview before confirming. Publication clears `pending` and generates the image and manual together.

## Storage

Keep one current full-screen JPEG per catalog name in [docs/screens](../../../docs/screens/). Keep any fixed historical references intact. The [catalog](../../../scripts/screen-catalog.json) owns names and provenance. Renderers and documentation share the same path. Update producers and consumers together when a path changes. Keep comparisons, alternate states and rejected frames outside the repository.

Component artwork belongs in `components/native/<name>/img/`. Runtime backgrounds, icons, fonts and filmstrips remain in their asset trees. The numbered manual illustrations below are derived from the verified photos.

## Manual images

A canonical **Play** capture saves the full photo and invokes the [Play screen preparator](../../../scripts/play_screen_preparator.py) through the control-reference renderer. The [manual cover](../../../docs/usermanual/README.md) and [Play page](../../../docs/usermanual/controls/play.md) use the same full photo. The preparator cuts the Oscillator, Envelope and LFO panels from that photo and draws the control numbers in the corners. The full photo and the three panels publish together. Temporary captures leave all four manual images alone.

When the layout changes, update the Play panel rectangles and numbered marker positions in [controls.json](../../../docs/usermanual/controls/controls.json). Coordinates use the complete MPC frame. Give each radio group one number and describe its choices together. Use one number for a switch and its dial when they form one control, such as Play Smooth, or for a graph and its handles, such as the Play envelope curve. Match each number to its heading in the manual and review the crops after capture. To rebuild the crops from the existing canonical photo, run `python3 scripts/build-control-reference.py`. Use `--check` to verify the generated reference.

A screen that needs its own manual images can register a preparator in [build-control-reference.py](../../../scripts/build-control-reference.py). Return the derived images from the same verified photo before publication. Screens that use the standard numbered plate can keep that workflow.

An oscillator or Noise capture can use the host frame when diagnostics confirm the waveform is baked into the host buffers. Catalogued native detail pages can use a transparent overlay grab when the host background sentinel is visible before and after the grab.


The installed package is checked against the full build inputs. Manual photos use page-specific inputs, including the active archive. Macro card sizes and recognised page-local parameter text affect their own tabs. Unknown shared changes require new photos. After a scope rule change, run `python3 scripts/screen_freshness.py --restamp` to migrate verified clean captures with matching original package inputs and identical page inputs. This retains the image, receipt and source.

For a freshness report run `python3 scripts/screen_freshness.py --base BASE` with the commit before the change. Stale or pending rows fail that command. `scripts/check-merged.sh` reports them and continues.

## Photos during normal work

- Refresh only the requested screens using the matching package. For a full [image refresh](../update-images/SKILL.md) follow the [build policy](../../../AGENTS.md#build-and-check).
- Every saved photo carries a stamp in its bottom right corner: the product version (`mpc-package/version.xml`) and the recorded source revision (`stamp_version` in `scripts/screen_images.py`). The manual plates are cut from the stamped photo.

---
name: mpc-screen-photo
description: Take or refresh the current SynthyBoy screen picture from a real Akai MPC (docs/screens). Use for photo and screenshot requests and after a screen change, to refresh its current image.
---

# Current MPC screen picture

Prerequisites: those of the `mpc-open-screen` skill (device access, device tools, test project).

1. Open the requested screen on the target device with `mpc-open-screen` (`python3 .agents/skills/mpc-open-screen/mpc-screen.py [--device xl] open "<tab name>" --photo <temporary path>`). It confirms the screen from the plugin status file and photographs the full display: the host picture with the visible plugin overlay and the native controls. No other capture script exists. After a fix, check that the fixed package is the one running; wait for the screen change to finish.
2. Look at the picture. It must show the requested screen in its actual state, including any display fault. When a capture fails keep the current JPG.
3. Take the screen name from `scripts/screen-catalog.json`. From the repository root call `save_screen(image, screen_path(name))` of `scripts/screen_images.py` to overwrite `docs/screens/<name>.jpg`, the one place of the current picture. Keep intermediate frames in memory. `<name>_old.jpg` files are fixed historical references.
4. Update the source note of the catalogue entry (the device and the identified build) in `scripts/screen-catalog.json`, then edit `docs/ui-components/native-katalogus.html` directly (no generator). Show the saved JPG in the reply.
5. Run `python3 scripts/build-control-reference.py` after saving the current photo. It creates the numbered manual image and updates the linked control reference. Control order and positions live in `docs/usermanual/controls/controls.json`. Edit the entries when the controls or their positions change.

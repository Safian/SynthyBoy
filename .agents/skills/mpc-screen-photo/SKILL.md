---
name: mpc-screen-photo
description: Capture an MPC screen as the current SynthyBoy reference. Use for screen photos and to close any visible UI change.
---

# Current MPC screen picture

Follow the [device navigation prerequisites](../mpc-open-screen/SKILL.md). Build and install the standard developer package from the current checkout so the device publishes screen status. Open the required detail page on the MPC before capturing it.

```sh
python3 .agents/skills/mpc-open-screen/mpc-screen.py --device xl capture Play
```

By default, the command confirms the view before and after the grab, checks the installed package against the checkout and saves the host and overlay together to the [screen collection](../../../docs/screens/). It updates the catalog, gallery and numbered manual together. The Sub and FX variants share their hardware view status, so the command shows a temporary picture path and asks for visual confirmation in the terminal before saving. For changed control positions, update the [numbered control data](../../../docs/usermanual/controls/controls.json) before capturing. Show the saved JPG in the reply.

Add `--temp` for older packages, interrupted states and comparisons. This writes to an external scratch directory and leaves the reference photos and capture records untouched.

Before closing a UI change, run `python3 scripts/screen_freshness.py --base BASE`, where `BASE` is the commit before the work. Capture every screen the check reports and include the photos and their catalog records with the UI changes. The integration check, CI and release candidate run the same check. A capture from a different UI revision stays in scratch and does not satisfy this check.

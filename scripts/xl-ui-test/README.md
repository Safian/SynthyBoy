# MPC hardware UI tests

The runner checks an installed SynthyBoy editor against the matching MPC skin. The default MPC XL selection covers the editor views outside the dedicated Osc Noise shard. The default Key 61 selection exercises Osc Noise. Use `--all-views` to run the same shared cases across the full editor on either model, `--view` to select one or more views, or `--case-id` to select a case listed in the test plan.

## Plan a run without hardware

Install the Python dependencies from [Build and test](../../CONTRIBUTING.md#build-and-test). From the repository root, run:

```sh
python3 scripts/xl-ui-test/run.py --device xl --suite full --dry-run \
  --tui skin/TUI.json --out build/ui-plan-xl
```

Use `--device key61 --all-views` and a separate output directory for a Key 61 plan covering the full editor. Read `plan.json` for the configured cases, skipped optional cases and skin-validation errors. The test plan is generated offline.

## Set up your MPC

1. Configure SSH key access to your device and set its address through [the device environment](../../.agents/skills/akai-mpc-ssh-deploy/SKILL.md), or pass `--host user@hostname` to the runner. The telemetry monitor accepts either `--device` or `--host`.
2. Use an installed [developer package](../../docs/MPC.md#build) matching the target. Supply its exact `Plugin Skins/TUI.json` and imported definitions. Quick checks need overlay status and a captured host frame.
3. Install Tesseract on the computer running the tests. Build the [device helpers](../../tools/mpc-device/README.md#build) and copy the matching binaries to the MPC. The runner looks in `/tmp` by default, or in the directory supplied with `--tool-dir`.

| MPC | Local binaries from the helper build | Names on the MPC |
|---|---|---|
| XL | `xtouch-arm64`, `arm64/drmgrab`, `pgrab-arm64` | `xtouch`, `drmgrab`, `pgrab` |
| Key 61 | `mtouch`, `drmgrab`, `pgrab-arm32` | `mtouch`, `drmgrab`, `pgrab` |

For example, after building the XL helpers into the directory named by `MPC_TOOLS`:

```sh
host=$(bash scripts/device-env.sh xl) || exit 2
send_helper() {
  ssh "$host" "cat > /tmp/$2 && chmod 700 /tmp/$2" < "$MPC_TOOLS/$1"
}
send_helper xtouch-arm64 xtouch
send_helper arm64/drmgrab drmgrab
send_helper pgrab-arm64 pgrab
```

For Key 61 use `k61` instead of `xl` and the matching filenames above. Only `--capture-overlay` requires the plane grabber. On a resting oscillator the host frame already contains the graph. When the same resting view is confirmed before and after the grab, the runner records `baked_oscillator` and saves the host frame as the composite without a separate alpha image. If the default framebuffer is empty, the runner tries the other card (0 or 1). Use `--drm-card N` to pin one.

## Run and report

Open SynthyBoy in a disposable test project. The runner operates the live controls while it checks and restores their state. Start with `quick` and a fresh output directory:

```sh
python3 scripts/xl-ui-test/run.py --device xl --suite quick \
  --tui /path/to/packaged/TUI.json --out build/ui-run-xl
```

For Note and Velocity, the first capture must show all six numeric fields. Noise also needs its left header title, since the power button may appear before the title. These contrast checks detect a blank region without validating text.

For ENV, LFO and Filter on either device, `quick` checks the lower row of native dials in the first primary capture alongside OCR. It uses the packaged TUI positions and checks contrast in each inner quadrant, including dimmed dials. The Filter check infers the layout from the visible dials and titles. A Comb layout missing both its last dial and title can resemble a standard layout.

A missing dial fails the case even if it appears in the follow-up capture. Compare `quick.<view>.png` with `failed.<view>.png` and their `native_row` events in `events.jsonl`. Each event records contrast by horizontal position, missing rectangles and elapsed time from the navigation request through primary image retrieval. This includes host confirmation and transfer time. The captures do not establish exact pixel onset or first-touch response.

Use `full --dry-run` to see which cases require a parameter snapshot. Developer builds answer the parameter dump request (`docs/ui-components/LOGGING.md`, "Diagnostic channels"); a release build does not, and the runner then reports parameter-dependent cases as `NOT_RUN`. It checks probe availability before exercising any of those cases.

The optional physical Q-Link case needs an XL operator at the terminal with `SB_XL_OPERATOR=1`. The optional XL save/reload case needs `--source-project` and `--fixture-project`, the distinct base names of two matching projects in the MPC's Projects folder. The fixture must open in Main mode with exactly one SynthyBoy instance on the Acid Saw Reso preset and otherwise match the source project. The test saves a new copy and verifies the original projects by checksum.

`results.json` records each case result and `coverage.json` lists the controls that the run verified. Exit status 1 reports a failure or unavailable case. Status 2 reports incomplete control coverage after the default full catalog. With `--case-id` or `--cases`, exit status reflects the selected flows. See the [contribution guide](../../CONTRIBUTING.md) to report your result. Attach the relevant case ID, result and a screenshot of the failing view.

Community testers can also follow the [user manual](../../docs/usermanual/README.md) to check installation and controls directly on the MPC, then report the model, firmware, SynthyBoy version and steps to reproduce.

The runner checks the MPC process identity before navigating. Restart the suite after a new installation. Live runs take the [shared device lock](../../.agents/skills/mpc-open-screen/SKILL.md#rules). Pass `--no-lock` only when your batch already holds the correct lock.

A case uses the same upright 1280 × 800 coordinates on both devices. Prefer a named packaged `control` for gestures in the editor, and use coordinates from a verified target frame for modal controls. Tap steps can specify `hold` in milliseconds (100–3000). Follow a gesture with an `expect` for a changed status, parameter, OCR result or overlay region so the next step can start as soon as the result is visible. An `ocr_absent` check also needs positive OCR or status evidence. Gestures without a following observation retain a short settling delay.

The route detail and delete-cancel cases need a populated Mod route. Slot creation needs an empty first slot. FX slot switching needs two visible tiles. A mismatched starting state is recorded as `NOT_RUN` before editing.

The [Osc Setup and source flows](cases_osc_workflows.json) use a default Osc A and an Osc B with a factory sample selected. The [Macros flows](cases_macro_workflows.json) use the default Macro 1 name and two empty starting matrix slots. The [LFO text flow](cases_lfo_text_workflow.json) checks Save As modality and cancellation without writing a shape. Use `--all-views` and repeat `--cases` with these catalogs to batch the fixture-dependent flows on either device. Run a specific flow with `--case-id`.

Run the [display probe](display_flow.py) on a disposable project with a playable patch. Supply the device's `seqnote` binary with `--note-tool`. The probe holds a virtual MIDI chord on Play, Osc A, Filter 1 and LFO 1. It records primary and composed frames, overlay alpha, held notes and plugin output peaks. The peak covers the VST output. Audible dropouts and the analog signal require their own measurement.

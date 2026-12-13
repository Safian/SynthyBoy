# MPC hardware UI tests

The runner checks an installed SynthyBoy editor against the matching MPC skin. The default MPC XL selection covers the editor views outside the dedicated Osc Noise shard. The default Key 61 selection exercises Osc Noise. Use `--view` to select a specific view and `--case-id` to select a case listed in the test plan.

## Plan a run without hardware

Install the Python dependencies from [Build and test](../../CONTRIBUTING.md#build-and-test). From the repository root, run:

```sh
python3 scripts/xl-ui-test/run.py --device xl --suite full --dry-run \
  --tui skin/TUI.json --out build/ui-plan-xl
```

Use `--device key61` and a separate output directory for the Key 61 plan. Read `plan.json` for the configured cases, skipped optional cases and skin-validation errors. The test plan is generated offline.

## Set up your MPC

1. Configure SSH key access to your device and set its address through [the device environment](../../.agents/skills/akai-mpc-ssh-deploy/SKILL.md), or pass `--host user@hostname` to the runner.
2. Build and install a [developer package](../../docs/MPC.md#build) for your MPC architecture. Use the exact `Plugin Skins/TUI.json` and imported definition files from that package. Quick checks use the overlay status and a captured host frame.
3. Install Tesseract on the computer running the tests. Build the [device helpers](../../tools/mpc-device/README.md#build) and copy the matching binaries to the MPC. The runner looks in `/tmp` by default, or in the directory supplied with `--tool-dir`.

| MPC | Local binaries from the helper build | Names on the MPC |
|---|---|---|
| XL | `xtouch-arm64`, `arm64/drmgrab`, `pgrab-arm64` | `xtouch`, `drmgrab`, `pgrab` |
| Key 61 | `mtouch`, `drmgrab`, `pgrab-arm32` | `mtouch`, `drmgrab`, `pgrab` |

For example, after building the XL helpers into the directory named by `MPC_TOOLS`:

```sh
host=$(bash scripts/device-env.sh MPC_XL_HOST)
send_helper() {
  ssh "$host" "cat > /tmp/$2 && chmod 700 /tmp/$2" < "$MPC_TOOLS/$1"
}
send_helper xtouch-arm64 xtouch
send_helper arm64/drmgrab drmgrab
send_helper pgrab-arm64 pgrab
```

For Key 61, use `MPC_K61_HOST` and the Key 61 filenames from the table. The plane grabber is used by `--capture-overlay`. If the device presents its display on a different DRM card after a reboot, pass `--drm-card N` for the active card.

## Run and report

Open SynthyBoy in a disposable test project. The runner operates the live controls while it checks and restores their state. Start with `quick` and a fresh output directory:

```sh
python3 scripts/xl-ui-test/run.py --device xl --suite quick \
  --tui /path/to/packaged/TUI.json --out build/ui-run-xl
```

Use `full --dry-run` to see which cases require a parameter snapshot. Current SynthyBoy builds expose the overlay status for `quick` runs. The runner reports parameter-dependent cases as `NOT_RUN` when the installed build lacks the required diagnostic probe. It checks probe availability before exercising any of those cases.

The optional physical Q-Link case needs an XL operator at the terminal with `SB_XL_OPERATOR=1`. The optional XL save/reload case needs `--source-project` and `--fixture-project`, the distinct base names of two matching projects in the MPC's Projects folder. The fixture must open in Main mode with exactly one SynthyBoy instance on the Acid Saw Reso preset and otherwise match the source project. The test saves a new copy and verifies the original projects by checksum.

`results.json` records each case result and `coverage.json` lists the controls that the run verified. Exit status 1 reports a failure or unavailable case. Status 2 reports incomplete control coverage after the full suite. See the [contribution guide](../../CONTRIBUTING.md) to report your result. Attach the relevant case ID, result and a screenshot of the failing view.

Community testers can also follow the [user manual](../../docs/usermanual/README.md) to check installation and controls directly on the MPC, then report the model, firmware, SynthyBoy version and steps to reproduce.

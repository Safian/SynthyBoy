# Condensed Context & Task — SynthyBoy (MOD + Mixer, Native MPC)

## 1. Core Principles & Workflow
* **Cleanroom & Native First:** Use only native MPC host JSON/components and SynthyBoy palette/tokens (no external DSP/Vital/Serum code inspection, manual PIL lookalikes, or conflicts with Q-yellow). Custom EGL/GPU drawing is allowed **only** for true live modulation visualization (MOD) or justified custom graphs (filter/spectrum/waveform/editors); normal **Mixer** must remain strictly **host-only** (no custom overlay/EGL/markers/static furniture).
* **Hit Targets & State Truth:** Minimum **56 px** touch targets, independent parameter/state truth, and `ShowOverlay` / `MenuOverlay` treated as host-native popups.
* **Git, Worktrees & Checks:**
  * Merge `origin/develop` (`c7273403...`) into existing own worktrees (`Mixer`: `.../agy-gemini-worker-5d82d10bb1`, `Mod`: `.../agy-gemini-worker-a3cdc29394`) while preserving all local work.
  * Screenshots strictly flat in `docs/screens/` (`<screen>.jpg`, optional `<screen>_old.jpg`) via `scripts/screen_images.py` (`screen_path()` / `save_screen()`); comparisons/state sheets only in external TEMP outside the project.
  * **Defer XL hardware deploy/tests** to a single combined XL run after coordinator review. No full test suite; run only targeted checks for affected changes.

## 2. MOD Track (Finish In-Progress Native Scope)
* **Goal:** Complete native translation of the old Mod design plus full native **QuickAdd / SourceBoard** wiring; keep only live modulation on our layer.
* **Components & Views:**
  * Reusable native `ModRow`, centered column headers (`SOURCE`, `TARGET`, `AMOUNT`, `POLARITY`, `STATE`), `EDIT` icon/label replacing `MORE`, bipolar amount slider with static scale ticks (`-100..+100%`, stronger `0` center).
  * Full native **EDIT detail** view (AUX, SHAPE, TIME, Back/Delete confirmation, `ShowOverlay` pickers, zero custom overlay).
  * Full native **QuickAdd / SourceBoard** (grouped sources, dynamic availability, target/add flow).
* **Live Modulation Dot (Research / Deferred):** Replicating the old live dot requires a separate native read-only readout bridge; native filmstrip/animation research is deferred **until after** native + essential GPU work is finished.
* **ABI:** Coordinate with `origin/develop` (`Mixer` `23b4baea`: `856` ActiveTab, `857..866` SoloVisual, `867..876` MuteVisual) using `877+` and agreed ranges.

## 3. Mixer Track (Components, S/M Semantics, Bottom Bar)
* **Host-Only Mixer:** Zero custom drawing on normal Mixer (disable `mixer_ui.h` overlay/furniture drawing for normal Mixer while keeping Q-routing logic and PEEK views handled properly).
* **S/M & Components:**
  * Replace header toggle switch with **S** and **M** buttons (`>=56 px`) supporting distinct states: *neutral*, *explicit Solo*, *explicit Mute*, and *implicit Muted-by-Other-Solo* (separate from stored `mute` and `source.on`, routing-aware; no fake Solo on MASTER).
  * Build/integrate reusable `SoloMutePair` (`components/native/solo_mute/solo_mute.py`, catalog `approved: false`), `calibratedFader` (value below fader, scale/unity), `MeterBlock` (separate level/dBFS + peak-hold; clip only if backed by real calibrated readout), `MixerStripHeader`, and **bottom 6-button native `TabBar`** (`MIXER`, `FLT1`, `FLT2`, `MAINFX`, `BUS1`, `BUS2` at bottom of content above host footer with real view switching).
  * Reuse compact native **PAN** and unipolar **LEVEL** (B1/B2) via `pan.py` and `level.py`.
* **Manual Baseline:** Primary reference is **MPC Live III / MPC XL User Guide v3.10.1** (plus v3.10 / v3.10.1 release notes).

## 4. Immediate Execution Focus
* Finish in-progress native MOD and Mixer controls/bindings, merge `origin/develop` preserving local work, run **one targeted check** on the changed panel bindings, record any remaining items (native live-dot research, combined XL hardware run, unverified semantics) in TODO, and commit clean changes for integration into `develop`.

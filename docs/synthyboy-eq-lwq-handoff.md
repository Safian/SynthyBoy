# SynthyBoyEQ: LWQ Dynamic EQ research handoff

Purpose: hand the completed research to a Claude Code session so it does not repeat the analysis.
Scope of this note: decisions and findings only. No code is included here.

## 1. Context

- SynthyBoyEQ is a separate plugin and a separate project (stated in the research handoff; no
  SynthyBoyEQ code or project exists in this repo, so it is not verified here).
- The built-in MPC FX EQ should reuse the same DSP and graph modules as the plugin.
- The next SynthyBoy project item is the multiwave synth.
- Source package: LWQ Dynamic EQ 0.9.7 (Akai MPC external plugin, Linux ARM).
  - Zip: 61 files, about 3.3 MB, no C++ source, two stripped ELF binaries (arm32, arm64).
  - Installed on the MPC via `VST2 Plugins/<folder>`; requires MPC OS 3.10.1+ and
    "Enable Enhancements" + "External Plugin Support".
  - License: personal use only. Do not copy binaries, PNGs, or TUI.json into our code.

## 2. What the LWQ package shows

- Graph is painted directly into screen memory (framebuffer). The README says the MPC plugin
  system has no drawing interface.
- Binary strings: `/dev/dri/card%d`, `/proc/self/maps`, `ioctl`, `mmap`, `pthread_create`,
  `lwscreen::DrmDevice`.
- OpenGL, Vulkan, GLSL, and GPU-accelerated drawing: not confirmed.
- Touch: native XYPad. Eight band pairs (params 99..114) plus a touch overlay pair (272, 273).
  Graph size in TUI definition: 1248 x 340 px.
- DSP per developer docs: 8 bands; matched analog prototype filters; frequency-selective
  detector; threshold -72..0 dB; attack 3 ms single pole; release 280 ms two-stage; 1 dB/dB
  dynamic gain up to Range; soft knee; I/O spectrum analyzer; graph max 30 FPS; latency 0.
- Developer claims (not independently verified): 0 latency, 849 measured reference curves.
- Fallback behavior described by developer: detects own page visibility, popup occlusion,
  orientation; falls back to static graph if framebuffer unavailable; separate threads;
  logs draw/copy times; auto-retries.

## 3. Official MPC SDK facts (from external sources, partially verified)

- inMusic MPC Plugin SDK (released with MPC OS 3.10.1, 2026-11-12), MIT license.
- Plugins are Linux shared libraries following VST 2.4 binary interface, running in-process.
  README: "there are no plugin windows, so the UI is data."
- UI is declarative JSON skins: knobs, sliders, buttons, images, envelope displays, XY pads.
- No documented custom drawing, canvas, or OpenGL API found.
- Known issues (SDK GitHub):
  - #31: a Plotter widget bound to fast-changing params shows an empty grid on device;
    XYPad works fine.
  - #29: a TrackAndThumb slider blanks the whole plugin UI.
  - #22 (open): no documented periodic UI callback or timer; unclear whether worker threads
    may call audioMasterAutomate; no documented shutdown order before effClose.
  - #35: some developers render full-screen interfaces independently; host navigation is
    reported as inconsistent.
- Third-party plugins are not tested or supported by inMusic. A bug can freeze or restart MPC.
- Hardware: first-gen MPC Live/X uses RK3288 (Cortex-A17 quad, Mali-T76x, OpenGL ES 3.0).
  MPC main app takes over the framebuffer; reportedly JUCE-based.
- The LWQ folder contains arm32 and arm64 builds because the SDK targets both.

## 4. Decision: rendering and presentation

- Two separate problems: rendering (producing pixels) and presentation (getting them to screen).
  The "GPU layer" option only changes rendering. It does not fix presentation.
- Presentation is unofficial in both LWQ and any GPU approach. No official path found.
- Chosen direction:
  - Base layer: native only (knobs, buttons, menus, Q-Links, 8 XYPads, static or
    filmstrip curve, text GR readouts). Works on every supported MPC without overlay.
  - Live layer: optional `PresentationBackend` (OverlayBackend, feature-flagged, OS-version
    whitelist, auto-disable on error) or NullBackend (static only).
  - Software rasterizer into own buffer; 30 FPS cap; dirty-rect; frame budget watchdog.
- No GPU for this size (1248 x 340 at 30 FPS). Re-evaluate only if a measurement shows CPU
  raster exceeds budget on the weakest supported device.

## 5. Decision: startup latency and preload

- Likely cause of visible delay on load: first-frame setup (layout, asset load, first
  render), not the drawing itself. Verify by measurement before changing code.
- Planned fix: show a pre-rendered static curve immediately, start the live layer in the
  background. The first live frame must match the static state to avoid a visible jump.

## 6. Shared components for future plugins

Proposed minimal interface (for compressor, limiter, scope, spectrum analyzer):

- SnapshotBuffer / SampleRing: lock-free audio-to-UI data path (triple buffer or SPSC ring).
  No allocation or host callbacks on the audio thread.
- NativeGraphTouchAdapter: binds XYPad param pairs to domain coordinates; hit-tests band index.
- GraphRenderLayer + Canvas: software raster, render thread, FPS cap, stop() joins before
  effClose returns.
- PresentationBackend: probe(), isOurPageVisible(), present(canvas, dirty). Implementations:
  NullBackend (always available), OverlayBackend (experimental).

Rules:
- Audio thread never calls host callbacks (see SDK issue #22).
- Render thread: budget per frame; halve FPS on repeated overrun; disable backend for the session
  after repeated errors; log to a file.
- Shutdown: deterministic stop + join with a timeout before effClose.

## 7. What not to take from LWQ

- Binaries, PNGs, TUI.json, any disassembly-derived implementation details.
- Developer marketing claims (0 latency, 849 curves) without our own measurements.
- Direct framebuffer address discovery via /proc/self/maps as a required path.

## 8. Open items and blockers

- The research session had no MPC hardware. The LWQ ARM binaries cannot run on macOS or in
  that sandbox, so nothing in sections 2–5 is measured. Real measurements need a device with
  MPC OS 3.10.1+. The owner's MPC XL (aarch64) is the assigned device for this line of work
  (see project memory `xl-is-my-device`); the Key 61 is used by other sessions. Hardware use
  (install, screen capture, timing runs) needs the owner's go-ahead for that run.
- Unverified: internal LWQ implementation, exact DSP filter topology, whether overlay writes
  are visible in MPC Remote Screen, whether params can be marked non-automatable in the SDK.
- Measurement protocol when hardware is available:
  1. Cold start: time from opening plugin page to first visible curve (60 fps video).
  2. Warm start: same, after close and reopen.
  3. Parameter change to curve update latency.
  4. Run each 3 to 5 times; keep screenshots during the run.
  5. Run the same test on our build on the same device.
- SDK issues to monitor: #22, #29, #31, #35.

## 9. Pointers

- Research report: task id `wf-90b8cd1d-97fa-8e98-b4ea-2edca29556fd` (readable in this chat).
- SDK repo: github.com/inmusic-software/mpc-plugin-builder-sdk
- MPC Remote Screen: github.com/inmusic-software/mpc-remote-screen
- Community fork (historical notes, partly outdated after 3.10.1): github.com/open-mpc/mpc-vst-plugins

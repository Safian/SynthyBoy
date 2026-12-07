# MPC display path

## Native control arrival (Key 61)

- The host instantiates the TUI and renders the skin assets; the plugin publishes layout selectors, parameter values, dynamic labels and gestures. The host's own texture and font caching cannot be seen from the TUI.
- The skin references one canvas for eleven screens and shares identical pan/level filmstrips between their users: 625 against 611 referenced PNG names, 604 distinct contents in both, with the same TUI fields and byte identical Q-Link files; the RGBA allocation estimate drops by 43.30 MiB (m-131).
- The overlay GPU helper compiles and links five shared programs once, reuses cached layer targets of the same size, and uploads the SDF font atlas at context creation: none of it happens during native control construction.
- One idle native UI poll costs 3.8 us before and 1.3 us after the change (m-132); that is the cost of the poll alone, not of audio, frame presentation or project loading.
- Arrival times are an upper bound (first sample of a three-frame match on a settled reference); identical artwork across a transition cannot show when a widget was instantiated, and transparent input surfaces have no paint time. Raw captures and per-control tables: `.hw-local/mpc-perf/key61-control-audit-wpt592/`.

## Facts (XL)

- The host commits frames from **one thread** (its main thread), with atomic commits:
  frame commits (flags 0x1 PAGE_FLIP_EVENT, user data set, 15-23 property items) and cursor
  commits (0x200 NONBLOCK). A real frame commit takes a median 13-16 ms (it waits for vsync).
  `measured: tools/xl-commit-shim, .hw-local/mpc-perf/xl-commit-shim/`
- **The host presents only on UI events:** 0 frame commits per second when idle; a tab tap
  gives a burst of about 5 commits within 0.4 s. Anything that animates on its own cannot rely
  on host frames. `measured: stage3-live-2026-11-21.log`
- **Merging our plane into the host's commit works:** 45 merged commits, all ret 0, no extra
  frame time (median 14.7-15.0 ms vs 15-16 ms). `measured: same log`
- **Our overlay helper already owns plane 46 (XL) / 38 (Key 61)** via SETPLANE. Two writers on
  one plane fight: the test picture showed only on some pages. One plane needs one writer.
- **A plane is above the host's primary plane:** merging into the host commit gives the host's
  timing (page change and our layer change in the same frame), NOT host z-order (host popups
  still cannot cover a plane above them).
- **Drawing:** two persistent layer textures, per-cell damage, live ops drawn every picture
  (protocol 8); all live ops of a page must be one contiguous pass after the static cells
  (`shell-mpc/overlay/gpu/cell_plan.h`).

## Plane stacking facts (measured read-only, plugin page open)

- Primary plane FB format is **XR24 (no alpha)** on both devices: XL plane 34 (JUCE message thread allocates, 800x1280, pitch 3200), Key 61 plane 33. Source: `/sys/kernel/debug/dri/0/state` and `drmprobe info`.
- The host writes alpha byte **255 in every pixel** of its primary buffer (drmgrab dump of both devices, 1,024,000 of 1,024,000 pixels). With XR24 the plane scans out opaque in any case, so a hole in the host's skin background cannot be transparent.
- XL (RK3588 VOP2): planes have `zpos` (range, mutable; primary 0, cursor plane 40 = 1), `alpha` (65535) and `pixel blend mode` (value 0) properties. Key 61 (RK3288 VOP): planes 33/35/38/40 have NO zpos, alpha or blend property; order is fixed (primary 33 lowest, our plane 38 above it).
- Consequence: an under-plane design needs the primary to be non-opaque (the shim would have to re-wrap the host buffer as AR24, which only works if the host writes alpha 0 in the holes; it writes 255 today) and, on the Key 61, is impossible because the primary cannot be moved above our plane. Open: whether XL accepts the AR24 re-wrap (`ADDFB2` on the same GEM handle) and what the blend mode value 0 means in the enum list.

## Host filmstrip cache (XL, read-only)

- The MPC process does NOT map `/var/tmp/filmstrips` (0 mappings in `/proc/<pid>/maps`, no open fd): the decoded images are read into heap; the files are a cache from an EARLIER run. Writing into the files cannot change what the host draws: hypothesis rejected.
- 838 files `temp_<hex>.img` on tmpfs (`/var/tmp` -> `/var/volatile/tmp`, 8 GB), mode 0644 root:root. Raw pixels, no header: the size equals w*h*4. 85 files are exactly 3,215,360 B = 1280x628x4 (a full tab page), 90 are 2,419,200 B, 52 are 576,000 B.
- The stock skins carry full-page backgrounds as plain PNGs: of the 211 PNGs over 60 kB under `/usr/share/Akai`, 62 are 1280x629 and 8 are 1280x630 (the stock synth skins, `Plugin Skins`), a few 1280x628 (MPC60, SP1200, MPC3000 skins, Program Edit). So the host accepts full-page images and a decoded full page costs 3.2 MB in the cache.

## Host redraw rate of native widgets (XL, measured shim stage 1 + DRM poll)

- Page with 32 native Meters bound to plugin parameters (self-test 25 steps/s): the host commits **a fixed 20 frames/s** (199 commits in 10 s, 1199 in 60 s, gaps 50.0 ms median, 44.7..55.2), each commit flags 0x1 with 23 items. With the plugin page hidden: 0 commits. So the host redraws a visible page at 20 fps only while something on it changes, nothing when idle.
- About 80 % of the 25/s steps are visible (201 distinct states in 10 s; 41 gaps of 80 ms and 9 of 90 ms); one torn frame (a bar half-updated, the host's software render read mid-draw) was seen.
- Decision: level and gain-reduction meters may use host Meters (20 fps is enough, correct popup z-order); moving playhead dots and drawn curves stay on our plane (30 fps, no tearing).

## Key 61: host Meter redraw rate and the Info / Plotter handles

- Trial skin on the Macros tab (self-test LFO cursor at 25 steps/s): only Meters bound through `Parameter/Named/<name>` and `Parameter <index>` show live data. Every Plotter (`Info/Index/0..7`, `Info/Named/<name>`, `Parameter/Named/<name>`, `Parameter 2637` with drawHistory true and false) and the Meter on `Info/Named/...` stayed empty. So the Info namespaces and the Plotter give nothing to an external plugin (XL not run; the stock skins' `Info/Named/` data comes from the built-in engines).
- The host redraws a visible Meter page on the Key 61 at 8.0 picture changes/s (81 in 10 s, intervals 99-150 ms, median 109 ms, alternating two framebuffers), 0 on another tab. The XL does 20/s. A host Meter therefore updates at about 8 fps on the Key 61 (poller `flipwatch`, raw logs in the scratchpad `k61-trial/`).

## Host popups on the plugin track view: blur and dim (XL, long press ~700 ms)

- A short tap on the PRESET / PLUGIN / TRACK fields only focuses them; a hold of about 700 ms opens the popup (TRACK opens none).
- PRESET field: a left side panel, x 0..639, full height (the preset list). The page behind it (x 640 and up) is BLURRED and DIMMED: fit `popup = a * blur_r(normal) + b` gives r = 4, a = 0.194, b = -0.10, MAE 0.50 (without blur: a 0.109, b 2.41, MAE 0.82). A flat area goes from 29.67 to 5.67, about 19 % of its brightness: a dark scrim of about 81 %.
- PLUGIN field: a centred modal dialog (x 122..1158, y 10..728, TYPE / MANUFACTURER / CLOSE / SELECT). The page around it is blurred and dimmed the same way: r = 5, a = 0.216, b = -0.45, MAE 0.97; flat areas 29.67 -> 5.67 again.
- Our overlay hides by itself in both cases (status `hidden: no view on screen`, `view: none`, `view_hides` counts up): the helper does not draw over these host popups today.
- The host drawers (left Browser / Mixer panel, top transport panel) do NOT blur or dim the page (earlier measurement); the Load dialog replaces the whole screen. The Monitor popup was not found on this view and the Q-Link touch overlay is not reachable by touchscreen.
- The Mixer PEEK panel freezes its Mixer background, blurs it and retains 20 % brightness. The GPU uses the existing separable blur in a cached cell. The CPU fallback uses a radius-4 box filter (pinning the CPU edge spread, dim level and unchanged foreground / host border). The GPU kernel is an approximation of the measured host treatment.
- Raw: scratchpad `popup3/` (grabs, `an.py`).

## Hardware generation Q-Link frame visual policy (measured source and test facts)

- **Gen 1 (ARMv7 32-bit: MPC Key 61, Live, One, X):**
  - Q-Link bank framing is active for four-knob devices (`QVisualPolicy::kHasQFrame == true`, `SYNTHYBOY_MPC_UI_GEN=1`, `SYNTHYBOY_MPC_QFRAME_ENABLED=1`).
  - Active bank quad draws one outline frame and one unnumbered Q marker in the top-left corner (`Pen::qFocus`), enclosed in a single cached cell.
  - Member components receive the Q focus accent colour on four-knob setups.
  - Numbered chips (Q1–Q4 / Q1–Q16) are suppressed across all screens (0 numbered text ops emitted).
  - On Gen 1 16-knob setups (e.g. MPC X runtime mode), `wideDevice()` suppresses the bank frame dynamically because all 16 knobs map concurrently.
- **Gen 2 (AArch64 64-bit: MPC XL, Live III):**
  - Bank framing and Q markers are eliminated entirely across all screens (`QVisualPolicy::kHasQFrame == false`, `SYNTHYBOY_MPC_UI_GEN=2`, `SYNTHYBOY_MPC_QFRAME_ENABLED=0`).
  - Drawing routines for Q frames (`Pen::qFocus`, `Pen::qMarkerRect`, and `QGroup::draw` frame branch) are compiled out at compile time, eliminating frame outline and marker scene ops (0 ops emitted in both 4-knob and 16-knob modes).
  - Member components do not receive Q focus accent marks (`mark = false`), maintaining frameless appearance.
  - Functional physical Q-Link routing (`QGroup::turn`, `qslots`) is completely preserved and identical to Gen 1.
- **Verification evidence:**
  - Host tests verify both Gen 1 and Gen 2 compilation modes:
    - Gen 1: 1 bank frame, 1 unnumbered Q marker, 0 numbers; 16-knob runtime produces 0 ops; knob turn delta routing functional.
    - Gen 2: 0 frame ops, 0 marker ops, 0 member Q marks; compile-time static assertions confirm `QVisualPolicy::kHasQFrame == false` and `Pen::qMarkerRect().empty() == true`; knob turn delta routing functional.
  - Preprocessor output confirms the elimination of `rrect` and `textCentered("Q")` in `Pen::qFocus` and `QGroup::draw` in Gen 2 mode.

## Measured Host Commit Characteristics (MPC XL)

Data recorded during device testing on the MPC XL (`.hw-local/mpc-perf/xl-takeover-2026-11-21/`):

1. **Commit Nature**:
   - Host commits are **purely event-driven**.
   - When idle: **0 commits/second** (the host does not perform periodic vsync flips).
   - During UI interactions (page transitions, touch, wheel, Q-Link adjustments): commits arrive in bursts of **3–4 commits/second** on average.
   - Commit interval during interaction bursts:
     - Count: $N = 345$ intervals $< 200$ ms
     - Minimum: 1.3 ms
     - Median: 18.3 ms
     - 90th percentile ($P_{90}$): 91.2 ms
     - Maximum: 198.4 ms
     - Fraction in 30–70 ms range: 0.00 (flips are irregular and driven by CPU event dispatch)

2. **Call Sites in `/usr/bin/MPC`**:
   - **Call Site (a) - Frame Present**:
     - Flags: `DRM_MODE_PAGE_FLIP_EVENT` (`0x1`)
     - `user_data != NULL`
     - Properties: Primary plane `FB_ID`, `CRTC_ID`, `CRTC_X/Y/W/H`, `SRC_X/Y/W/H`, `FB_DAMAGE_CLIPS` blob.
     - Blocking commit: Median commit duration ~13 ms (including hardware vsync wait).
   - **Call Site (b) - Cursor Move**:
     - Flags: `DRM_MODE_ATOMIC_NONBLOCK` (`0x200`)
     - `user_data == NULL`
     - Affects cursor plane (plane 40 on XL).

On the measured `Akai Professional MPC XL` topology (CRTC 82, primary 34), the host owns plane 40 even with its pointer hidden. All nine original frame requests carrying property lists in `.hw-local/mpc-perf/xl-commit-shim/stage3-live-2026-11-21.log` write plane 40. Eight set both FB_ID and CRTC_ID to zero; the ninth assigns a 64×64 sprite. None writes plane 46. Planes 40 and 46 report the same Overlay type, possible-CRTC mask 0x1 and fourteen pixel formats (`.hw-local/mpc-tools/overlay-probe/xl/logs/drmprobe-info.log`). Those capabilities cannot distinguish the sprite from the plugin plane. The runtime candidate list excludes this plane on the identified model and topology, preserving the remaining eligible planes for discovery and migration. The Key 61 has a separate DRM Cursor plane (35) and retains its free overlay plane 40. The contemporaneous XL plane census is in `.hw-local/mpc-perf/native-bg-xl-2026-11-21/p46-drm-state.txt`.


The source of the normal plugin/skin navigation path is `Controller::nativeTabTouch`. It recognises the XL Play/Macros function-key interior from the recorded host screen (`.hw-local/mpc-perf/native-bg-xl-2026-11-21/root-play-idle-composed.png`, active bar x=17..195 at y=740). An eligible Down temporarily withdraws the plugin plane while the detected page's native artwork remains visible. The detector checks during this transition and decides which current page and instance to render. Release outside, an ignored switch and lost-release recovery return to the verified source. Hardware, mouse, and touches outside that key use the existing page detector. `native_tab_handoffs` counts the precautionary plane withdrawals. `page_view_host` contains the bidirectional, cancellation and unknown-host-screen cases. Device acceptance requires separate primary, foreground ARGB and composed samples.

A DRM framebuffer number can be reused after the helper removes its framebuffer in `dropImports()`: a scanout reader must resolve the current framebuffer via GETFB2 and obtain its DMA-BUF on every sample (or establish the backing object's identity before reusing a mapping), and report ambiguous or missing refreshes separately. The page detector reads the markers and the sentinel from the same mapped primary frame; a withdrawn source stays withdrawn while its artwork changes within the bounded handoff; the once-per-second detail check uses renderer readiness, not the momentary GPU state.


---

## Redesign: The Page Guard Architecture

Instead of attempting to merge overlay presentations into sporadic host commits, the commit shim acts as an event-driven **Page Guard**:

```
Host Atomic Commit (Flip Event)
          │
          ▼
   [xl-commit-shim]
          │
          ├─► Extract Host FB_ID
          ├─► Lookup / Map Dumb Buffer (HostFbCache)
          ├─► Read Markers: (36, 137) & (1244, 137) (Panel Rotation)
          │
          ├── Markers MATCH active page in LayerBlock v3?
          │     └── Pass host commit through UNTOUCHED
          │
          └── Markers MISMATCH or UNKNOWN PAGE?
                ├── Inject Plane-Off (FB_ID=0, CRTC_ID=0 for overlay plane)
                ├── Commit atomically WITH host flip
                └── Set guard_plane_off = 1 in LayerBlock
                                │
                                ▼
                       [GPU Helper]
                         ├── Detects guard_plane_off, reports kMsgGuard(epoch) to the plugin
                         ├── Stays HIDDEN (no render, no SETPLANE) until the plugin's page detection,
                         │   made after the report (run at once, same tick, >= 16 ms apart; protocol 9),
                         │   finds one of our views on the current host fb (kMsgPageOk)
                         └── Then renders and presents directly via SETPLANE
```

### Key Technical Mechanisms

1. **Host Dumb Buffer Cache (`HostFbCache`)**:
   - The host cycles through 2–3 dumb buffers.
   - The shim maps each buffer once via `drmModeGetFB2` and `DRM_IOCTL_MODE_MAP_DUMB` `mmap`.
   - Mappings are cached per FB ID in a fixed-size table (zero allocations during commits).
   - Hooked `drmModeRmFB` automatically evicts and unmaps freed buffers.

2. **Marker Pixel Inspection**:
   - The published page index selects both marker centers from `shim_marker_centers` in `tools/xl-commit-shim/view_marker_pairs.h`: the marker squares of `shell-mpc/overlay/overlay_layout.json` (centre = x + 3, y + 3 in tab coordinates, + 110 for the screen), e.g. `(36, 114)` and `(1244, 114)` for Play and most pages, `(15, 729)` and `(1253, 729)` for the Osc pages. The table is edited by hand when a marker moves; the Mac shim host test (`xl_commit_shim_host`) paints the markers at the table's places and checks that a matching flip preserves the overlay.
   - The five Osc views (osca, oscb, oscc, oscsub, oscnoise) keep their markers on flat ground below the page content, not in the header row (the header's Route dropdown covers tab y 8..48): left marker (12, 616), instance picture (24, 616), right marker (1250, 556) in tab coordinates (page y +110). The cover patches are drawn first, so a marker spot must hold only flat ground colour; the spots were chosen by checking the skin instances' bounds of `oscScreen`/`oscScreenTop` (4 px or more clearance) and the C++ rects of `osc_model.h`. Other views keep their positions. Device check of the detection: open.
   - Master, Tuning, Voice and Macros (the header's title starts at x 8, over the old spots at tab y 24) keep their x and moved to tab y 1 (page y 111, as Play and FX): left marker (33, 111), instance picture (45, 111), right marker (1241, 111). Device check of the detection: open.
   - Env 1..6, Mod, Note and Velo (their Header titles, BACK and TARGETS/ADD/DEL POINT buttons lie from tab y 8; on Env 1 the title covered the marker spots at y 24 and the page was not detected on the Key 61: 'hidden: no view on screen') also moved to tab y 1 (page y 111): left marker (33, 111), instance picture (45, 111), right marker (1241, 111). The marker bottom edge (tab y 7) leaves 1 px to the header rects (y 8); there is no 8 px clearance above the header row, the same spot Play, FX and the Master/Tuning/Voice/Macros views use. Filter 1/2 stay at tab y 4 until their Header is built (the toolbar starts at y 12). Device check of the detection: open.
   - Coordinate transformation to physical panel coordinates:
     - XL ($270^\circ$ rotation, panel 800x1280): $P_x = 800 - 1 - Y_{ui}$, $P_y = X_{ui}$.
     - Key 61 ($90^\circ$ rotation, panel 800x1280): $P_x = Y_{ui}$, $P_y = 1280 - 1 - X_{ui}$.
   - Pixel format: `DRM_FORMAT_XRGB8888` / XR24. RGB channel tolerance: $\le 2$.

3. **Atomic Plane-Off Injection**:
   - When markers mismatch or an unrecognized page is loaded, the shim adds `FB_ID = 0, CRTC_ID = 0` for our overlay plane directly into the host commit.
   - Stale overlay content vanishes on the exact hardware scanout frame the host flips to the new screen.
   - At worst, the user sees 1–2 blank frames before the new overlay appears, eliminating visual artifacts.

4. **NONBLOCK Frame Commits**:
   - Both blocking and `DRM_MODE_ATOMIC_NONBLOCK` frame commits carry plane-off on mismatch. Disabling a plane requires no presentation sequence synchronization or completion notification.

5. **Direct Presentation Path**:
   - GPU helper presents all frames directly via `SETPLANE` (`planeSet`) as fast as possible.
   - The 20 ms claim/publish timeout is completely removed.

## Helper pace after a confirmation, and the idle wake-ups (g134)

- `measured (XL, g133 tour, .hw-local/mpc-perf/xl-g133-2026-11-21/README.md)`: flip -> first present median 51.7 ms (p90 51.9), split into flip -> flag read 8.8 ms and `page_ok_sent` -> first present 35.1 ms. The 35.1 ms is one helper pace stride (2 vblanks, 35.4 ms at period 17.71): the first picture after the confirmation waited for the next stride boundary of the old grid.
- `hypothesis until the device run`: skipping that wait once (`FramePacer::presentNextImmediately`, armed by the helper when the gate lets a held picture through) brings the step to about one vblank, flip -> first present about 17-25 ms. The update lands on the next vblank and starts a new grid; the picture after it is a stride later as before. All other pictures keep the vblank grid (`test: display_host "g134"`).
- `measured (XL, g133)`: at rest the helper's main loop woke once a second (62 voluntary context switches in 62 s), the 1000 ms cap of its `poll`. The duties of that cap, read from the loop: the GETPLANE check of a still picture (once a second), the debug dump file, the bench, the guard flag when no futex watcher runs. The LayerBlock heartbeat is written by the commit shim (not by the helper; `LAYER_BLOCK_HEARTBEAT_NS` 250 ms is the shim's freshness rule and is untouched), the status file is written by the plugin, the socket and the guard eventfd wake the poll. Now the sleep at rest is 3 s while a picture is on the plane (the still-picture check is made every 3 s instead of every 1 s; the check right after an update stays at 1 s) and 60 s otherwise (a bound for a signal that arrives between the stop test and the poll); debug files, the bench and a flag without a watcher keep 1 s (`gpu/guard_state.h` `LoopTimeout`, test `guard_state_host`).
- `hypothesis until the device run`: loop wake-ups at rest 62/min -> at most 20/min. Counters in the status file: `loop_wakes` (every return of the loop's wait) and `loop_wakes_idle` (timeouts that had nothing to do).
- Consequence worth knowing: a plane taken away by another program while our picture stays is noticed after up to 10 s (was 1 s); host commits that remove it are handled at once by the guard flag.

See also: [mpc-host-scripting.md](mpc-host-scripting.md) (host Lua API and why the plugin cannot change the host tab).


The Mixer owns the native widget gate of the embedded Filter and Mixer views; the display thread reports new parameter values first, then combines the Filter and Q metadata refreshes when the primary plane shows the full-screen instance frame (a missing acknowledgement has a bounded fallback so host names still update). The Mixer has no PEEK bar (the Filter and FX editors are tabs of their own).

**Preset changes during a deferred display calculation.** The oscillator display and the Play LFO must acknowledge content identity only after the calculation using that content succeeds. A compute-budget deferral leaves the new content pending for a later update. The regression in `shell-mpc/overlay/tests/views_host.cpp` covers a deferred update. For a device comparison, keep the view open across A→B→A, verify each selected program, and compare the plotted shape with a freshly reopened view on the same program.


The MPC display now receives the decoded oscillator content paired with the same published state snapshot. It uses the engine's immutable sample and spectral analysis during the display computation and keeps only the plotted data between calls. Audio processing continues using the existing raw-pointer publication path. The scene acknowledgement timer is timestamped at GPU submission after scene construction.


### Preset recall rules

A static graph must publish the recall, match the reopened view's crop and then stop reporting scene changes after the cache handoff. The standalone OSC page keeps a plotted detail for the same powered source and oscillator type. The PZ editor keeps the same powered PZ filter open and reloads its saved points, discarding a previous draft and any pending Apply (the saved-point DSP path: [filters.md](filters.md)). A drag released after a passive preset change must not write the old points into the new preset, and an LFO editor takes both the points and the grid of the new preset. When the active FX modules differ between presets the stale disabled selection is cleared and slot 0 of the new rack is selected.

The factory Voice and Master MAIN tab roots contain fixed panel backgrounds and block captions. The overlay draws each header title over the marker covers. The Master publishes a single transient visibility value: MAIN and TUNING each expose their own native widgets and the modal frame hides both sets. The fallback MAIN and the TUNING compositor cut out the active native cells from their furniture. The overlay-only static/live pass matches the opaque reference at 1280 × 800. Master MAIN also has host-owned L/R peak and hold, voice count, CLIP and LIMIT. The engine accumulates separate channel maxima in its existing stereo peak pass. Mixer keeps the louder channel. The overlay sends these display values from its existing readout and updates the per-instance two-second clip latch. The Mac engine test compares silent, left-only and right-only readouts, and the Master page test exercises host apertures and clear. These pages await XL timing and composition measurements.

The five standalone oscillator tabs expose the selected source’s native POWER button on ON and OFF roots. The foreground leaves its entire rectangle transparent and hides the binding in oscillator details. `osc_page_host.cpp` checks both alpha and touch ownership and rejects commands from a previous source, detail, tab or preset. The packaged-skin test `test_native_osc_routing.py` verifies the five source handles and ON/OFF artwork. The Sub, Noise and Osc A/B/C roots expose their bound top-row and lower-panel values through SDK menus, keypad fields, dials and toggles. Their field manifest comes from `osc_page_host --native-settings-contract`. The same regression checks all five A/B/C oscillator types, the generated and sample Noise layouts, exact engine targets, Warp geometry, OCT remainder, SOURCE browser and stepping, OFF input and preset or detail invalidation. The routing menu uses separate source handles, and the host regression rejects a delayed write to the old source after the new source is published. An event first delivered by firmware after reopening the same source and instance has the same VST2 index and value as a fresh event. That delivery order remains a device check.

The Mod matrix publishes the route in each of its seven visible rows, after filtering and scrolling. The host owns the mode, group filter, ADD, and each row’s SOURCE, TARGET and MORE actions in both matrix widths. The overlay retains the quick-add board, scroll bar, live row decoration and grouped route pickers. MORE switches the native visibility value to the actual route editor. The grouped route pickers close all native apertures while open.


### XL Q-Link strip and the full-screen LFO

The XL front panel has 16 physical Q-Link encoders in a horizontal strip. The SDK's 4×4 row/column notation describes virtual mapping coordinates. Each encoder has its own OLED. [Akai MPC XL top panel, pp. 377–378](https://cdn.inmusicbrands.com/Software/37/MPC%20Live%20III%2C%20MPC%20XL%20-%20User%20Guide%20-%20v3.7.pdf#page=378)

The two chips of the LFO smoothing dial sit on Q4 (time) and Q5 (enable) of the XL layout, next to the contiguous timing and motion controls; the four-knob layout keeps its banks.

**Play ENV Sustain.** The normal Play skin binds its native dial to the existing Play Env Sustain proxy. The selected envelope supplies the real parameter in either time-unit mode. The foreground leaves the dial cell transparent and passes its pointer input to the host. Source and host tests: `82_play.py`, `test_mpc_skin_overlay.py`, `test_mpc_skin_no_fallback.py` and `env_ui_host.cpp`. The existing `play_restore_host.cpp` automation test covers isolation to the selected envelope.

**Standalone ENV.** The skin gates its eleven scalar cells, used/free selector and TARGETS action on the editor view. `env_ui_host.cpp` checks every scalar binding in both time modes for all six envelopes, including edits invalidated by a pending preset or selection change. Its composition checks distinguish transparent cells from opaque spaces between them. `controller_host.cpp` verifies suspension and resumption around the marked SDK keypad and rejects its queued edits after changing preset or tab.


**Standalone LFO host controls.** The release skin binds 74 active control rectangles across six Standard/RND timing layouts. The C++ `LfoUi` emits this geometry, publishes the selected source and available controls, and validates writes against the same preset and layout. The graph and Q-Link decorations stay on the overlay. Native rectangles are transparent to the overlay and take their pointer input through the host. A grey readout replaces the Smooth time control while its switch is off. The host modal reuses the FX choice and numeric markers. The controller suspends its overlay and Q-Link routing while the host modal is visible, then restores the same instance if its page returns. The Mac tests cover the skin geometry, host menu ownership and stale writes on exit. The physical screen and encoder controls remain to be checked on MPC. Sources: `53_lfo_smooth.py`, `native_lfo_controls.h`, `lfo_ui.h`, `controller_host.cpp`, `lfo_ui_host.cpp` and `test_mpc_skin_lfo_native.py`.

**Standalone LFO/RND host background.** The two families share the factory tab gradient. The graph and family-specific panels stay in the foreground because their rectangles and captions depend on the source and timing mode. The native root uses the host gradient after the detector sees its sentinel. Fallback paints the same gradient outside active native control rectangles, and the shape editor and Targets remain opaque. The three markers, including their one-pixel compositor margins, occupy the first eight tab rows, above the native selectors. On the Mac the fallback and composed host paths differ by at most one RGB unit from 8-bit alpha rounding in each of the six layouts. Sources: `lfo_ui.h`, `lfo_ui_host.cpp`, `test_mpc_skin_lfo_native.py`, and the native background exporter. Device timing and compositing remain open for the XL pass.

**Standalone OSC readout selection.** Five tabs and Play reuse the same twelve readout subscriptions for Osc A–C. The factory and controller use the same deduplication for ordered parameter ranges, so the controller supplies the corresponding slice of `LiveValues` without growing its readout block. `OscDisplay` chooses the four values of the selected oscillator. The standalone page's transient source also selects the routing destination and overlay/Q-Link bindings. The Mac tests check distinct frame values for A, B and C, source changes from OFF, and host popup dismissal versus a real tab exit. Sources: `page_set.h`, `pages.h`, `controller.h`, `osc_page.h`, `osc_display.h`, `osc_page_host.cpp`, and `page_view_host.cpp`.


**Current Macros PageView.** The release skin owns eight writable macro dials and separate read-only captions and values. The overlay owns the editable names and Q-Link decorations. The Macros root keeps the instance frame visible. The overlays for renaming and target editing request frame 24, which invalidates both sets of host widgets. A verified host background keeps the plane transparent over the controls. Without its sentinel, the fallback draws the static page around the controls and retains a GPU cell plan. The Mac test follows both directions through the Play/Macros key and checks native apertures, names, values, a real spectrum sample, and preset cancellation across two instances. The runtime and tests are in `60_macros.py`, `macro_ui.h`, `controller.h` and `macro_names_ui_host.cpp`.


**Earlier compact Play PAN/LEVEL and LFO Smooth.** The SDK skin pairs each oscillator choice with its own power parameter. While OFF the native PAN and LEVEL cells display the real proxy values in grey labels, with no focus or gesture handlers. The OSC foreground renders its plot, ground and decorations in grey while leaving the power control red and the source menu reachable. The marked host menus of Play suspend all underlying Q-Link and pointer routes until the page returns. Standard LFOs keep a separate Smooth switch available when time editing is disabled. The Play LFO Standard handle hides Rise and both Smooth cells for RND. The Mac checks cover the packaged gate combinations, foreground colours and held phase, menu pause and return, and blocked VST proxy writes. The composed device output and host touch timing require the XL gate. Sources: `82_play.py`, `test_mpc_skin_overlay.py`, `controller_host.cpp`, `qslots_host.cpp`, `lfo_ui_host.cpp` and `play_host.cpp`. The Play visibility poll publishes a first value even when a project restores RND before the first display tick. The Mac VST test holds the earlier Overlay Instance callback, restores RND, then checks the first visibility callback at zero.

**Native Play OSC.** The C++ control bindings and skin agree on seven source-local positions. Sub leaves the route position empty. The primary choices are ABC TYPE, Sub WAVEFORM and Noise SOUND. The second cell opens or steps the existing source browser for ABC, opens a nine-row signed octave selector for Sub, or edits Noise FILTER. The routing list keeps access to the balance and send controls. The route, waveform and octave overlays carry distinct action markers. An OSC source revision and preset generation invalidate delayed writes, including A–B–A while the same drawer remains open. `controller_host.cpp` checks the live stack, all seven foreground apertures, the plotted wave, OFF, preset and source transitions, physical tab and instance changes through the fake framebuffer, and unchanged Q bindings through the common Q suite. Opening an ABC panel reports seven controls and its frame once. A source swap sends seven new controls and two view updates. The unchanged panel emits zero further parameter reports.


The stock waveform menu shows one unlabelled row and the stock numeric keypad converts an entered octave of 1 to -4, so the two Sub drawers bind native radio buttons to the source-local fields (the wave drawer lists six engine choices, the octave drawer -4 through +4; tapping the upper-left drawer header commits the selection).

**Native standalone FX editor.** The live FX table supplies each visible cell's geometry and parameter. The host draws the editor widgets and owns the menu and number popups. The overlay detects each FX popup's three colour patches in one primary framebuffer read, withdraws its plane and pauses Q-Link routing until FX returns. Mac host tests cover selection, cancellation, tab and instance changes, and an unrelated host popup (`fx_native_ui_host.cpp`, `controller_host.cpp`). Popup composition and input on MPC firmware await the XL device pass. The POWER, RACK, MORE/LESS and REMOVE header widgets use source-bound handles. The host only receives reports for the active source. The Rack menu adds a fourth marker to the same framebuffer read. Only that popup authorizes a rack write for the published source and preset generation. The Mac Controller test covers A/B/A with the same popup held open, followed by a late callback after the original item returns.

**Compressor BAND.** The stock three-button selector uses separate handles for the fixed and pool FX items. The enabled choices follow the compressor's band configuration. The selector stays in its right-hand cell when LIMIT removes RATIO. Mac SDK and dispatcher tests cover the visible and passive options, one transparent input area, the selected band's Q targets, callbacks arriving from another compressor and power-off priority. Band selection changes the active editor bindings and leaves the preset bytes intact. The Mac SDK skin-only build measured 697,426 bytes for the TUI.
**Standalone FX chain and gallery.** The C++ contract exports the two rows of sixteen hit targets, the page control, and the plot and button locations used by the SDK skin. `fx_native_ui_host.cpp` covers separate native selection and POWER, the full 32-card chain, reorder across pages, cancellation outside the chain, and the return to the native gallery after removing the last effect. The foreground pixel test preserves the preview plot and leaves the native gallery label visible. `controller_host.cpp` exercises the dedicated ADD menu's marker, repeat selection, cancel, a second preset recall while open, and a plugin instance switch. The filtered gallery exposes only eligible types when adding to a band or when the pool is full. These are Mac regression results. Firmware must still verify the repeated SDK control placement and actual menu timing.

**Standalone Filter markers.** The former POWER rectangle covered both the left identity marker and the instance picture. The release Filter skin places its three identity pictures in a widget-free top lane and uses a separate background sentinel. The Mac skin check verifies every native widget rectangle against those three pictures. `filter_ui_host.cpp` verifies that the foreground leaves live native cells transparent while the curve editor and OFF-state controls keep their overlay ownership. The combined scanout still needs the grouped XL pass. The release factory initializes native ownership independently of the background sentinel. For F1 and F2 the Mac root probe preserves the native Power and enabled controls when the foreground must supply the gradient. With the factory gradient verified, the overlay omits that full-tab paint and covers the three marker rectangles and sentinel. Detail pages keep an opaque foreground and hide native root widgets.


**Shared modulation editor controls.** The same native surface supplies navigation, paging, amount, polarity, active and remove controls to the source's TARGETS view and to the destination's modulation view. The overlay still supplies the grouped destination list and the source board. The bank is scoped to the presenting view, selected source or destination, visible page and preset generation. Installing a new route selects its actual row in table order when it fills a hole. `native_mod_targets_checks.h` and `native_modulations_checks.h` exercise the VST handles through the live page paths. The packed skin uses pass-through compounds for identical passive Name and Value labels. The ordered-key round-trip test expands them and compares the complete skin with the unshared form.

**Standalone OSC details.** Osc A–D share the native Setup and type-specific editors. The host paints Setup from live bindings with native panels, selectors, switches, dials and the inline Transpose Snap piano. The plugin overlay draws the graphs of the separate type-specific editors and the Q-Link focus frames. Setup has no graph. The popup holds the Setup editor and its bindings while the host drawer covers the page markers. C++ page and preset generations invalidate stale edits. The root LOAD control for empty sample, granular, spectral and multisample oscillators uses the same detail bank and opens the existing file browser. `osc_layout_host.cpp` and `test_osc_abc_layout.py` check the root layout and Setup controls.

**Native Master navigation and linked bend.** MAIN and TUNING & MPE are the hardware sub-tabs Master and Tuning (the transient Master Panel handle is a reserved, unused slot). The Mac VST fixture verifies transparent apertures, the two Q-Link groups and identical chunk bytes across the two sub-tabs and tab exit. Pitch shows a single wide BEND dial while LINK is on and two separate dials while LINK is off. The SDK skin uses two size-independent Master dial definitions. The Mac SDK skin-only build produced a 692,151-byte TUI with 15 tabs and 15 valid Q-Link maps.

**Play foreground hashing and RND input.** OSC, ENV and LFO share the page scene hash, including curve samples and the text pool. The old compact Rise hit-priority branch has no role with the native RND STEREO binding. The actual VST fixture checks a yielded RND STEREO touch, one write to the active RND and an unchanged standard Rise parameter. The compact overlay fallback keeps its own STEREO gesture.

**Mixer ownership during background fallback.** The production instance declares its stock Mixer widgets independently of the framebuffer sentinel. If the sentinel is unavailable, the overlay supplies the static ground and clears those same widget rectangles. `play_env_lfo_host.cpp` checks a transparent OSC A fader and Master bypass, measures a single engine value change for each host callback, and opens the two filter and three FX PEEK panels with the sentinel disabled. Fixtures without the stock widgets retain the complete interactive overlay.


**Restored OFF editors.** The Mac VST regression restores a bypassed pool effect and both bypassed filters, opens their native editor or PEEK, and checks unchanged project bytes and zero engine writes after disabled gestures and all 16 Q proxy callbacks. The fallback FX chain and band lanes reject moves when the card is bypassed or the rack, power or preset changed during a drag. The FX preset test uses two pool slots to verify that a reopened MORE view follows the last rendered effect identity. The fallback choice list closes on recall or bypass and rejects a choice made before the next display tick. Returning power to Delay or either filter rearms exactly one handle for its feedback or cutoff.

During project or preset restore, `QBindingRestore` clears the current Q-Link map and advances its revision. Q-Link and pending virtual writes are accepted once the controller publishes a complete map for the restored state. `play_restore_host.cpp` checks byte-for-byte chunk restoration across host write-back orders. The physical OFF gestures, animation and MPC save indicator still require a device check.


## Native LFO Shape Editor

The standalone MPC LFO skin exposes the 22 controls around the Shape Editor through append-only transient handles (3196–3230, including the visibility, availability and CURVE/SCALE display handles). The bridge uses the existing editor operations for undo, point and range edits, mode, phase, shape content and navigation. Binding revisions discard queued input when the preset, LFO or current point selection changes. Disabled widgets keep the same bounds with passive grey labels. The canvas, point gestures and Q-Link annotations remain overlay-owned. The Play expansion continues to use its own overlay controls.

The Mac host compares the rendered LFO graph cell at rest and with live phase/cursor data and verifies transparent touch ownership on the standalone tab. The XL still needs verification of the host's fractional NumericOverlay entry for X, Y and SCALE.


The standalone Point Mod view uses the host's BACK, MODULATE, AMOUNT and REMOVE widgets around the overlay source board. The host selects one of three fixed targets or enters a signed amount. Empty and mixed selections have separate passive modes. SHAPES and MORE bind live captions and guarded actions to the eight visible entries, including scrolls and nested confirmations. The native SDK's MenuOverlay reads static `replacementStrings`, so the dynamic entries use stock Buttons and Labels with the list's current names and geometry. The overlay retains the scrollbar, backdrop dismissal and text entry for naming a shape. The Mac tests exercise a 12-file scrollable library, current-row loading, cancellation, exact apertures and preset recall while the copy list stays open. The Mac skin-only package with the FX chain and these LFO details measured 670,834 TUI bytes. Device touch delivery and popup composition remain in the XL acceptance round.

**Play ENV and LFO.** The overlay draws the plots, live Env dots and LFO cursors. The widget contract comes from the same PlayView geometry used for raster apertures and touch. The native standard SHAPE and HZ/BPM/KEY controls follow the selected LFO. KEY disables RATE and releases its Q-Link. A BPM reselection keeps its straight, dotted or triplet subdivision. The RND layout adds STYLE, SYNC and STEREO. Standard mode uses handle 3348 and RND SYNC uses 3309. The Mac VST test reproduces a delayed RND drawer callback against a freshly reported standard mode with the old shared handle, then checks that the separate handles reject it and both controls accept fresh input. The legacy standard selector remains part of project state. The native menu contains LFO 1–10 and RND 1–4. Selecting the previous standard index clears the retained RND view. Marked popup sessions expire on preset, source or tab changes. The Mac VST regression exercises restored RND with report echoes, A/B/A source and preset changes, a tab departure, and a selection and shape event arriving in the same display tick.

The Mac Controller test reads the packed framebuffer marker patches for the source and waveform drawers on the standalone LFO tab and on Play. In both four- and sixteen-Q-Link layouts it sends a real Q proxy write, wheel input and a held touch through the same controller paths. Cancel restores the original RATE route without applying the held touch or changing the selection or synth values. Play restores RATE on Q2 in the active four-knob group and on the fixed Q10 in the sixteen-knob layout. The actual MPC drawer, touchscreen and physical knobs remain part of the XL test.

## FX overlay update cost (Mac arm64)

The standalone FX editor and Mixer FX PEEK now read a common 112-index rack snapshot for membership, order, pool types and power. The selected editor still reads its live controls directly. ADD and REMOVE read the affected pool slot's values when comparing them with the defaults. The rack snapshot also supplies the indices for the structure signature and removes the per-frame splitter key lookups.

On an Apple M5 Pro, the instrumented FX fixture measured 1.73–2.45 µs per update in the old full-table read and 14.91–21.64 µs in the old structure signature. The separate uninstrumented A/B/A/B/A comparison used nine samples of 200 updates per state and binary. Median update times for an empty rack, active Delay and open Delay MORE were 20.29→0.31 µs, 25.53→5.10 µs and 25.18→4.74 µs. Instance reads fell from 2,637 to 112 when empty and from 2,663 to 138 with Delay active. This fixture uses the real `FxUi::update` with a counted demo instance and measures the UI update alone on Mac, with no screen rendering or physical hardware. Probe and raw samples are in the shared private `.hw-local/mpc-perf/mac-fx-update/` directory.

## LFO and FX animation cache (Mac)

A Mac probe feeds the production Controller through the GPU submission interface and runs the helper's cell planner and layer cache. It uses a fixed 40 ms tick, sixteen changing live samples, a stop, a settled window and a fresh edit. The A/B/A/B/A runs agree for the native background and opaque fallback paths. They describe submitted scenes and planned damage on Mac.

- The standard LFO submits 16 playback scenes with cursor marks and zero cached damage rectangles. It submits one scene to remove the cursor, then none at rest. Changing PHASE sends a live curve and a second scene to return the curve to the cache.
- RND holds the last trace on missing readout or when the voice list is empty. A real midpoint sample is an ordinary zero, including an entirely flat trace. Stop now submits one cache handoff after the 350 ms settling window, down from 192 scenes that filled the trace with zeros. The handoff and last live picture are pixel-identical. Recording resumes at the new note, while a preset or RND selection change starts a fresh history.
- Distortion live input marks are drawn after the cached transfer curve. Over 16 active scenes, the helper's layer damage goes from 16 rectangles to zero, then the normal partial paint clears the old marks on stop. The active and stopped reference images match the preceding implementation. A drive edit still invalidates the curve. The standalone and Mixer PEEK host tests verify the same cache boundary.

The probe and raw samples are in the private `.hw-local/mpc-perf/mac-lfo-fx-animation/` directory. Helper GPU cost, CPU and wake-ups still require the device runs.

## Play and oscillator edit cost (Mac arm64)

The interactive Play page now uses the LFO samples already computed for its visible graph. The read-only view still supplies its own samples. The interactive diagnostics read the visible standard shape and cursor, or report the selected RND style and dump the retained random trace. The standard shape hashes can differ from earlier builds because they now describe the rendered point set.

The oscillator display retains the fixed backing frames during a FRAME-only edit. The current wave and its visible spectrum still update. Changes to source, prepared content, display detail, warp or morph refresh the backing frames. The Sub and the non-wavetable types skip the harmonic spectrum calculation that their graph does not show.

An Apple M5 Pro ran the same controller probe before and after this change with identical core libraries, compiler options and inputs. The table gives the pooled median wall time inside the view update in µs per tick. It uses nine 160-tick samples per surface and state per run, in A/B/A/B/A order. Native and fallback refer to the overlay with and without the verified host sentinel.

| Edit | Native before → after | Fallback before → after |
|---|---:|---:|
| Play LFO PHASE | 157.7 → 139.8 | 165.3 → 143.1 |
| Osc A FRAME | 497.6 → 200.0 | 494.6 → 198.6 |
| Osc B FRAME | 499.2 → 201.9 | 494.3 → 199.8 |
| Osc C FRAME | 494.2 → 203.3 | 496.1 → 200.7 |
| Sub WAVEFORM | 216.1 → 103.5 | 216.6 → 105.7 |
| Noise FILTER | 90.0 → 28.3 | 92.1 → 30.3 |

On the separate instrumented run, the native Osc A edit went from 160 backing-stack calculations to zero and retained all 160 front-wave and spectrum updates. The Play LFO edit went from 160 duplicate legacy calculations to zero and retained all 160 visible LFO updates. Idle, held-note and edit checkpoints have identical overlay pixel digests before and after on both paths. The host tests also compare a cached FRAME and modulated WARP change with a fresh oscillator display and verify an immediate refresh when prepared content arrives for the same state object. The timings cover the synthetic display fixture. Firmware composition, touch delivery and physical device timing remain part of the XL and Key 61 runs.

The probe, exact source patch, link identities, paired pixel digests and raw samples are in the private `.hw-local/mpc-perf/mac-playosc-update/` directory.


### Standby on the native XL Play skin

On the XL running 487b7e98, the one-minute screen dim dropped the backlight from 29 to 3. The host blurred the three Play identity squares against a blue row gradient, with no RGB darkening. For example the Play marker centre went from (114,58,44) to (80,46,48), against (20,26,56) on its scanline. The previous plain-grey backdrop check lost Play and hid the plugin layer. Raw awake and resting frames and timestamps are in `.hw-local/mpc-perf/xl-mainfx-20261123-G5hD/` (`idle-return.raw`, `one-minute-rest-host.raw`, `one-minute-timeline.txt`). The native-skin check uses the host's backing from the same scanline outside all marker footprints and requires the full blur profiles of both view markers and the known instance marker. `standby_host` replays the measured pixels and rejects the wrong instance.

### Native-only compact Pan/Level and MacroCard

The Play Pan/Level and MacroCard retain their existing Knob state, geometry and Q adapters outside the overlay child list. They have no GPU base-control drawing or pointer/wheel route. Macro names/rename, spectrum and Q focus decoration remain overlay-owned; TARGETS arrives through the native action callback. Host availability never selects the retired dials or destination chips. Adapter enable/inactive state follows its parent explicitly.


### Native Voice step knob ownership

Voice step selection, all eight column values and the selected step summary use native buttons and labels. Each of the six rows binds the same shared bipolar dial definition to eight fixed engine parameters. The display reads only the current cell for Q4. VoiceGrid paints the sounding-step indicators. Both Master panels and Voice leave the native canvas visible before the background sentinel is detected. Their native titles start to the right of the host marker and instance patches.


### FX native ownership across overlays

The standalone FX native control tree remains native when host-background detection is absent or an overlay list is open. A modal list conceals/disarms the native chain, header and cell bindings without selecting the retired base widgets. The shared legacy editor is still used by Mixer FX PEEK when `MixerUi::useNativeWidgets()` is false; removing that shared branch depends on completing the Mixer native contract for every supported production canvas.

### Native-only Master controls and readouts

Master no longer has a GPU control mode, side-selector fallback, choice popup or numeric-entry keyboard. Its native controls keep geometry, formatting and Q/state adapters outside the overlay children, with explicit parent enable/inactive propagation. The portamento curve and scale keyboard remain overlay-owned. Peak/voice/clip readouts are plain state/geometry structs; the actual ClipHold latch remains in IInstanceView. Native side callbacks select the panel; native numeric controls write their original VST engine indices.


### Factory text entry and the external-plugin return path

The actual XL 3.10.1.12 factory overlay and host binary were inspected read-only.
Its submitted-text helper checks an element string capability before calling its
string setter. Both `PluginWrapperElement` and `ProgramEditParameterElement`
implement that capability as false and the string setter as a no-op. A JSON
keyboard or a plugin-side `effString2Parameter` override therefore does not
establish a text return path through those elements. The physical XL Numeric
Keypad is documented for selected numeric fields. Macro naming and LFO shape
Save As/Rename use the native skin keyboard (components/native/keyboard; the C++ `ui::TextEntry` is deleted). Exact source identity, call addresses, scope limits and acceptance
prerequisite: [native-text-entry.md](native-text-entry.md).


### Native Mod grouped pickers
`ModUi::publishNativeBoard` also publishes a seven-row native picker for source, destination, AUX and new-target selection. The quick board retains shortcut chips and adds ALL SOURCES for all 57 engine sources. BACK cancels, GROUPS returns to group selection, PREVIOUS/NEXT page the actual group. Fields877..879 keep their existing meanings; new list fields880..899 append after them. Native cell revisions reject stale page events and the bridge invalidates its bank on preset-generation changes. This is Mac source/host evidence; physical XL confirmation remains in the combined device run.


### Mixer true stereo native meters
Source: MPC SDK `docs/ui-reference.md:1333–1357` §6.15: each native Meter reveals `peakImage` over `inactiveImage`, with separate `peakHandle`, `peakHoldHandle`, `peakHoldSize` and `peakHoldColour`. The stereo block instantiates one documented Meter per side plus one passive Meter per clip cap. No RMS handle/image is bound because no RMS measurement exists.

Source: `Voice::render` adds each source/filter stereo output into fixed 7×2×32 sample sums, before peak detection across voices. Source/filter taps are post level/pan, before routing/ENV1/Mute/voice-count compensation; bus taps are post rack/level/Mute before destination routing, including upstream-bus input; Master is final stereo output after safety/Mute, before mono fold. Audio destination buffers and computations are untouched. Peak display uses the existing -60..0 dBFS/300 ms release, independent per side; holds stay one second then release, and actual raw sample peaks ≥1 latch each side's clip for two seconds. Reset clears the telemetry.

The native geometry is 95 px fader +2 px gap+18 px stereo block (8+2+8), same 115 px strip. Full-size 8×192/408 artwork uses green signal, amber -6..-1 dBFS, red -1..0 only; clip caps are separately driven by the raw signal latch. Appended read-only fields900..959 leave prior IDs untouched. Test: `mixer_stereo_host` (the narrow actual-VST host target) reports zero failures for all ten hard-left/right strips, centered source, 24-voice waveform clip at unchanged gain, independent holds/reset, bit-identical audio with metering enabled/disabled and all 60 read-only/non-automatable VST fields. `UiScreenMixerTests.test_true_stereo_meter_contract` checks the generated production skin: ten shared strip instances, 60 unique parameter bindings, four passive Meter children, no RMS alias and exact-size native artwork. The canonical Mixer preview can consume that engine fixture through `render_mixer_preview.py --meter-readout`; it remains an offline composition, not a hardware screenshot. Native on-device composition and performance are not claimed.


## Active skin page and Play layout

Sources opened: public SDK `docs/host-contract.md` (UI and host information),
`docs/ui-reference.md` §3.5 tabs and §7.2 modifiers. The current upstream
versions were also read at
https://github.com/inmusic-software/mpc-plugin-builder-sdk/tree/main/docs .
Neither this VST host contract nor its framework exposes a current skin tab
name/index callback. `tabName` configures the host's labels; `TabLimited`
restricts a host data binding and `Local` stores host-only UI state. These
are not documented plugin page notifications. This is a limit of the checked
public contract, not a claim that no internal host implementation exists.

The overlay therefore retains its measured primary-framebuffer page + instance
markers. This is a project-specific visibility check, not an SDK API. Play's
6×6 markers and instance stamp now occupy tab y=1..6, above selectors starting
at y=10. The source selector uses the full panel width (x14,w408), and LFO
uses x864,w396. The previous x84 offset existed only to avoid markers at y24;
there is no SDK requirement for that gap. Skin and detector consume the same
layout manifest and generated header.


### Page-arrival rules (Key 61 and XL)

- The native Master and Voice roots use the normal instance frame (the full-screen frame hides the native controls); Master keeps its selected panel for painting and disarms input on exit; Voice keeps the selected row, step and parameter index for host reads. The Voice TARGETS group needs a valid parent binding for its five native switches to appear.
- The standalone ENV, LFO and FX roots use the ordinary instance marker; deeper editor pages keep the full-screen marker (host regression `play_env_lfo_host --env-lfo-root-mask`). Leaving Play keeps the compact OSC and ENV/LFO bindings readable, metadata refreshes are coalesced and gesture revisions reject writes from an earlier visit. Embedded FX racks and plugin-drawn lists keep their mask.
- The FX editor has two cell layers, one foreground selection target per chain card and shared header labels (it had instantiated all 149 cell positions for each of 38 header states); slot changes report the affected FX controls directly and Q-Link name invalidation runs once on the following Q poll (omitting it left stale names on the Q-Link panel).
- The plugin builds the compact native parameter bindings before it exposes a new instance to the host and refreshes them from restored selectors and preset values (read-only, no gesture ownership; host regression `play_env_lfo_host --cold-play`).
- Metadata rereads of several editors share the Q-Link metadata queue; the first control publication gets a 150 ms paint window before the queued notification, also for the standalone LFO/RND, Filter and FX layout publications and for a change between two visible LFO layouts (host regression `play_env_lfo_host --native-root-paint`).
- One shared compact selector face and caption across the ten OSC detail menu types removes 952 repeated native nodes.
- Measured (Key 61, sampled frames, about 0.17 s apart): first traversal of the native pages fell from 2.56-3.91 s to 0.52-1.50 s over these changes; Play after FX, ENV or LFO settles in 0.7-1.1 s (was 2.5-4.5 s); a cold Play load shows all columns in its first sampled frame. Raw data: `.hw-local/mpc-perf/key61-page-arrival-u0xtIq/`, `key61-play-control-arrival-n9Bc5K/`, `key61-fx-play-20261125/`, `key61-lfo-targets-cB0geE/`.
- LFO TARGETS and Expand are separate native actions (TARGETS opens page 41, Expand page 40); the first actual shape edit commits the custom shape, merely opening the editor does not change the preset shape.


### Page-switch metadata refresh and view status

- `requestProxyNames()` / `flushProxyNames()` (`shell-mpc/synthyboy_mpc.cpp`): the settle timer is a trailing edge counted from the latest request (`kPageSwitchSettleMs`), capped at `kPageSwitchMaxMs` after the first. Counting from the first request fired `audioMasterUpdateDisplay` in the middle of a tab-tap burst (14,400-36,650 parameter queries on the host main thread). The 16 Q values keep being reported at once via `audioMasterAutomate`. Device timing: HYPOTHESIS until re-measured on hardware.
- A view change sets `statusDue_`, so `overlay-status.txt` is written at once instead of at the next 1 s heartbeat.

### Mixer Frame-24 leak

- Mixer entry calls `inst.setUiFullOpen(!nativeBase())` (the ordinary instance frame for native roots) and `leftTab()` resets it to false (`shell-mpc/overlay/mixer_ui.h`). Otherwise `hideHostCells = uiFullOpen && !nativeMixerActive` asserted Frame 24 (`Parameter 2675`) and blanked the arriving tab. Device measurement of the exit fix: HYPOTHESIS (pending Key 61 run).

### Read-only display cache on tab exit: Osc and Mod

- Leaving Osc or Mod keeps the published handles readable for the host; a teardown made the host render blank frames until rediscovery. Osc: `OscPageUi::leftTab()` suspends the three banks (`nativeui::osc::Bank`, `SettingsBank`, `nativeui::oscdetail::Bank`): `suspended_ = true`, pending mailboxes cleared, handles kept; the poll functions emit no teardown zero bursts; `renewInputRevision()` on return invalidates stale gestures; Osc A is pre-populated on startup and on program or chunk restore; the paint window (`kNativePaintWindowMs`, 150 ms) is armed on layout entry and source switches.
- Mod: `ModUi::leftTab()` calls `suspendNative()`: gestures dropped, input disarmed, modal pickers hidden, the published Matrix rows, navigation, detail, board and `Mod*` text lines stay readable; pending writes drain on return.
- Measured (Key 61, arm32, `.hw-local/mpc-perf/key61-osc-pattern-20261128/README.md`): `Osc A -> Env 1` return 0.55-0.60 s (baseline 0.68-0.72 s).


### Tab switch latency follows the entered tab, not inactive tabs (Key 61)
- Question: Does a heavy tab (Osc with ~2600 expanded nodes) slow down switches between OTHER tabs (e.g. Env 1 <-> LFO 1)?
- Measured (Key 61, arm32, develop binary, tap strip y=770, 30 frames host drmgrab + overlay pgrab MD5, settle = first frame equal to last; `.hw-local/mpc-perf/key61-inactive-tab-cost-20261128/README.md`):
  - Package A (full develop, full Osc tab with real ~2631 nodes): `Env 1 -> LFO 1` 0.42–0.50 s (cold first 0.74 s), `LFO 1 -> Env 1` 0.32–0.41 s.
  - Package B (same binary, but `oscNativeSettingsLayer` and `oscNativeDetail` emptied in installed skin, Osc tab reduced by ~2300 nodes): `Env 1 -> LFO 1` 0.50–0.52 s (cold first 0.69 s), `LFO 1 -> Env 1` 0.31–0.41 s.
- Finding: Tab switch latency follows the tree of the tab being entered; the trees of inactive tabs do not add to it. A plugin-side cache or smaller tree in other tabs does not speed up entering a different tab.

### Skin grid repeats, closed layers cost, and Osc bisect (Key 61)
- Grid repeats correction : Detail grids Plain and Graph in `defs_osc.json` carry `"repeats": 8` (8 columns), and `fxNativeGalleryRow1/2` repeat 8 as well. Expanding with `repeats` counted reveals that `oscScreen` was 3631 real nodes (not 1377 plain tree count); `oscNativeDetail` alone was 2638 nodes. All previous node counts ignoring `repeats` understated these screens.
- Closed layer cost finding: `oscNativeDetail` was closed by default (gated `NonZero Parameter 3334`), yet the bisect proved that this closed layer alone accounted for ~0.7 s of the 1.3 s arrival time. The host instantiates the entire component hierarchy of the tab upon entry, regardless of whether a layer is currently visible or hidden.
- Bisect (`.hw-local/mpc-perf/key61-osc-pattern-20261128/README.md`): emptying the Osc settings layer and `oscNativeDetail` took `Env 1 -> Osc A` from 1.24-1.34 s to 0.22 s; the host paints Osc only after it has built the whole tab (DRM trace: the host frame stays on Env until about 1.1 s, the overlay follows 0.1 s later). Per-row tile variants carrying only the reachable menu kinds (real nodes 3631 -> 2631) gave 1.10-1.12 s.


### XL · Macros page arrival and dial drag

Measured (Acid Saw Reso, no notes, primary + overlay plane grabbed every 35–75 ms, settle = composite equal to the final frame): Play → Macros, Macros → Play (3 repeats each) and Osc A → Play all settle within **0.12–0.20 s**. A finger drag of the Macro 1 dial updates the dial every 30–160 ms, the same cadence as the Play page Attack dial (19–150 ms), so it is the host's touch-drag cadence, not a Macros cost. Each page switch costs one host metadata refresh of about 16,000 parameter-info calls (all pages); the counter does not move while the page sits idle. Skin size of the tab: 253 expanded nodes, 114 unique PNGs (7.9 MB decoded), most of them the inline keyboard. An owner-reported stutter on an earlier package was not a code or skin defect (identical binary and skin; most likely the first project load after the install) and was not reproduced. `measured: .hw-local/mpc-perf/xl-macros-load-20261129/`

Key 61, same method (installed package `oscfixes` = agy/osc-fixes cef2e2bc, Acid Saw Reso, no notes): Macros → Play settles in **0.17–0.22 s**, Play → Macros in **0.22–0.23 s** (3 repeats each, frames every ~50 ms). No Macros stutter on the Key 61 either. `measured: .hw-local/mpc-perf/xl-macros-load-20261129/key61-oscfixes-cef2e2bc/`
Owner's tour on the Key 61 (same package): Macros → Osc A settles in **0.80 s** (the Osc tab cost, page-load pattern S1), Osc A → Play in **0.49 s**, Play → Macros in **0.22 s**. `measured: .hw-local/mpc-perf/xl-macros-load-20261129/key61-oscfixes-cef2e2bc/tour-*.tgz`


## GPU helper `mediump`, `IN_FENCE_FD`, layer split & 100 MHz floor

- **Key 61 (`Mali-T760` Panfrost):** Replacing blocking `glFinish` with `EGL_ANDROID_native_fence_sync` (`IN_FENCE_FD` atomic commit) eliminated the fence wait on heavy `glow` scenes [m-070](../measurements/README.md#m-070). On **MPC XL (`Mali-G610`)**, frame times remained well within budget across both sync modes and `mediump`/`highp` [m-071](../measurements/README.md#m-071).
- **Static-vs-animated layer split & `100 MHz` GPU floor:** Live `lfo1` stays well below 14 ms even at `100 MHz` on Key 61, while heavy 32-curve stress (`c32`) exceeds 14 ms p99 at `100 MHz` [m-072](../measurements/README.md#m-072), confirming `GpuClock::boost` (`controller.h` threshold `meanMs >= 3.0`) should be kept.

- **Live static-vs-animated layer split & `EGL_KHR_partial_update` A/B/A:** Measured on fresh `acvs` restarts (`A1 -> nodamage -> A2`) across `macros` scroll and `filter1` touch drag: layer split cuts live `filter1` frame pixels to 18–28% of the canvas with 0 full frames on both Key 61 [m-074](../measurements/README.md#m-074) and MPC XL [m-075](../measurements/README.md#m-075); `nodamage` vs `default` shows matching CPU wall time because `IN_FENCE_FD` runs GPU tile work asynchronously [m-076](../measurements/README.md#m-076). All 16 primary views (`play1`..`voice`) verified `state=visible`, `host_background=on`, `losses=0` on both Key 61 and MPC XL.

## Keeping GPU graphs visible through standby

The page detector refreshes its awake marker and instance patches from the last confirmed picture. The host can paint the markers before the native backdrop settles. Comparing standby to the first picture can release a valid page and hide the GPU graph. The detector still checks both page markers and the instance when fitting the last awake picture. `page_detector_host` covers the intervening repaint and rejects a dark picture without those markers.

On the Key 61, the native ENV 1 controls stayed on screen without the overlay in the failing build. The fresh-marker path kept the GPU layer through dimming on ENV 1, Osc A, LFO 1, Filter 1, Note, Velo, RND 1, FX and Play. Evidence: `../.hw-local/mpc-perf/k61-launcher-live.5KeplU/curve-audit-fixed.jsonl`.


The FX renderer keeps drawing through standby. Its opaque fallback leaves room for the native header, parameter grid and splitter lanes. The choice dropdowns are part of the header, so the apertures stay outside the FX graph. `views_host` checks this for every effect page with a graph.

On the Key 61 with the Neon skin, paired device captures show all eight Osc A detail plots, the LFO Shape Editor, the Filter 1 PZ SVF editor and all thirteen FX displays during dimming and after waking. Evidence: `../.hw-local/mpc-perf/key61-xl-standby.xfiVd8/key61/`.

## Oscillator waveform static-in-host-primary and GPU handoff

- **Scoped transfer (`OscPageUi` root only):** `IView::staticTransferSpec` defaults to `false`; only `OscPageUi::staticTransferSpec` opts in when the standalone root oscillator page uses `hostBackground()` (`kLook1`, `topPage == 0`), shows a valid waveform display (`displayRect()`), and has no open list panel, native modal, tune keypad, load overlay, or placeholder message (`message()[0] == '\0'`). The baked region is clipped left of `panelEdgeX_` and explicitly excludes native control apertures (`powerArea()`, `routingArea()`, `waveViewFaces()`), host labels, and page markers. On the native OSC root, `OscPageUi::draw` keeps the opaque `drawNativeCanvas` fill around those apertures and leaves the outer frame to `oscNativePanels` (`350 64 684 330`). When standby obscures the sentinel but retains the same page and instance, the controller passes the verified native background separately from the live sentinel state. This keeps the dimmed GPU curve and its canvas visible without the fallback graph frame. Static transfer still requires the live native-background gate.
- **Presentation-gated resting (`Live -> Resting`):** After the waveform is settled (`!animating()`, `!isHot()`, `!hasLivePlay()`) for `kRestDelayMs` and `IGpuOverlay::latestPresented()` confirms the final submitted scene has been acknowledged on scanout (`kMsgFrame`), `RestKeeper` (`shell-mpc/overlay/rest_keeper.h`) copies the active plane framebuffer (`IPlaneBackend::copyPlanePicture`, linear `ARGB8888`/`XRGB8888` only), verifies host page identity per buffer (`PageDetector::matchesFrame`: markers, instance slot, root sentinel, absence of native parameter modal) on the front buffer first and on each linear writable back buffer (`MAP_DUMB` / `DRM_RDWR`), composes premultiplied pixels (`rest_bake.h`), and stores the settled `SceneData` bridge. On MPC XL the GPU plane is then hidden. The Key 61 backend declines host transfer at the controller's target gate. Its display keeps scanning out the last GPU framebuffer and submits a new scene when the picture changes. Unsupported formats/modifiers, readback failures, or unwritable host buffers degrade safely with the GPU plane left active.
- **Opaque bridge waking (`Resting -> Waking -> Live`):** While `Resting`, `RestKeeper::peekFrontIntact()` watches for unbaked front buffer flips and rotates across `kProbeStride = 17` to detect idle host repaints; anomalies force immediate page/standby re-detection before any buffer write, and `PageDetector::blurLook` falls back from `standby::blurredPicture` to fitting remembered awake marker patches (`standby::fitBlurred`) so the page identity can be held through standby. The undarkened XL blur can reuse the static picture after all three patches match the same page and instance in the target buffer. For RGB-darkened standby the existing dimmed GPU path takes over. Waking freezes `OscDisplay` switch animation via `ViewInput::holdAnimation` and submits the stored bridge scene first; host buffers retain their baked pixels until `IGpuOverlay::scenePresented(bridgeSeq)` confirms presentation of the bridge frame (or CPU `presenter_.present()` takes synchronous scanout ownership), then restore only verified buffers whose pixels still match what was baked before animation resumes.
- **Verification scope.** The host tests (`rest_bake_host`, `rest_keeper_host`, `gpu_backend_host`, `osc_wave_handoff_host`) check pixel continuity at both ends of a 2D–STACK animation, delayed acknowledgements, failures, page and modal isolation, and standby. The XL Osc A captures show the static waveform in the host buffer before dimming, while dimmed and after waking, with the overlay plane off. The 2D–STACK–2D animation and a POWER round trip reactivate the plane temporarily and then restore the static graph. The returned 2D waveform matches the starting waveform in the host buffer. The native page identity marks can be seen with the plane off. Evidence: `../.hw-local/mpc-perf/xl-t346-wave-handoff/`. Frame-by-frame hardware animation verification and performance remain open.

- **Earlier Key 61 host-transfer measurements.** The original host redraw left the plot blank before GPU takeover ([m-175](../measurements/README.md#m-175)). With the settled overlay framebuffer retained, the overlay stayed active in every DRM state sample and the waveform stayed visible in every coherent picture sample in both directions. The first captured changed overlay framebuffer matched the pre-tap static plot pixel for pixel. When each animation settled, the static host plot matched the composed plot, and the returned 2D waveform matched the starting picture ([m-176](../measurements/README.md#m-176)). The Key 61 standby path uses the dimmed GPU overlay. Matched Osc A captures of Init/Saw before dimming, while dimmed and after waking show the host frame around the waveform. The standby GPU scene has no inner outline and the plot after wake matches its awake state.

- **Key 61 GPU-only probe.** Disabling host-primary writes kept the retained GPU framebuffer on scanout while Osc A switched from 2D to STACK and back. The waveform stayed visible in all coherent samples, and the final 2D plot matched the initial plot. At rest the composed view contained the waveform and the primary alone was blank. GPU presentations stayed flat during the idle check. The dimmed GPU view kept the waveform and the single host frame, and the waveform remained visible after waking. The A/B/A comparison samples the display at intervals and leaves shorter gaps between samples unverified ([m-177](../measurements/README.md#m-177)).

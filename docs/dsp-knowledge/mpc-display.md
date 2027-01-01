# MPC display path

## Runtime ownership

The Tuning piano binds all twelve native buttons to one root choice. Pitch class sets the button ID independently of paint order so accidentals stay above adjacent white keys. Oscillator masks keep independent handles. Both use the same key geometry and artwork generator.

The MPC instantiates TUI widgets, paints the skin and routes native input. SynthyBoy publishes parameter values, labels, layout state and Q-Link assignments. The plugin also builds scene data for live graphs, curves, spectra, cursors and custom editors. The per-architecture [GPU helper](../../shell-mpc/overlay/gpu-helper/helper.h) renders those scenes with OpenGL ES on an independent DRM plane. The audio engine publishes readouts but does not draw. See the [display contract](../../shell-mpc/ui/AGENTS.md) and [per-screen bindings](../ui-components/screens/README.md).

The helper compiles its shared programs and uploads the SDF atlas at context creation (one texture: the two faces of the UI font, Regular and Bold, stacked; `scripts/gen-sdf-atlas.py` builds `sdf_font_data.h` from `shell-mpc/overlay/fonts/`, a Text op names its face, Bold when none is given). It reuses layer textures, tracks cell damage and draws the page's contiguous live pass after static cells. Native control apertures remain clear even when the overlay draws a fallback ground. The static/live split reduces repainted pixels during Filter drag ([Key 61 m-074](../measurements/README.md#m-074), [XL m-075](../measurements/README.md#m-075)). Supported EGL damage reporting is covered by [m-076](../measurements/README.md#m-076). The helper passes an EGL native fence as `IN_FENCE_FD` on a compatible DRM atomic plane, with blocking `glFinish` and legacy presentation available when needed ([m-070](../measurements/README.md#m-070), [m-071](../measurements/README.md#m-071)). The Key 61 GPU clock guard has [m-072](../measurements/README.md#m-072) as its load evidence.

The [Macro card geometry](../ui-components/screens/macros.md#card-geometry) leaves a gap between the overlay rename area and the native target button to accommodate coordinate rounding. The Macros root is native-only: its dials, names and target buttons use the host skin. The overlay supplies the fallback ground and marker covers, and the targets-page Q frame.

The animation cache keeps static curves while cursors and live marks redraw. Standard LFO submissions stop after the cursor clears at rest. RND holds its last trace through missing data and until the next note; changing the preset or RND selection clears its history. Distortion live marks render after the cached transfer curve, which invalidates on DRIVE changes. A FRAME-only oscillator edit reuses backing frames; source, content, detail, warp or morph changes invalidate them. Sub and non-wavetable types skip the harmonic spectrum they do not display. Interactive Play reuses its visible LFO samples. Host fixture evidence: `mac-lfo-fx-animation`, `mac-playosc-update` in the local performance evidence directory.

LFO import and fixed oscillator frames use [computeCycle](../../core/src/osc_cycle.cpp). Only wavetable and sub oscillators supply a cycle. Sample envelopes require two values per column and stay on the general display path.

LFO, NOTE and VELO editors coalesce drag previews while a write is queued or being applied. Release posts the final curve immediately. Completion of a pending preview leaves newer writes queued. LFO status clears on the next input. Consecutive AMOUNT updates share an undo step until an idle update or a different gesture.

Play and Osc adopt the current waveform view on entry. Linux watches the input directory for mouse changes and falls back to its modification stamp.

Overlay detachment and display completion share one shutdown deadline. If a callback outlasts it, the display thread can free the instance after returning once the overlay has released it. A blocked overlay retains its instance.

## Mod Matrix content edits

The [matrix](../../shell-mpc/overlay/mod_ui.h) routes mouse wheel events over the list and its native cells to row scrolling. A drag, a held native value, a modal editor, a source board or a detail view prevents scrolling.

Explicit route reset disarms the scalar source and posts a generation-bound content edit. The display thread removes the slot's external target and imported source/AUX curve together (external slots are zero-based, curve content slots are one-based); only a changed curve requires an engine content update. The allocator skips slots with pending resets and schedules cleanup of an incomplete imported slot that still owns a curve before permitting reuse. The pending edit is visible to the matrix and chunk capture until the committed snapshot is published. Edits coalesce by slot and generation; later target selection retains an earlier curve reset and completion of an older revision cannot consume a newer edit. Preset changes discard obsolete generations. External transport evaluates committed targets, excludes slots with pending edits and ignores cancelled worker results; the overlay live indicator reads atomic accepted-contribution tokens rather than the display thread's mutable route records. An RPC already dispatched to the host cannot be recalled. Source: `shell-mpc/mod_slot_edits.h`, `shell-mpc/external_matrix.h`, `shell-mpc/synthyboy_mpc_*.inc`; regression tests: `shell-mpc/overlay/tests/views_host.cpp`.

## Host mapping and independent presentation

Native radio groups use one choice handle with ordered button IDs. An optional Caption handle draws the same name label as a list. The MPE mapping swaps the entire group for a read-only twin when MPE is off. Its Q-Link assignment stays gated independently.
The Mod detail header uses the host parameter text budget. If the route is too long, it omits the duplicate source before the host copies the label. External target status stays at the front of the destination.

On XL, the MPC main thread issues event-driven atomic frame commits with `DRM_MODE_PAGE_FLIP_EVENT`; cursor commits use `DRM_MODE_ATOMIC_NONBLOCK`. Frame commits can block on vsync and stop when the screen is idle, so the helper presents animation independently. The tested host topology uses primary plane 34 and plane 40 for its pointer, even with no visible pointer. The helper excludes plane 40 on that topology. Key 61 has primary 33 and a separate cursor plane 35. The host primary buffer is opaque XR24 on both, so a hole in a native skin cannot show a plane behind it. Key 61 stacking is fixed, while the tested XL exposes `zpos`, alpha and blend properties. Evidence: commit and plane traces in `xl-commit-shim` and `native-bg-xl`; source: [GPU helper](../../shell-mpc/overlay/gpu-helper/helper.h).

On Key 61 the plugin plane covers the host cursor over opaque graphics ([m-823](../measurements/README.md#m-823)). [MouseRouter](../../shell-mpc/overlay/mouse_router.h) reads the plane position on entry with a connected mouse, on mouse input and once after input settles. It caches the host’s linear AR24 cursor image as same-colour runs by framebuffer ID and size. Drawing uses the plane origin and the panel rotation. The calibrated hot spot applies only to clicks. An unreadable or hidden cursor, device removal or leaving the page clears the runs. Idle frames do not poll DRM for the cursor.

The CPU and GPU apply source-atop after drawing the graph. The cursor contributes in proportion to plugin alpha, leaving the original cursor visible through native apertures. The GPU batches each colour and tracks the runs as live damage. If there is no room in the display list for the entire cursor, that frame keeps the graph intact. The status field `pointer_runs` reports the number of cached runs. XL uses the host pointer above the plugin plane directly.

A plane has one presenter. For scanout capture, resolve FB_ID to its current buffer for each sample or verify its backing identity. DRM can reuse an FB_ID after a prior import is freed. On the observed rotated 800 × 1280 panels, UI coordinates map to `(799 - y, x)` on XL and `(y, 1279 - x)` on Key 61.

A development-only XL commit shim can withdraw the plugin plane in a host frame commit on a marker mismatch. The helper honors the guard and awaits fresh page confirmation before resuming the plane. The shim uses a fixed-size framebuffer mapping cache and evicts mappings when the host removes the framebuffer. Normal packages use the plugin's detector and helper independently of this tool. [The XL trace](../measurements/README.md#m-687) records the guard settings and idle wakes.

## Page detection, handoff and standby

When the host preset picker hides Macros, the controller remembers the page, slot, instance generation and last applied program timestamp. A new press can precede the next marker check. The controller admits that press only if its evdev timestamp follows a fresh program publication and the same check confirms the original page and instance. The stack must reopen before the view receives the gesture. Both direct program selection and browser preset loading can publish the timestamp. The MPC can send an XPL through [effSetChunk](../../shell-mpc/synthyboy_mpc_dispatch.inc) with bank index zero. The chunk must resolve to a non-initial factory program and carry no saved instance key. Restoring a keyed project clears the timestamp. A missing timestamp or a press begun on the picker cannot initiate this handoff. The timestamp comparison uses the default Linux evdev real-time clock. See [Controller](../../shell-mpc/overlay/controller.h) and [program application](../../shell-mpc/synthyboy_mpc_program_state.inc).

The public [MPC SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk/tree/main/docs) documents `tabName`, `TabLimited` and `Local` as skin fields, not as plugin tab-change events. [Overlay layout](../../shell-mpc/overlay/overlay_layout.json) defines the page marks, instance marks, origin and drawing regions; the detector reads page identity and background sentinels in the same primary scanout frame.

On an eligible Play/Macros touch on XL, `Controller::nativeTabTouch` can withdraw the foreground plane before the MPC swaps the native tab. Release outside, ignored switches and lost-release recovery return to a confirmed source. `page_view_host` covers both directions, cancellation and an unknown host screen.

The host switches the tab some time after the press, and the plane keeps the old curve until the detector sees the new page. A press or release on the function key bar (`Controller::watchFooter`) therefore runs the detector at the touch poll rate, before the next scene, until the new page is found or the [slowest measured switch](../measurements/README.md#m-164) has passed. The plane stays on during the wait, because a press on a pager or on the current tab brings no new page.
The host paints the new page into a framebuffer that is not on screen and shows that one afterwards. Every step of a page reads the page markers in the mapped host buffers (`Controller::lookAtBuffers`), without a call to the display. A buffer that changes to another page takes the plane off before the host's flip and starts the same fast detection, also for a hardware button or a switch slower than the wait. A buffer that still held the new page from an earlier visit shows no change; the plane then goes off when the page is found on screen. The helper keeps its buffers and cached layers (`kMsgBlank`), so the first picture of the new page follows without the pace grid. A graph area can be empty until then, but never holds the curve of another page.

The standalone native Control Modulations page keeps the instance marker visible. A covered page can retain its slot only for the same live instance generation. If a visible page has no identifiable owner, the controller requests ordinary slot markers even from open stacks and waits for identification before resuming input.

The detector keeps the last confirmed awake marker patches, then matches both page markers and the instance through blur or dim. It does not accept a dark frame without the known marks. Native masks and layered fallbacks keep the active widget apertures clear. `page_detector_host`, `standby_host` and `views_host` cover repaint, wrong instance and editor fallback. Device captures confirm graphics across standby and wake in the tested Key 61 views, including Osc details, LFO Shape Editor, Filter PZ and FX.

The default SDK keypad and host menu decks cover markers; the detector disarms the overlay input until the page returns. The XL preset drawer and plug-in modal blur and dim their surroundings and hide the foreground; the browser, mixer and transport drawers differ. Mixer PEEK uses a cached separable GPU blur or a radius-4 CPU box fallback, with the frozen backdrop at 20% brightness. [Native text entry](native-text-entry.md) explains why SynthyBoy uses skin keys for text.

For the Key 61 Q-Link status drawer, the optional optical keyer reads the setting through [`qlink_setting.h`](../../shell-mpc/overlay/qlink_setting.h). Explicit Off disables keying; unknown keeps the detector available. See [the device setting](../usermanual/INSTALL.md#key-61-switch-off-the-q-link-status-pop-up).

The keyer accepts matching strip pixels on consecutive whole-page detections even if the host stops flipping frames. A panel line, obscured page, knob write, tab change or instance change invalidates the candidate.

The popup waits for page markers to disappear and return. Its opening fallback uses a margin over [XL host commit gaps](../measurements/README.md#m-689). A separate [press guard](../measurements/README.md#m-688) prevents the opener tap from selecting a row.

## Q-Link bank visibility

The router assigns distinct virtual targets to the three Play selectors and to [Voice STEP and ROW](../ui-components/screens/voice.md#q-groups). The host reads the target code to choose the display text. A cached layout can survive a tab change. Rebinding the slot invalidates pending writes for its previous target.

The display above a Q-Link repeats the control on the page: `knobText` answers its name and its value with the unit. A value of an effect slot takes the label, format and steps of the effect in the slot (`shownInfo`), not of the table row `FX Slot NN PNN`. A rate or an envelope time has one name in every timing.

[Editor rules](../../shell-mpc/ui/AGENTS.md#rules-that-must-hold) and [player controls](../usermanual/en/controls.md#q-link-knobs) use the detected knob count. The NOTE and VELO editors draw their active bank through `QGroup`. It suppresses the frame and marker on sixteen-knob devices and retains both on four-knob devices, independently of processor generation. The XL's 4 × 4 SDK notation describes the virtual grid rather than the physical encoder strip. [Akai MPC XL top panel, pp. 377–378](https://cdn.inmusicbrands.com/Software/37/MPC%20Live%20III%2C%20MPC%20XL%20-%20User%20Guide%20-%20v3.7.pdf#page=378)

## Native page latency

Use the [expanded tree of the entering tab](skin-host-behaviour.md#tab-switch-cost-follows-the-tab-entered-not-the-other-tabs-key-61) to estimate layout cost. Same-binary case comparisons and frame captures: `key61-inactive-tab-cost` and `key61-osc-pattern`. Shared canvas and duplicate filmstrip results: [m-131](../measurements/README.md#m-131). Native poll cost: [m-132](../measurements/README.md#m-132). First stable image measures arrival by an upper bound; unchanged or transparent widgets cannot reveal instantiation time.

Meter works for slow host-owned readouts; the GPU supplies moving plots and playhead cues.

The developer installer uses the MPC's BusyBox `stat` to report available blocks and inodes on the Key 61 and XL filmstrip filesystems. It stops acvs, removes only regular `temp_*.img` files, then requires at least 5% of blocks and 1% of inodes available before activating a package. An unverifiable preflight leaves the host running; a failed check after cleanup restarts the previous installation without replacing it. The thresholds are a development guard, not a measured host minimum.

Osc A–D and Noise use darker marker pairs in the static host picture (same geometry, exact colour matching; the layout JSON, C++ detector and XL shim agree).

### Host picture cache

The host writes every scaled skin picture to `/var/tmp/filmstrips/temp_<time in hex>.img` under a new name at every start and removes none. It maps none of them, but it reads them when a page is opened for the first time: with the files of the running host removed, no page that was not open before shows its markers. With the folder full (XL, a 2 MB tmpfs over it) the host writes empty files: the controls show, the markers are black, the status says `no view on screen` and no curve is drawn; free space does not bring the loaded pages back. The plugin therefore removes the files of earlier runs when it is loaded (`shell-mpc/host_image_cache.h`). [Platform cache observations](platform-key61.md#device-notes) describe the Key 61 disk cache.

## Cached GPU frame scratch

The GPU helper retains the cell plan, layer keys, damage boxes and partial-paint history scratch across pictures. An unchanged layer is matched by a linear prefix pass without allocating the old-cell match table. Changed cells use the existing greedy match for the remaining suffix; duplicate keys are consumed once. Invalid plans clear their logical state without releasing their storage. This removes allocation work on steady frames. A picture drawn whole without cells, or under another clip, counts as changed everywhere in the history: without that the older back buffers keep what only that picture had. The loading pill is a live op at the end of the picture, not a cell.

## Navigation, recall and input revisions

Voice and Filter use `PresetCellBank` in `shell-mpc/native_fx_cells.h`. Its publication tags live cells with a preset generation. The writer posts only to a reported revision, and the overlay checks the generation, revision and target again when consuming the edit. A second input that returns to the displayed value supersedes a pending edit. Momentary actions retain the press when the host sends the release.

An inactive Filter dial stores its read-only source in the cell revision with a negative edit target. Value, text and parameter properties use the same source. Switching the source forces a report even at equal normalized values. The Voice step keys in `native_voice_controls.h` supply the overlay rows and the resolved engine targets. The overlay consumes shown-cell edits after publishing the selection. A row or step switch therefore expires queued writes, including an away-and-back change. The list selector retains only a preset-tagged choice when the popup hides the page. A callback that first arrives after a complete rebind has no host-provided gesture identifier. The tests in `choice_list_host` cover editor-side binding and queue transitions.

Build the initial compact native bindings before exposing an instance to the host. Preset and project restoration publish current read-only values without arming input. `QBindingRestore` retires the previous map; Q-Link and pending virtual writes wait for the complete map of the restored view. `play_restore_host` verifies host echo ordering and identical chunk bytes.

Every control of an oscillator detail page has its own value and state slot (`shell-mpc/ui/osc_detail_layout.h`). Queued writes stay revision-checked by the detail bank. The binding contract is covered by `views_host`.

Reporting live values and requesting host metadata are separate. The queue coalesces metadata requests: `requestNativeControlNames()` and `requestProxyNames()` record the display tick and wake the display thread, and `flushProxyNames()` sends one refresh in the display tick after the one that raised the request (no timer). Q values publish immediately, and a view change sets `statusDue_` for immediate status output. Tests: `play_env_lfo_host --cold-play`, `--native-root-paint`; per-view tab policies are in the [screen documentation](../ui-components/screens/README.md).

A recall writes the parameters first and publishes the matching content after decoding. `IInstance::stateTransition` is odd in between. The controller still updates the view but draws nothing until an update has read one complete state, so all graphs of a page change in the same picture. The plane keeps the previous picture of the same page and instance; a page without one stays off. `ViewInput::freshState` makes the first complete update rebuild the scene without waiting for the scheduler.

A display calculation accepts the new content identity only when it finishes; budget deferral leaves it pending. The controller reads the immutable oscillator analysis paired with the published state. On recall, the powered OSC root can retain its detail if the type is unchanged, and an active PZ editor reloads saved points instead of committing its previous draft. LFO takes the new points and grid; FX selects the new rack if its previous module selection is stale. Input is validated against the current preset, source, view and binding revision. A stale release must not edit the recalled preset. Evidence: `views_host`, `osc_page_host`, `fx_native_ui_host`, `controller_host`.

## Overlay scheduling, scene reuse and loader pill

`ResourceScheduler` (`shell-mpc/overlay/resource_scheduler.h`) throttles background and display work across `Active`, `Loading` and `Idle` states. `SceneBuilder::copyFrom()` (`shell-mpc/overlay/gpu/scene.h`) reuses the last built scene in `describe()` without rebuilding geometry.

`BasicPageView` (`OscPageUi`, `MixerUi`, `VoiceUi`) and `PlayView` use `bool`-returning `update()` dirty tracking so idle ticks skip scene rebuilds. `OverlayLoader` (`shell-mpc/ui/loader.h`) debounces the loading pill by 120 ms using theme tokens in `BasicPageView` and `PlayView`. A visible pill stays for at least half a sweep. During a recall the controller draws the pill over the kept picture (`Controller::drawOver`).

The first use of the GPU costs more than a picture: the buffers, their framebuffers, the layer textures and the driver's shader variants ([times](../measurements/README.md#m-1172)). The controller therefore warms a helper that is ready before a page of ours is on screen (`kMsgWarm`): it makes the buffers and draws once with every program while the plane is off. The plane update of the first picture takes whole refresh periods; a higher GPU clock does not shorten it ([m-1206](../measurements/README.md#m-1206)). The native window picture of the page covers that time, so no opaque layer may stand above it.

The first picture of a page waits for a GPU helper that is still starting, so no reduced CPU picture precedes it. The helper's start time-out ends the wait and the CPU draws. The helper pre-warms again after the last instance has closed.

A layer that fails is tried again. The first pause is twice the time an attempt needs to fail on an unreadable framebuffer, and it doubles up to five minutes. An exhausted GPU helper gets one new start every five minutes. Meanwhile the oscillator message label on the Play and Osc pages shows `NO GRAPHICS:` and the reason (`IInstance::displayLayerOff`).

## Envelope graph

Play and the Envelope editor share the [Envelope graph](../ui-components/env-graph.md). The ruler skips the Sustain band. The Note Off guide marks the start of the displayed Release curve.

`ui_time_ruler_host` covers the graph's zoomed ruler, preservation of scale when a zoom starts from the filled picture, cross-unit reference geometry, cancellation, consecutive distinct handle taps and off-screen live dots.

## Oscillator waveform on the GPU overlay plane

Both MPC XL and MPC Key 61 retain the settled oscillator waveform on the hardware GPU overlay plane with no new submits while idle. The overlay never writes into the host's primary framebuffer (`plane 34`), avoiding scanout tearing when the host repaints continuously (such as during transport playback). Key 61 [m-176](../measurements/README.md#m-176) and [m-177](../measurements/README.md#m-177) cover sampled visibility on the retained GPU path.

The developer status report can also expose per-instance audio deadline counters and optional section timing; see [developer-only live diagnostics](../PERFORMANCE.md#developer-only-live-diagnostics). The optional native clip import reads on an instance-owned worker and applies its shape only in the matching editor context. GPU utilisation in that report is the device-wide devfreq load in the [Rockchip format](https://docs.armsom.org/armsom-sige7).

## Play output modulation

The oscillator TYPE selector reports the full [type order](../../shell-mpc/native_osc_controls.h) including Sub before the page binds. The ENV button opens the envelope page and has no value labels.

The Play route caption uses the seven [destination names](../../shell-mpc/native_osc_controls.h) for all four oscillators and Noise. Its host value is the destination index divided by `kLastRoute`. The popup gate `kChoiceListOpen` carries the three popup strings. The adjacent `kChoiceList` starts the binary list openers.

The overlay uses `oscmodel::layoutCompact` for the dial centres and `dial.vertical` for their diameter. Play requests the engine's LEVEL and PAN targets for A–D and LEVEL and FILTER for Noise alongside the waveform targets. It converts the selected source's base and live values from plain units to the native dial scale, draws the signed span from the editable base to the modulated value on LEVEL (left) and PAN or FILTER (right), and places the marker at the live endpoint. With no valid readout or with the source disabled, the dial has no live arc. [Play readout and drawing](../../shell-mpc/overlay/play_view.h)

The `views_host` regression sends engine readout through Play and checks the signed arcs, endpoint markers, the Osc A to Noise selection change and the missing-readout fallback.

## LFO controls

The point modulation panel uses the shared titled selector for MODULATE and SOURCE. The caption sits above the face. The list hit area spans the whole cell and both inactive twins use the same geometry. SOURCE uses the [host display callback](../../shell-mpc/synthyboy_mpc_param_text.inc) for the selected modulation source, including custom macro names, NONE and MIXED. A static `replacementStrings` table on this handle overrides that text on the MPC.

The standalone LFO bank holds a read-only PLAY layout on tab exit. The Play presentation pass seeds LFO 1 on startup and program or state changes, unless the active page has already published the current preset. The page and the display thread share the Play presentation lock for snapshots and publication. Host parameter reads and writes remain atomic. A new interactive revision wakes the display thread. It reports the dial values before the layout and arms only that revision. Capturing the new footer or page marker alone does not establish that the host has painted the dials.

The standalone LFO page consumes timing and view switches before its dials. A layout change invalidates pending writes from the previous layout, so a RATE edit queued with a switch to BPM leaves the stored Hz value intact. The point target (TIME, LEVEL, CURVE) and source popups keep the editor and its selection live while the host obscures the page markers.

## Custom LFO preview

The compact Play LFO and read-only previews feed the engine’s point evaluator from the current source snapshot. Only the ten standard LFO sources are signed in the snapshot. Random LFO X/Y already use the evaluator’s 0–1 domain. Without a snapshot, the preview shows the authored shape. The dedicated shape editor also shows the authored points. The engine uses one source-ID decoder for point time, level, curve and the start level, retaining the unipolar macro scale for all 16 macros.

## FX parameter models

The [FX display contract](../ui-components/fx-display.md) describes the static parameter models and their DSP verification. Read-only display state comes from the selected effect descriptor and the existing prepared content snapshot; drawing does not process audio or run a helper job.

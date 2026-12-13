# MPC display path

## Runtime ownership

The MPC instantiates TUI widgets, paints the skin and routes native input. SynthyBoy publishes parameter values, labels, layout state and Q-Link assignments. The plugin also builds scene data for live graphs, curves, spectra, cursors and custom editors. The per-architecture [GPU helper](../../shell-mpc/overlay/gpu-helper/main.cpp) renders those scenes with OpenGL ES on an independent DRM plane. The audio engine publishes readouts but does not draw. See the [display contract](../../shell-mpc/ui/AGENTS.md) and [per-screen bindings](../ui-components/screens/README.md).

The helper compiles its shared programs and uploads the SDF atlas at context creation. It reuses layer textures, tracks cell damage and draws the page's contiguous live pass after static cells. Native control apertures remain clear even when the overlay draws a fallback ground. The static/live split reduces repainted pixels during Filter drag ([Key 61 m-074](../measurements/README.md#m-074), [XL m-075](../measurements/README.md#m-075)). Supported EGL damage reporting is covered by [m-076](../measurements/README.md#m-076). The helper passes an EGL native fence as `IN_FENCE_FD` on a compatible DRM atomic plane, with blocking `glFinish` and legacy presentation available when needed ([m-070](../measurements/README.md#m-070), [m-071](../measurements/README.md#m-071)). The Key 61 GPU clock guard has [m-072](../measurements/README.md#m-072) as its load evidence.

The animation cache keeps static curves while cursors and live marks redraw. Standard LFO submissions stop after the cursor clears at rest. RND holds its last trace through missing data and until the next note; changing the preset or RND selection clears its history. Distortion live marks render after the cached transfer curve, which invalidates on DRIVE changes. A FRAME-only oscillator edit reuses backing frames; source, content, detail, warp or morph changes invalidate them. Sub and non-wavetable types skip the harmonic spectrum they do not display. Interactive Play reuses its visible LFO samples. Host fixture evidence: `mac-lfo-fx-animation`, `mac-playosc-update` in the local performance evidence directory.

## Host mapping and independent presentation

On XL, the MPC main thread issues event-driven atomic frame commits with `DRM_MODE_PAGE_FLIP_EVENT`; cursor commits use `DRM_MODE_ATOMIC_NONBLOCK`. Frame commits can block on vsync and stop when the screen is idle, so the helper presents animation independently. The tested host topology uses primary plane 34 and plane 40 for its pointer, even with no visible pointer. The helper excludes plane 40 on that topology. Key 61 has primary 33 and a separate cursor plane 35. The host primary buffer is opaque XR24 on both, so a hole in a native skin cannot show a plane behind it. Key 61 stacking is fixed, while the tested XL exposes `zpos`, alpha and blend properties. Evidence: commit and plane traces in `xl-commit-shim` and `native-bg-xl`; source: [GPU helper](../../shell-mpc/overlay/gpu-helper/main.cpp).

A plane has one presenter. For scanout capture, resolve FB_ID to its current buffer for each sample or verify its backing identity. DRM can reuse an FB_ID after a prior import is freed. On the observed rotated 800 × 1280 panels, UI coordinates map to `(799 - y, x)` on XL and `(y, 1279 - x)` on Key 61.

A development-only XL commit shim can withdraw the plugin plane in a host frame commit on a marker mismatch. The helper honors the guard and awaits fresh page confirmation before resuming the plane. The shim uses a fixed-size framebuffer mapping cache and evicts mappings when the host removes the framebuffer. Normal packages use the plugin's detector and helper independently of this tool.

## Page detection, handoff and standby

The public [MPC SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk/tree/main/docs) documents `tabName`, `TabLimited` and `Local` as skin fields, not as plugin tab-change events. [Overlay layout](../../shell-mpc/overlay/overlay_layout.json) defines the page marks, instance marks, origin and drawing regions; the detector reads page identity and background sentinels in the same primary scanout frame.

On an eligible Play/Macros touch on XL, `Controller::nativeTabTouch` can withdraw the foreground plane before the MPC swaps the native tab. Release outside, ignored switches and lost-release recovery return to a confirmed source. Other navigation uses the normal detector. `page_view_host` covers both directions, cancellation and an unknown host screen.

The detector keeps the last confirmed awake marker patches, then matches both page markers and the instance through blur or dim. It does not accept a dark frame without the known marks. Native masks and layered fallbacks keep the active widget apertures clear. `page_detector_host`, `standby_host` and `views_host` cover repaint, wrong instance and editor fallback. Device captures confirm graphics across standby and wake in the tested Key 61 views, including Osc details, LFO Shape Editor, Filter PZ and FX.

The default SDK keypad and host menu decks cover markers; the detector disarms the overlay input until the page returns. The XL preset drawer and plug-in modal blur and dim their surroundings and hide the foreground; the browser, mixer and transport drawers differ. Matcher evidence: `popup3/`. Mixer PEEK uses a cached separable GPU blur or a radius-4 CPU box fallback, with the frozen backdrop at 20% brightness. [Native text entry](native-text-entry.md) owns the factory keypad, declared string handle and return path.

For the Key 61 Q-Link status drawer, the optional optical keyer reads the setting through [`qlink_setting.h`](../../shell-mpc/overlay/qlink_setting.h). Explicit Off disables keying; unknown keeps the detector available. See [the device setting](../usermanual/INSTALL.md#key-61-switch-off-the-q-link-status-pop-up).

## Hardware generation Q-Link frame visual policy (measured source and test facts)

See [editor rules](../../shell-mpc/ui/AGENTS.md#rules-that-must-hold) and [player controls](../usermanual/en/controls.md#q-link-knobs). `q_visual_policy_gen1_host` verifies one bank frame, one unnumbered marker and no chips for the four-knob case, and no drawing at Gen 1 wide-device runtime. `q_visual_policy_gen2_host` verifies the compile-time frameless case; both tests check routing. The XL's 4 × 4 SDK notation describes the virtual grid rather than the physical encoder strip. [Akai MPC XL top panel, pp. 377–378](https://cdn.inmusicbrands.com/Software/37/MPC%20Live%20III%2C%20MPC%20XL%20-%20User%20Guide%20-%20v3.7.pdf#page=378)

## Native page latency

The MPC builds the entering tab including gated descendants. Count expanded `repeats`. An inactive tab's tree did not affect the measured transition between other views. Same-binary case comparisons and frame captures: `key61-inactive-tab-cost` and `key61-osc-pattern`. Shared canvas and duplicate filmstrip results: [m-131](../measurements/README.md#m-131). Native poll cost: [m-132](../measurements/README.md#m-132). First stable image measures arrival by an upper bound; unchanged or transparent widgets cannot reveal instantiation time.

The Meter probe updated visible widgets more often on XL than on Key 61 and stopped on another page. Plots bound to the tested `Info` and `Parameter` handles stayed blank on Key 61, but a Meter with `Parameter/Named/<name>` or `Parameter <index>` worked. Evidence: the `flipwatch` and `k61-trial` probes. Meter works for slow host-owned readouts; the GPU supplies moving plots and playhead cues.

The host loads decoded filmstrip images into its heap. XL read-only mapping and FD checks showed no mapping of `/var/tmp/filmstrips`; modifying those files does not change the loaded skin. [Platform cache observations](platform-key61.md#device-notes) describe the Key 61 disk cache.

## Navigation, recall and input revisions

Build the initial compact native bindings before exposing an instance to the host. Preset and project restoration publish current read-only values without arming input. `QBindingRestore` retires the previous map; Q-Link and pending virtual writes wait for the complete map of the restored view. `play_restore_host` verifies host echo ordering and identical chunk bytes.

Reporting live values and requesting host metadata are separate. The queue coalesces metadata requests after native controls have a paint window. `requestProxyNames()` and `flushProxyNames()` debounce from the latest request within a bounded maximum. Q values publish immediately, and a view change sets `statusDue_` for immediate status output. Tests: `play_env_lfo_host --cold-play`, `--native-root-paint`; per-view tab policies are in the [screen documentation](../ui-components/screens/README.md).

A display calculation accepts the new content identity only when it finishes; budget deferral leaves it pending. The controller reads the immutable oscillator analysis paired with the published state. On recall, the powered OSC root can retain its detail if the type is unchanged, and an active PZ editor reloads saved points instead of committing its previous draft. LFO takes the new points and grid; FX selects the new rack if its previous module selection is stale. Input is validated against the current preset, source, view and binding revision. A stale release must not edit the recalled preset. Evidence: `views_host`, `osc_page_host`, `fx_native_ui_host`, `controller_host`.

## Oscillator waveform static-in-host-primary and GPU handoff

The standalone native OSC root can transfer its settled waveform to a verified writable host framebuffer on XL. The region excludes native controls, markings, titles and modal/picker areas. It requires the live native-background sentinel. Unsupported buffer formats or failures keep the GPU plane available.

1. `OscPageUi::staticTransferSpec` permits a valid root wave that is settled, with no modal, keypad, open list or loading message. `RestKeeper` waits for presentation of the final GPU scene, verifies page and instance in each target framebuffer, blends the static region and keeps the scene as a bridge. The Key 61 uses the retained GPU picture instead of writing to the host primary.
2. While resting, the keeper detects newly painted buffers and checks identity before any write. Blurred standby can reuse a verified static picture; a darkened picture takes the GPU dim path.
3. Wake submits the bridge scene before thawing the OSC animation. Host pixels are restored only after the bridge presents, and only in verified buffers that still match the baked content.

`rest_bake_host`, `rest_keeper_host`, `gpu_backend_host` and `osc_wave_handoff_host` exercise continuity, delayed acknowledgement, failure and modal isolation. XL captures in the `xl-t346-wave-handoff` evidence confirm the static waveform with the plane off and takeover during the POWER and 2D–STACK–2D round trips. Key 61 [m-176](../measurements/README.md#m-176) and [m-177](../measurements/README.md#m-177) cover sampled visibility and the retained GPU path; intervals between samples remain unverified. Historical blank samples are preserved in [m-175](../measurements/README.md#m-175).

# Host behaviour of skins seen on the devices

Device observations are model-specific. SDK references describe documented behaviour. Hypotheses remain unverified.

## Input during a binding change

ENV, Mod, LFO, oscillator settings and Filter compare a native write and queue it against the same cell revision or LFO publication. An FX list choice can survive the panel closing and reopening with the same target, source and kind. A different binding discards the choice.

A VST2 write arriving after the new binding has been announced carries only the host index and value. Replaying a previous value at that point also describes a valid new edit. To investigate a suspected replay, enable `host-edit=info` in a developer build and compare the input target or LFO revision with the gesture and the resulting engine values. Input records precede queue acceptance.

## Host list (MenuOverlay): the popup container

Oscillator detail menus use `oscDetailHandle` for both host ranges. Sample Region MODE reads the same target from its menu and its value cell.

The [shared list contract](../../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#lists) uses the host `MenuOverlay` popup (`nativeListOverlay`) with plugin-defined rows for every list.

- FACT (Key 61): a left-drawer list opened by a stock selector (`Show Overlay` on `Mouse Down` / `Enter Pressed`): a row tap only moves the host check mark; the tap on the list header applies the choice and closes. A tap outside does not close.
- FACT: the skin action triggers are only `Mouse Down`, `Double Click`, `Enter Pressed` (SDK `ui-reference.md`); there is no `Mouse Up`, so the order of a choice write and a `Focus Lost` cannot be controlled. A `Mouse Down -> Focus Lost` on the rows closes the list on one tap but the selection is NOT applied.
- FACT (SDK `ui-reference.md` 6.10 + our validator): `Focus Lost` exists only in an overlay widget's OWN `actions`; a definition-level action may only use `Show Overlay`, `Toggle Switch`, `Q-Link`. A plugin-driven leaf row cannot carry a `Focus Lost`.
- Rule, list openers: an opener handle is never stored and reads 0; after every opener write the plugin also reports it to the host as 0 (`choiceOpenerRearm`, `shell-mpc/synthyboy_mpc_native_report.inc`), so an action that toggles the host's copy (Enter on the cell, `Toggle Switch`) writes 1 again the next time. Not seen on a device.
- FACT (XL): the plugin cannot close a host popup: reporting its handle as 0 does not close it; it closes at a tap beside it, and only when the handle its `MenuOverlay` is bound to has a `replacementStrings` entry. A tap INSIDE the host drawer does not close it even when the rows ignore mouse presses.
- FACT (Key 61): while a host popup is open the host delivers no data-wheel turns or dial pushes to the plugin (neither to the popup's handle nor to any row bound to a focusable component).
- FACT (XL): the title bar of a host popup shows the name the host cached before the plugin changed it (a dynamic title does not work).
- FACT (XL): a tap on the Play ENV or LFO selector above the inner hit button can still trigger the cell's `Show Overlay` action. The drawer opens with no rows because the button did not write the opener. The shared Selector makes the hit button cover the entire cell, including the caption and face padding.
- FACT (Key 61 and XL): the host does not run the `Show Overlay` action of a definition that is instanced INSIDE an instance with `acceptsHWFocus: Yes`. The WARP 1 and WARP 2 type fields held their opener (`nativeListTrigger`) inside the panel (`oscPanelWarp_302`, itself a focus stop): a tap wrote the opener handle, the plugin filled the list, and no drawer came up, so the session ended by the guard. With the opener as its own component next to the panel (the shape of the VOICES field) the drawer opens. Rule in use: an opener is its own focus stop and never sits inside one (`scripts/skin-overlay-depth.py --under-focus-stop`, test `scripts/tests/test_skin_overlay_openers.py`).
- Consequence: the plugin closes the popup itself with ONE tap injected beside the drawer into the touch screen's own node (`shell-mpc/host_popup_close.h`, `overlay/touch_linux.h`). The host has no close for a plugin (SDK `ui-reference.md` names none; community notes: only a tap beside the drawer or Focus Lost closes it), so the point is the middle of the screen strip right of the 426 px drawer, computed from the panel size, and the finger uses the touch device's last multi-touch slot (EVIOCGABS ABS_MT_SLOT maximum, Linux multi-touch protocol B) so a real finger in the lowest free slot is not overwritten, and sees the popup end by the page markers going and returning (guard 1500 ms when they never go). One `Show Overlay` on `Mouse Down` and on `Enter Pressed` opens it from a touch and from the Enter key (SDK `ui-reference.md` action table: `Enter Pressed` fires when the component has hardware focus and the Enter key / data-wheel push is pressed). The reader matches the injected tracking ID and lift in that slot, retaining the selected slot across reports when Linux omits a repeated slot event. Other contacts still reach the decoder. Verify closing separately on Key 61 and XL.

LFO and RND use the shared first free row for ADD SOURCE and ADD TARGET. The button opens the overlay and the host write selects the internal picker slot (`nativeWriteModTargets`). Only the final page offers the action when capacity remains.

Oscillator control modulations use the same native page for empty and populated route lists. **ADD SOURCE** uses the skin's `Show Overlay` action. The oscillator publishes the grouped sources in response to that opener. The skin positions the button using the native row gate, which is zero when the matrix is full or the current page precedes the last route.

With an LFO point target bound, the host may cover the editor before MODULATE reaches the plugin. The overlay suspends drawing and input for up to one page detection period while awaiting the opener. A published request transfers control to the popup. A different page, instance or expired wait follows the ordinary page exit path.

After the closing tap, the popup keeps the same instance’s editor stack until page markers return or the popup guard expires. During dismissal it stops updating the covered page even if the last row still publishes a visible list. Marker checks determine when to release the stack. A changed instance generation cannot inherit the stack.

On Play the fourth Q-Link bank leaves its second knob unassigned when the selected source is off. A delayed turn also checks the live source power before writing oscillator routing or Noise FILTER. Noise SOUND and FILTER target the generator. Once Sample has a usable file, a queued Q-Link turn on either field is ignored. A missing file keeps the generator active.

## Host list: who draws the names
- FACT (Key 61, the list probe): the PLAY OSC list shows the rows "Sub", "Oscillator A", "Oscillator B", "Oscillator C", "Noise". These are the texts of our own `Label` components inside the overlay definition `oscNativeSourceChoices` (from skin/defs_play.json, no longer in the skin); the `replacementStrings` entry of the same parameter says "Osc A" .. "Osc C", which does not appear. The host draws the left drawer, the header (the parameter name) and the check mark of the current row; the item names come only from the definition's own rows.
- FACT (community, measured on a device, open-mpc `docs/NOTES.md` "Native picker (menu overlay): not available to VST2"; `docs/SDK-PORTING.md`): the native `MenuOverlay` / `ComboBox` opens EMPTY for an external VST2 parameter, also with `replacementStrings` and with a `.vstxml`. The SDK text (`ui-reference.md` 3.3, 6.11: "a full-screen list of the parameter's choices") is wrong for a third-party plugin.
- Consequence: a host list would need one row per option inside the overlay definition (a `Label` with the name and a radio `Button`, handle Data, buttonId k, numButtonsInGroup N, Instant, at y 110 + 80 k, 80 px high, x 0..426; room for 8 rows). A bare MenuOverlay shows an empty drawer. Whether the host scrolls more than 8 rows is NOT measured.
SynthyBoy supplies the paged rows. A single tap on a leaf selects it and requests dismissal as described [above](#host-list-menuoverlay-the-popup-container).

## Lists of dynamic names (file browsers, source of a new modulation)
Oscillator browsers and modulation sources share Buttons, Value Labels and PREVIOUS / NEXT controls. The host refreshes the displayed names when the row codes change. [The list driver](../../shell-mpc/native_choice_list.h) uses ten rows at the root and nine choices below the back arrow on deeper pages (`modboard::rowsPerPage`).

## TextEditOverlay
See [host text paths](native-text-entry.md#host-text-paths-to-a-third-party-vst2) for the XL setter limitation, SDK evidence and Key 61 uncertainty.

## Mixer number fields
The PAN and send rows use SDK 6.2 `ValueSlider` with vertical drag. An inactive source shows a passive value label. Both states hide invalid handles. Hardware confirmation is pending.

## A skin change that froze the host on project load
- FACT (XL, Key 61): a skin that differed from a working one only in the Mixer strip labels (a `value` Label of `mixerDestination56` became the shared type `sharedNativeLabel459` with `showWhenDataModelInvalid` "Hide" -> "Show", plus changed Mixer tab text styles) froze the XL project load at the progress dialog "Loading Track Outputs 31/32" (18 %, identical frames 15 s apart; `xl-project-load-freeze-progress-18pct.png`) and the Key 61 rebooted (uptime 1 min after the install). The same skin without that change loads fine.
- HYPOTHESIS: the "Show" value for an invalid data model, or the order/reference of the shared label definition, is the trigger. Not isolated yet. Rule: compare the TUI.json by definition key against the last working skin before an install; install on the Key 61 first.

## Tab background
- SDK `ui-reference.md` 4.3 `backgroundData`: the `colour` is filled first, the `image` (if any) is drawn over it; `colour: "0", image: ""` is transparent; a tab root normally sets an explicit colour. A plain colour needs no bitmap.
- All 37 tabs use `colour ff090d19` with an empty image. The Key 61 comparison kept 468 component definitions unchanged. Env 1 and Mix matched the shared bitmap on Osc A and Play (RGB 9,13,25), including project load and marker detection. The bitmap had an `ff1e1d1e` fallback and cost 3,292 bytes on disk but 3.2 MB decoded (1280 × 628 RGBA).
- FACT: the background sentinel of a tab (`Overlay Background Sentinel <view>`, a 5 x 5 square) proves that the host drew the tab background: the plugin compares the framebuffer pixel with `sentinelRgb` of `kBackgroundTabs` (`shell-mpc/overlay/backgrounds_manifest.h`). The page itself is identified by the marker pictures, so the picture name carries no information: the skin holds ONE picture per colour, `sentinel_<rrggbb>.png` (11 pictures for the 37 tabs), drawn and positioned by `components/native/tabs/tabs.py` from the manifest, outside the route hit area on oscillator tabs; `scripts/tests/test_skin_sync.py` checks every tab against it.

## Timing habits of the community plugins (from their sources)
- Parameter 0 is nudged by the host on every prepare, so a momentary or stepper control bound there fires only after about 40-50 ms of stable value. SynthyBoy therefore keeps host parameter 0 as a reserved switch that ignores writes and always reads zero (`HOST_RESERVED` in `shell-mpc/host_list.inc`); the real parameters start at host index 1.
- A tap on a lit toggle arrives as two events about 130 ms apart: the ports ignore events within about 300 ms of each other.
- Text parameters are int parameters whose value text is the display; the host re-reads the text only when the VALUE changes, so a counter is flipped and the display refresh is requested once per pass.
- UI-only parameters (picture selectors, highlights) sit last in the table and are not automatable, so they never reach the engine.

## Capture facts used by the tools
Composite the primary plane and the overlay. Key 61 showed overlay plane 38 (AR24, rotated 800 × 1280) and XL plane 46 (`pgrab`). Probe DRM cards unless explicitly pinned. XL used card0, while Key 61 moved from card1 to card0 after reboot.

## importFiles: the skin in several files

Sources: SDK = the MPC plugin SDK `docs/ui-reference.md`; DEVICE = a factory file read on the XL; MEASURED = a trial skin in the real plugin folder on the Key 61, and the full split skin on the Key 61 and the XL.

Layout in use: `TUI.json` keeps `pageData.tabs`, `info`, `replacementStrings` and the 37 tab entries; the definitions live in 13 import files in the skin ROOT, in the wrapped factory shape, listed flat in `importFiles` (one level, no nesting), with version-2 relative paths, globally unique keys and the PNGs next to `TUI.json`. `scripts/validate_synthyboy_skin.py` merges `TUI.json` with its `importFiles` as the host does and rejects a missing, nested, non-flat or unwrapped import file and a `skin/defs_*.json` that is not listed. The layout of the skin: [docs/MPC.md](../MPC.md), skin section; the screens: [docs/ui-components/screens/README.md](../ui-components/screens/README.md).

- Path rule (SDK `ui-reference.md:300-301`): `componentDefinitions.version` 2 resolves `importFiles` relative to the folder of the file that holds the list; version 1 relative to an internal MPC folder. DEVICE: the stock skins import with relative `../../` paths (`../../Generic/Generic Knob Overlay.json`, `../../AIR Components/AIR Generic Components.json` and others). MEASURED: a relative path resolves in a third-party plugin folder too.
- Absolute paths are not usable: the plugin folder differs between the two devices (`/nvme/VST2 Plugins/` on the XL, `/sdcard/VST2 Plugins/` on the Key 61), and Open MPC only shows absolute paths into the factory `/usr/share/Akai/Content/Synths/` (Open MPC `docs/NOTES.md:50-51`).
- File shape: MEASURED, the wrapped shape `{"componentDefinitions": {"version": 2, "importFiles": [...], "localComponentDefinitions": [...]}}` resolves its definitions; this is the shape of the factory shared files (DEVICE). The unwrapped shape the SDK text describes (section 3.2: `version`, `importFiles`, `localComponentDefinitions` at the top level) did NOT resolve.
- Content of an imported file: component definitions only. `pageData.tabs`, `replacementStrings` and `info` are `pageData` keys (SDK `ui-reference.md:278-283`) and stay in `TUI.json`: one `tabs` array, at most 32 tabs and 8 sub-tabs per key (`ui-reference.md:419-421`). A tab names its root component by `componentName` (`ui-reference.md:413`), so the tab BODY can live in an imported file (MEASURED); the tab entry cannot. `PartialDescription` (one tab repeated by parameter offset, `ui-reference.md:359-366`) is not a split mechanism.
- Images in an imported file resolve relative to THAT file's folder (SDK `ui-reference.md:310, 2192-2194`; MEASURED: a file in the skin root drew its 43 definitions with their images, the same file in a subfolder resolved the definitions and showed no images). So the import files stay in the skin root while the PNGs are there.
- Names: a local definition wins over an imported one of the same key; between two imports the winner is undefined (SDK `ui-reference.md:304-306`). Every key is unique across all files.
- Nesting: the SDK says imports load recursively (`ui-reference.md:301`), and the factory `AKAI Generic Components.json` imports the Generic Menu and Knob Overlay files (DEVICE). Cycle behaviour is undocumented.
- Failure modes: a missing import is silent and contributes nothing (SDK `ui-reference.md:94, 301`): the tab whose `componentName` lives in it is blank, a type defined in it draws nothing (`ui-reference.md:92`). A `TUI.json` that fails to parse leaves the plugin with no tabs and no default skin (`ui-reference.md:91, 96-98`); for a broken imported file the SDK is silent. Paths are case-exact; the load order across files is undocumented.
- No source or measurement describes: nesting in a third-party skin, the local-wins rule in a third-party skin, a `..` image path, the load time of a split skin against a single file.

The 539-definition split-skin probe rendered Play on both models and LFO 1 on Key 61. The SDK's `tools/validate.py` reads only TUI.json, so use the project validator for import coverage.

## Visibility gates: IndexedEnabling and RangedEnabling, never NonZero

- SOURCE: `NonZero/Parameter N` is documented (SDK `ui-reference.md` 7.2, 7.4) but hides nothing on devices: Live III, and a Key 37 on MPC OS 3.10.1.12, in the hub's `Show` shape and in the SDK recipe's `Hide` shape, while `IndexedEnabling/1/2/Parameter 8` hid and showed correctly in both (Open MPC `docs/SDK-PORTING.md` "Where we differ" row 51 and section 10; `docs/NOTES.md` "SDK claims re-tested on a Key 37"). `IndexedEnabling/<i>/<n>/Parameter k` and `RangedEnabling/<min>/<max>/<n>/Parameter k` work for VST2 parameters: the host computes the step index from the skin's `n` and the normalised value; `n` is the number of steps of the handle (`ui-reference.md` 7.4; Open MPC `docs/NOTES.md` "Conditional visibility works for VST2 params: IndexedEnabling"; `docs/SDK-PORTING.md` section 12 for `RangedEnabling`).
- Key 61 probes on Parameters 3588, 3590 and 3584 kept `NonZero` true with the list open and closed. `IndexedEnabling/0/2/Parameter 3588` correctly detected the closed state.
- OWN (MPC XL, FX panel): `RangedEnabling/3/3/4/Parameter N` stayed closed while the plugin reported the value 1 for the handle (integer range 0..3), and `RangedEnabling/2/3/4/Parameter N` of the same handle was open at the same moment. Rule in use: a gate that must open for the largest value of a count handle is not written on the top step of the handle; the handle gets one step more than its largest value (`fxheader::State::kTabCountTop`, the tab gates are `RangedEnabling/<i>/4/5/Parameter N`). A gate on ONE step is written `IndexedEnabling/<i>/<n>/Parameter N` (`host_params.steps_gate`; `scripts/validate_synthyboy_skin.py` rejects `RangedEnabling` with min equal to max).
- Rule in use: the skin has no `NonZero/` handle (`scripts/validate_synthyboy_skin.py` rejects it, and `schemas/skin-tui.schema.json` does not list it). A "not zero" gate on a stepped handle is `RangedEnabling/1/<last>/<steps>/Parameter N` (`osc::Visibility` 3 steps, `osc::SettingsView` 9, `oscdetail::Frame` 6, the kind cells of the oscillator detail 22, the page gate of the target editor 4); a gate on an on/off handle is `IndexedEnabling/1/2/`.
- A cell that belongs to a text line is gated by a plugin-published presence handle that is exactly 0 or 1 (`nativeui::kTextGate` .. `+ 11`: the Targets and detail keylines, the Mod matrix title, the detail graph frame, the NOTE / VELO used-by dots), `IndexedEnabling/1/2/Parameter <gate>`. The text line itself publishes a changing fraction in (0, 1] (the host re-reads text only when the value changes) and is never a gate.

- On MPC XL the LFO timing selector uses `kLfoBase + 21`. Hz, BPM, Dotted, Triplet and Key each highlighted their own label and matched the engine in [m-791](../measurements/README.md#m-791).

## Choice list cache, opener storm guard and dropdown focus rings

`ChoiceListCache` (`shell-mpc/choice_list_cache.h`) maintains a canonical LRU cache of built choice-list item tables shared across screens and slots (`OscRouting`, `WarpType`, `FilterStyle`, `ModSource`, `ModDest`, `EngineParam`).

A unified opener storm guard (`tryRequestScreenList()` and the active-slot guard in `openNativeChoice()`) prevents repeated Data Dial turns on focused dropdowns from spamming list requests.

Generated `selector.skin_list_cells` dropdowns (`components/native/selector/selector.py`) and `nativeListTrigger` (`components/native/choice_list/choice_list.py`) enable `WhenFocussed` `Focus` rings by default.

## Shared modulation route captions

Removing a route invalidates pending row gestures before the remaining routes shift up. The shared editor republishes row captions, counts and add controls together. Removing the last oscillator route leaves **BACK** and **ADD SOURCE** available.

Targets and Control Modulations both show the route caption via a native Value Label, bound to a dedicated revisioned text handle for each row. This avoids cached parameter names and the former Targets-only visibility gate. The source/destination text is copied from the shared row model, refreshed on rebind and cleared when the view is hidden; amount and gestures keep their existing handles.

## Picture and filmstrip size

- SOURCE: no picture taller or wider than 16384 px (Open MPC `docs/PORTING.md` section 3 checklist; `docs/NOTES.md` "Knob filmstrips over 16384 px drift as they turn": a 21760 px knob strip drifts, 16128 px is fine). Slider and meter strips over 12288 px are drawn wrongly (`docs/NOTES.md` "reported by other forks"; open-mpc-org `plugin-manager/DESIGN.md` "Safety"). Not described by any source: the limits on the XL, and whether the boundary is height, width or pixel count.
- Rule in use: `scripts/validate_synthyboy_skin.py` errors on a picture over 16384 px in either direction and on an `Image` `FilmStrip` over 12288 px, and warns on a `Knob` strip over 16128 px. The tallest strip of the skin is `glide_curve_33f_228x244.png` (8052 px).

## KnobOverlay is the number overlay

- SOURCE: SDK `ui-reference.md` 6.10 documents `KnobOverlay` as the large value editor (`overlayType`, `scaleType`, `polarityType`, `showMinusSign`, `Focus Lost` action, `handleName` `Data`) and marks it well-trodden. The community plugins that run on the hardware (VADER, DX7, Model-72) open it on a double tap and on Enter for a precise value (`Show Overlay` with `knob overlay`). `NumericOverlay` (6.12) is marked less tested, and no source reports a keypad that delivers a typed value to an external VST2 parameter.
- Rule in use: the number cells open the local component `fx editor number menu` (a full-screen `KnobOverlay`, `Knob With Header`, `Linear`, `components/style.py` `NUMBER_POPUP`) with `Show Overlay`. The XL shows the overlay with the parameter name and its current value.
- Observation (XL, `NumericOverlay`): the host keypad opened at 0 for a field that held -4 and wrote the minimum for every typed value (Osc TUNE OCT and SEM), so typed entry is not used.
- Styles (SDK 6.10, `overlayType` and `polarityType` are the only difference between the definitions): `Knob With Header` for the number cells; measured on the XL: `Bipolar` on the Osc TUNE fields draws no arc at 0 and an arc from the centre once the value moves; `HorizontalBarSlider` on the ENV dials (`fx editor number menu hbar`, `hbar bipolar` for the curve dials) and a fader overlay on the LFO dials (`fader generic`, `fader minimal`) draw the parameter name, the value and the control. `Slider` drew an empty screen on the Filter cutoff dial. Not yet measured: `FaderCapMidi`, `FaderCapVolume` and `FaderThresholdArrow` on the LFO fields.

## Tab switch cost follows the tab entered, not the other tabs (Key 61)

- Measured: Env 1 <-> LFO 1 takes the same time (0.42-0.50 s / 0.31-0.41 s) whether the Osc tab is full (about 2600 expanded nodes) or has its two big layers emptied, so a plugin-wide cache or a smaller tree in OTHER tabs does not speed a switch; only the tree of the tab being entered does.
- The cost of entering a tab is the host building its expanded tree: closed (hidden) layers count in full, and a definition with `"repeats": N` counts N times. The Osc tab: ~0.7 s of ~1.3 s was the closed Detail layer.
- A plugin-side state mirror (read-only cache on leaving a tab) only removes the blank first frame; it does not shorten the host's build.
- Open (no source, not measured): whether a skin mechanism exists that does not build the closed parts of a tab (`SubTab/N`, `PageIndex`, the `Local/.../layer` state): `Local` layer id other than `synthyboyWarpPage` is not proven (validator warning).

## One LFO page with a selector instead of LFO 1..10 sub-tabs (Key 61)

- LFO 1..10 are sub-tabs. The sub-tab switch settles in the same time for every step (m-029).
- A rebind inside one page is not reliably faster: the Play LFO dropdown (one page, controls re-bound to the chosen LFO) is faster in some switches and several times slower in others (m-030). A dial would repeat the rebind on every detent.
- Not measured: the rebind of the full LFO tab (more controls than the Play page); the cause of the slow switches of m-030.

## A Label drawn above a control takes its touch (Key 61)

- FACT (Key 61, MPC 3.10.1.12, finger): the Osc header cells TYPE, SOURCE, BROWSE and ROUTE did not react while the full-width `Native Osc Detail Title` Label of `oscScreenTop` (`140 4 1130 56`, `acceptsHWFocus: "No"`, no gate, empty text, later in paint order than the header) lay over them. After the Label took its presence gate (`IndexedEnabling/1/2/Parameter 3901`: exactly 1 while the title has text, 0 while empty) TYPE opens its list and the choice applies. A Label is a touch target for the host even when it shows no text and accepts no focus; a gated-off Label is not. POWER (x 83..123), outside the Label, was not on the fault list.
- Rule: a Label or Image that is later in paint order than an interactive control and overlaps it must be hidden by a gate whenever the control is usable (or be moved below the control in paint order). Text lines that own a keyline use their `Text Present` gate (`nativeui::kTextGate`).
- FACT (Key 61, Osc A Setup): the DETUNE MODE field (`676 134 140 56`) opened its list only from the right 28 px; a tap on the rest did nothing and no `Choice List` write reached the plugin. The block caption Labels `Native Osc Block 0..7` (`oscScreenTop`, `672 156 122 16` for block 1) were enabled in the Setup view (`RangedEnabling/3/5/6/Parameter 629`) with an empty text and took the touch. Each of them now also carries the presence gate of its text line (`IndexedEnabling/1/2/Parameter <Text Present 13..20>`, `nativeui::kTextGate + 12..19`).
- Method: a tap sweep along the field with the plugin status file (`choice_list_last_write`) read after each tap; the labels were found by listing every definition whose bounds hold the point (the skin source, not the device).
- FACT (same Key 61 probe): the focus chain alone did not restore the touch. Package `oschdr-focus-c33c2796` (header forms `ignoreMousePresses: true`, Osc header instances `acceptsHWFocus: "Children"`, action cells `"Yes"`, inner-Button cells and the ROUTE wrapper `"Children"`) with the Label still ungated: TYPE did not react.
- NOT MEASURED: the Label gate without the focus chain changes. Whether a header focus chain of its own (`ignoreMousePresses: false` forms, cells `"No"`, instance `"Yes"`) would also work under a gated Label is unknown. The chain in the skin is the one of the Voice header.
- XL: not checked yet.

## Identical input rectangles

`python3 scripts/check-skin-overlap.py skin/TUI.json --active` compares the expanded touch targets of each tab. The same check runs in the semantic skin validator. The shared paint-order walk resolves proportional bounds, repeated instances, handle remapping and ancestor gates. It includes buttons, draggable knobs, sliders and action definitions. A wrapper action and its own control count as one surface for that comparison. Images, labels, focus rings and non-draggable knob indicators stay outside this check. The separate passive-cover check applies to labels and images.

An `ERROR` means that two controls have the same box, their shared gate ranges intersect, and at least one control has no gate handle private to it. This includes an always-present input behind a gated input. Disjoint steps of the same handle and step count exclude a pair. When both sides depend on separate handles, the command prints `REVIEW` with the resolved gates. The plugin may keep those handles mutually exclusive. Verify the mode transition on the device before treating the pair as a collision. A static pass cannot prove the timing of those transitions.

`--stacks` is the source inventory of same-type siblings, including decoration. The normal geometry check finds partial overlaps. Regression cases for coincident input rectangles live in `scripts/tests/test_skin_active_overlap.py`.

## Actionless skin containers and touch

The SDK UI reference section 4.1 defines `ignoreMousePresses: true` as letting touches through the component. A wrapper that merely lays out child controls uses that setting. The skin validator checks actionless local definitions. A cell around one bound native Button, Knob, or Slider can own the interaction. The cell may include visual parts such as its focus outline, face, labels and panel fill. The separate paint-order check still catches a label or image that covers a usable control.

The validator preserves a named set of established composite touch surfaces. Their classifications describe the skin structure, without a new hardware test.

| Definitions | Why they are distinct from a layout wrapper |
| --- | --- |
| `voiceStepButtons`, `voiceStepValueButtons` | One step selection radio group in face and hit layers. |
| `oscWaveViewButtons`, `oscWaveViewHit` | One 2D/STACK radio group in face and hit layers. |
| `native keyboard overlay` | Modal keyboard with its own keys and close button. |
| `playSmoothDial`, `playSmoothReadout` | Play SMOOTH switch shares its cell with the active TIME dial or its inactive readout. |
| `macroCard` | Macro level and the card's TARGETS button. |
| `oscPanelUnison`, `oscPanelPair_286`, `oscPanelPair_286_off2`, `oscPanelPair_324`, `oscPanelTriple_302` | Existing Oscillator panel cells with multiple dials or a dial and a list trigger. |
| `oscPanelWarp_302`, `oscPanelWarp_302_one`, `oscWarpDials_two` | Existing warp type and amount surfaces, split between the host list trigger and the amount dials. |

## Handle remapping of nested components: Data must be mapped, modifiers go on `Parameter N` (Key 61)

Measured with marker Images and three probe skins on the Key 61 (MPC 3.10.1.12).

- FACT: an instance of a custom component whose `handle remapping` map is NON-EMPTY but has no `Data` entry, with `showWhenDataModelInvalid: "Hide"`, is hidden as a whole, even while its gate is true. `Osc Native List` (remap `Row0..`, `Gate0..`, `Back`, ... and no `Data`) drew nothing while its gate `IndexedEnabling/1/2/Parameter 3588` was true (a marker Image with the same gate next to it was lit). Adding `Data -> Parameter 3588` made its plain-alias child (the Title Label) appear. Instances with an EMPTY map are not affected (they pass the parent's Data).
- FACT: inside a definition, a modifier expression over an alias name does not resolve: `FromGesture/Back`, `IndexedEnabling/1/2/Gate0`, `IndexedEnabling/0/2/Title`, `WithName[]/Row0` left their components hidden (`Hide`). A plain alias (`Title`, `Row0`) resolves through the parent's remap. The same expressions written on a real parameter in the INSTANCE remap (`Back -> FromGesture/Parameter 3584`, `Gate0 -> IndexedEnabling/1/2/Parameter 3590`, `Cap0 -> WithName[]/Parameter 3577`) and referenced by plain alias in the definition work: the list shows BACK, UP, the rows and the pagers, a row tap applies and closes, BACK returns.
- Rule: definitions use plain alias names only (in `handle remapping` values and in `additionalInvalidatingHandles`); every modifier (`FromGesture/`, `IndexedEnabling/`, `RangedEnabling/`, `WithName[]/`, `ResetOnGestureEnd/`) is applied to `Parameter N` at the outermost instance; an instance with a non-empty remap always maps `Data`. Whenever `additionalInvalidatingHandles` is present on a node, `version` must be `2` (enforced by `schemas/skin-tui.schema.json` and `scripts/validate_synthyboy_skin.py`).
- OPEN: a row tap sometimes has no effect ("Square" twice in one opening, then "Triangle" at the first tap of the next opening). HYPOTHESIS: the rows are `Toggle Switch` cells, so a row left at 1 by an earlier tap goes to 0 on the next tap, which the plugin ignores (`value < 0.5`). Check: tap the same row twice in one opening and read the cell value.
- Not checked: the XL; the Env and Filter instances of the list (changed the same way, not opened on the device); the Targets pages (Env TARGETS is still an empty body, `page_top: 30`).

## The stock Fabric XL lists: grouping and one-tap choice (Key 61)

Method: host plane, taps injected with mtouch, one run; XL not checked.

- FACT: Fabric XL groups its sounds with two separate parameters and two flat lists per layer: the category ("LAYER 1 BANK": Acoustic Guitars, Electric Guitars, Bass Guitars, Pads + Polys, Synth Hard, Synth Bass, Leads, Oscillators, FX, ...) and the preset of that category ("LAYER 1 SAMPLES"). Choosing a category replaces the content of the preset list and the preset (Synth Bass / Detune Fuzz -> Leads / Fat Square). No tree, no UP / GROUPS button, no pager; the list scrolls. Skin side: `sample1Header` holds `comboBank1` and `comboSamplesSample1`, each `Double Click` / `Enter Pressed` -> `Show Overlay` `menu overlay` (the stock Fabric XL skin).
- FACT: the list is the host's left drawer: 426 px wide, a header with the parameter name, plain text rows 80 px high, the current row highlighted with a check mark, a thin scroll bar, the page behind blurred and dimmed. It opens on a double tap of the field (a single tap only assigns the Q-Link).
- FACT: for this stock plugin ONE tap on a row applied the choice and closed the drawer. This differs from what the Key 61 probes A/B measured for our VST2 skin (a row tap only moved the check mark, the header tap applied); why the same host list behaves differently for a stock plugin is not known.
- FACT: the host plugin picker (PLUGIN field held about 900 ms) is the host's grouped list: a centred dialog with collapsible groups (+ / -) by MANUFACTURER or TYPE; there a row tap only highlights and SELECT applies.
- FACT (Key 61): the host PRESET list of Fabric XL (PRESET field held about 900 ms) is a TWO-LEVEL list in the left panel (x 0..639, rows 80 px): level 1 shows the current preset (highlight and check mark) and then the categories, each with an arrow at the right (Pianos, ..., Synth Bass Sub / Drone / Classic, Leads Classic / Hard / Soft, ...); one tap on a category shows its presets in the same panel, the header becomes the category name with a back arrow at its left; one tap on a preset loads it and closes the panel. No UP / GROUPS / PREVIOUS / NEXT buttons; the list scrolls by drag.
- FACT (Key 61, status file of our instance): the host does not use the VST2 program categories. `program_calls_effGetNumProgramCategories: 0`; `effGetProgramNameIndexed` was called 4418 times, always with category -1. The PRESET list of SynthyBoy is therefore flat, and returning categories from the VST2 program calls cannot group it. How the stock (MPC format) Fabric gives the host its categories is not known.
- Pattern for our own lists, applied to every multi-level list: a panel at the left edge with plain left aligned names; a row that opens a deeper level carries an arrow at its right edge; on a deeper level the header shows a back arrow and the name of the open level; one tap on a final row applies and closes; no UP / GROUPS buttons and no row faces; our cells cannot scroll, so the list pages and shows PREVIOUS / NEXT only when there is more than one page.
- FACT (Key 61, data dial injected through `mpc-tools/hwctl`: turn `B0 64 01` / `B0 64 7F`, press note 111): in the Fabric XL PRESET list the dial moves a highlight row by row (separate from the check mark of the current item, no wrap, the header arrow is not reached); a dial press on a category opens it, on a final item applies it and closes the list; with the list closed and the field focused one dial click steps to the next item and applies it; a dial press on the focused field opens the list inside the category of the current item. Going up a level was only done by touch. These injected codes work on the Key 61 (they were known from the community's Key 37 map).
- Requirement: our own lists are navigated the same way with the data dial and its press. The focus and handle design for that is open.

## Preset lists of the host: one source, the Presets folder (Key 61)


- FACT: the stock Fabric XL has ONE flat `Presets` folder of 1274 `.xpl` files named `NNNN-<Category>-<Name>.xpl`; a file without a category part (`0000-Awakening.xpl`) is listed at the root. The host builds both of its grouped views from these names: the Sounds mode grid (category folders, then presets) and the two-level PRESET list of the plugin page. No sub folders, no extra index file.
- FACT: our package uses the same naming (`NNN-<Category>-<Name>.xpl`, 184 files, 15 categories), and Sounds mode already shows SynthyBoy grouped the same way (16 folder tiles: the categories and "User").
- FACT (sources, not measured here): the host does not compare the `version` attribute of a preset's `<PLUGIN>` line with the installed plugin. Open MPC `docs/SDK-PORTING.md` ("Presets: getting 1.x .xpl files to load in the SDK version"): the MPC refuses a preset only when the `file="..."` path of the header does not match the installed plugin file, and the repair it describes replaces only `file=`. SDK `docs/presets.md`: the `PLUGIN` line describes the plugin as the MPC saw it when the preset was saved. So the files of `content/browser-presets/` keep the version they were written with and do not follow `mpc-package/version.xml`.
- FACT: the PRESET field of the plugin page is where we differ: for our VST2 it lists the VST2 programs, flat (the host never asks for program categories).
- HYPOTHESIS (not measured): if the plugin reported no VST2 program list (`numPrograms` 0 or 1), the host might build the PRESET list from the Presets folder as it does for Fabric XL, which would give the factory two-level list from the same source as Sounds. One probe settles it: an armv7 build that reports `numPrograms` 1, the PRESET field held on the Key 61, one capture. To check with it: preset loading through the `.xpl` chunk, the PRESET field text, previous / next stepping with the data dial, project recall.
- OBSERVATION (once): loading SynthyBoy from the Sounds INSTRUMENTS grid kept the host's progress dialog up for about 1 min 50 s, while the plugin's own start-up finished in 100 ms.

## The host MenuOverlay shows no row names for an external VST2, also for the SDK's own example (Key 61)

- FACT (Key 61, firmware 3.10.1.12): a bare, stock-shaped `MenuOverlay` opened for an automatable choice parameter with `replacementStrings` (SynthyBoy `Parameter 88`, 27 names) opens the left drawer with the parameter name as its title, a check mark, a scroll bar and a dimmed, blurred page behind it, but draws NO row text; a row tap changes nothing visible and does not close; a tap beside the drawer closes it without a change.
- FACT: reporting the parameter the way the SDK framework does (`kVstParameterUsesIntStep`, both integer steps, `label` / `shortLabel`, no `kVstParameterCanRamp`) changes nothing.
- FACT: the official SDK example "Simple Synth" on the same device shows the same: its LFO SHAPE drawer opens with a check mark and no row text. So the missing names are a limit of the host for external VST2 plugins on this firmware, not a fault of our skin or plugin.
Use [plugin-defined rows](#host-list-who-draws-the-names) on this firmware.

## The footer (function keys) pages differently on the Key 61 and the XL

- FACT (both devices on firmware 3.10.1.12, the same skin with 10 function keys): the footer has six cells. Key 61: the first page shows keys 1..5 and ">" in the sixth cell; ">" gives "<" in the first cell and keys 6..10. XL: the first page shows keys 1..5 and ">"; further on it shows "<", FOUR keys and ">" (seen: "<", Env, LFO 1, LFO 9, FX, ">"), a window that the arrows move.
- The SDK (`ui-reference.md` 3.1, 3.5) only says that tabs correspond to the function keys under the screen and that the same key steps through its sub-tabs; it does not describe paging when a skin has more keys than cells, nor a difference between devices.
- FACT: the cells can be told apart on the host picture: 28 px above the key row's centre line the shown key has a red bar (211, 17, 69), another key a grey bar (36, 36, 40), an arrow button or an empty cell none; 80 px left of a cell's centre an arrow button is grey (23, 23, 23) where a key cell is black. The project skill `mpc-open-screen` reads the footer this way before every tap.
- FACT: the XL panel is mounted the other way round than the Key 61's (the plugin's status file: rotation 270 against 90): screenshots turn the other way and touch injection needs the XL's own mapping (`xtouch`: UI (X, Y) -> touch (799 - Y, X)).

## The skin's `Parameter N` handle stops at 4096 (XL)

- FACT (XL, firmware 3.10.1.12): a plugin that reports 4250 VST2 parameters loads and runs; the host reads every parameter (`getParameter`, name, display up to index 4249).
- FACT: a skin Label bound to `Parameter 4090` shows its name; the same Label bound to `Parameter 4100` or `Parameter 4240` shows nothing. The skin's `Parameter N` handle does not reach host indices of 4096 and above.
- Keep each directly or indirectly bound [host index](host-parameters.md) below 4096. `scripts/validate_synthyboy_skin.py` rejects higher indices including 4096.
- Not measured: the exact boundary, writing from a control, Q-Link assignment and automation of an index >= 4096, the Key 61.

## Program change: what refreshes the preset name (Key 61)

Hardware: MPC Key 61, MPC OS 3.10.1.12.

### The rule: a program change causes no `audioMasterUpdateDisplay`

- measured: after `effSetProgram` the host re-reads the whole parameter set by itself, reads `effGetProgramName` right after the call, and shows the new preset name and the new values of the host-drawn controls when that re-read ends (m-122). An `audioMasterUpdateDisplay` of ours after it starts a second full re-read, and the name shows only after that one (m-121); the cost of one such re-read is m-120, almost all of it the host's own work.
- measured: the time of the host's re-read follows the number of host parameters; with the host list (`docs/dsp-knowledge/host-parameters.md`) the final name shows within the time of m-129 (with every parameter listed: m-123).
- measured: the host calls `effGetProgram` immediately before every `effSetProgram`.
- Rule: a program change (`effSetProgram`) sends no `audioMasterUpdateDisplay`, deferred or not, with or without an overlay. It is separated by cause, not by time: from the load (`QBindingRestore` with `programLoad` raises `programLoadGen`) until the overlay has bound the Q group of the new state and the display thread has polled once more, the requests the display thread raises (program name, macro names, Q group republish, native control names) are discarded in `requestProxyNames` (developer log `perf refreshSuppressed reason=...`). The 16 Q value reports (`audioMasterAutomate`) stay. A request still waiting when the program loads is dropped too (`programEpochBegin`, log `refreshSuppressed ... pending`): the host's re-read covers it. The epoch of an instance the overlay does not show closes after two ticks, so a request raised when it is selected later reaches the host.
- What still asks for the refresh: a page or sub-tab switch, a Q group change by the user and a macro rename after the epoch; it is sent in the display tick after the request. An `effSetChunk` restore closes the epoch first and keeps its refresh (no measurement says the host re-reads after a chunk restore). The edges of a native list ask for it too: the host's own button write puts the host's `*` after the name, and the refresh removes it. The single sending place is `qNotifyGroup` (log `perf audioMasterUpdateDisplay reason=... sinceProgram=...`).
- The macro names of a preset have their own trigger: `applyState` sets `macroNamesDue` when the names differ.
- Host test: `shell-mpc/tests/program_change_refresh_host.cpp`. Device proof is open.

### What each notification does

| Notification | What the host does | Status |
|---|---|---|
| `audioMasterUpdateDisplay` | Reads the Q proxy names and texts and the program name again, and shows the name as the plugin reports it; the `*` the host puts after the preset name of a loaded project disappears | measured |
| `audioMasterAutomate` on one parameter | Takes the value; the skin widgets bound to that handle follow (the native UI is built on it, 16 Q values reported at once) | measured for values; for the program name: HYPOTHESIS that it does nothing |
| `audioMasterBeginEdit` / `EndEdit` | Brackets a gesture (used for the content undo handle and Q writes) | no source says it touches names; HYPOTHESIS: no effect on the program name |
| `audioMasterIOChanged` | The SDK host simulator re-reads `initialDelay`; on the Key 61 names stayed stale | measured: no name refresh |
| `audioMasterNeedIdle` | Deprecated; the SDK simulator answers 0 to everything it does not list | no evidence either way; not used |
| value of a skin-bound parameter changes | The host asks `effGetParamDisplay` for that parameter | source: Open MPC `docs/NOTES.md` "Dynamic text in skins" (Force): a counter that changes with no notification ticks live on a `Label` `Value`; its porting notes say to flip the value and call `audioMasterAutomate` (`SDK-PORTING.md:104,205`). Measured on the Key 61: text lines published as parameter display strings work (the Play text lines and the Targets title) |
| `effSetProgramName` | Nothing documented: the host is never seen calling it (`native-text-entry.md`) | not a channel |

- Parameter display strings reach 99 characters on the MPC (Open MPC `SDK-PORTING.md:211`), so a preset name fits.

### Where the name is shown

- measured: the host's own track screen has a PLUGIN row and a PRESET row (`Init *`); the PRESET row opens the host's list of our VST2 programs. This is the host's own field, not a skin element. The Sounds browser builds its grid from the `Presets/` file names (above) and is not driven by `effGetProgramName`.
- Open: which host calls follow `effSetChunk`, and whether the host re-reads by itself after a chunk restore. No source describes it.

## An opaque component painted after the page markers hides the page from the plugin (Key 61)

- FACT (Key 61, MPC 3.10.1.12): with an opaque `backgroundData` colour on `lfoNativeFullEditor` the tabs LFO 2 .. LFO 10 and RND 1 .. RND 4 showed an EMPTY body (page ground and the sentinel picture only) and the status file said `hidden: no view on screen`. Cause: in those tabs `Screen Top` (`lfoScreenTop`, `0 0 1280 628`, holding the opaque `lfoNativeFullEditor`) stood AFTER the two `Overlay Marker` images in the component list, so the host painted it over the markers (tab y 1..7) and the plugin, which finds the shown page by reading the markers from the host picture, saw no page and drew nothing. LFO 1 had `Screen Top` in front of the markers and kept working. With a transparent background the same tabs drew.
- Rule: a component with an opaque background (a definition `backgroundData` colour with alpha, a full-page Image) goes IN FRONT of the `Overlay Marker` images in the tab list; everything after them must be clear where the markers lie. `scripts/validate_synthyboy_skin.py` enforces it (`find_marker_covers`, test `scripts/tests/test_skin_marker_cover.py`); the repeating tabs (LFO, RND, Env, Osc, Noise, Filter, Note, Velo) are generated by `components/native/tabs/tabs.py` in that order by construction.
- Checked on the empty tabs and on all six tabs (LFO 1, 2, 8, Env 1, FX, Filter 1) after the reorder.

## HaloDisplay on Play

Write `HaloDisplay.data.lineWidth` as a JSON integer literal, such as `5`. The MPC skin parser distinguishes that token from `5.0`, even though the SDK reference describes the field as a float. The skin validator checks the token through the schema's `x-json-integer` rule. `arcMin` and `arcMax` remain fractional angles. [SDK HaloDisplay reference](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md#617-halodisplay-less-tested) · [Device report and corrected payload](https://github.com/inmusic-software/mpc-plugin-builder-sdk/issues/53#issuecomment-7720409808)

On Key 61 and XL, the Play tab, controls and plugin layer load with the integer width. Changing only that token to `5.0` leaves the plugin header visible and removes the editor body and tabs. The native HaloDisplay bound directly to the Play Osc A PAN control does not draw an arc as the knob moves. The SDK's plugin-written-parameter path is separate from direct knob binding. The [Play overlay](mpc-display.md#play-output-modulation) draws the live modulation feedback.

## Envelope and Plotter line widths

The native ADSR curve drew on Key 61 and XL with an integer `lineWidth`. For both Envelope and EnvelopeOverlay the [SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md#613-envelope-and-envelopeoverlay-advanced-test-on-hardware) requires integer tokens for `lineWidth`, `handleLineWidth` and `handleLineWidthOnPressed`. The skin validator enforces all six cases. The editor kit's ADSR preset already emits integers.

### Plotter evidence on Key 61 and XL

**The native numeric label confirmed changing values at the host. Native Plotter trace rendering remains unverified.** The [SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md#616-plotter-less-tested) specifies a float for Plotter `lineWidth`. The integer widths below were probe settings.

| Probe | Observed on both devices |
|---|---|
| Play and Master, width 2 | The background appeared. Play showed no trace. Changing the shared parameter with the native Volume knob left the instantaneous plot and scrolling history pixel-identical on Master. |
| Master peak with MIDI notes | Audio output varied while the captured native peak meter stayed blank. This probe alone cannot establish parameter delivery. |
| Live LFO 1 with a held MIDI note | The display thread published modulation through the Master left-peak parameter. A native numeric label on that handle changed. Plotter v1 used the handle directly and v2 history used a remapped alias. Both backgrounds appeared. With SDK key order, explicit normalized bounds, visible fill colours and widths 2 and 6, neither version drew a line or fill. Version 2 showed no history. |

The label verifies the host parameter path only. It does not show whether Plotter consumed those values. [SDK issue #31](https://github.com/inmusic-software/mpc-plugin-builder-sdk/issues/31) reports similar symptoms on MPC Live and Live III.

## Rotated-image knob (`Knob`, `knobType` `RotatingImage`; Key 61)

Measured with two probe skins (a panel of knobs on one parameter, set by a radio `Button` group) on the Key 61, MPC 3.10.1.12; SDK source: ui-reference 6.2 (Knob, data version 4) and 6.6 (Image film strip). The four original measurement pictures are linked from [m-143](../measurements/README.md#m-143). The component that uses these facts: `components/native/rotary/`.

- Direct engine bindings need a passive disabled face. An inactive native knob still accepted small drag edits ([Key 61](../measurements/README.md#m-1045), [XL](../measurements/README.md#m-1046)). The disabled `Image` combines the ring and pointer in one film strip, retaining the current value without a gesture target ([Key 61](../measurements/README.md#m-1047), [XL](../measurements/README.md#m-1048)).
- FACT, rotation: the host rotates `foregroundImage` about the centre of the knob's bounds; the picture stands unrotated at value 0.5 and turns the same angle to each side. The whole sweep from value 0 to value 1 is `m-143` (`docs/measurements/measurements.csv`), the same at every entry size tried. `backgroundImage` does not turn. The sweep has no key in the SDK: pictures are drawn to the host's sweep (tokens `knob.start.degrees`, `knob.sweep.degrees`). `probe1-min.png`, `probe1-mid.png`, `probe1-max.png`, `probe1-min-rotated-90-x6.png`.
- FACT, scaling: both knob pictures are scaled to the entry's bounds, and so is each frame of an `Image` film strip. One 96 px picture drew sharp at 90, 76, 60 and 40 px (`probe2-2of7-row90-x4.png`, `probe1-max-strip-vs-rotated-76-60-x4.png`: beside the strips drawn at the real size no difference shows at 4x). `imageScale` multiplies that fit (a value of size / 96 drew the picture too small), so it stays 1.0. A 192 px picture in the same bounds drew slightly too large and clipped at the edge: draw at the largest size used, not above.
- FACT, layering: the knob paints its `backgroundImage` over what stands under it, also over an `Image` placed earlier in the same definition. A track in the background hid a value arc `Image` under the knob (only its outline showed, `probe1-max.png`). What must show through goes into the under layer, and the background is a fully clear picture.
- FACT, film strip `Image` on a continuous parameter: the host shows the NEAREST frame, not the one below. With 32 frames at value 4/7 a strip whose frame i is drawn at i / (frames - 1) ran ahead of where the pointer stands (`probe2-4of7-row90-x4.png`, the ring alone at the right; left to right: a 127-frame film strip knob drawn over 270 degrees, the dial type, the dial type with that strip, that strip alone). A strip that must not run ahead of a rotated pointer draws frame i at (i - 0.5) / (frames - 1) (token `rotary.ring.lag.frames`); with it the arc end stays under the thumb at 0, 2/7, 3/7, 4/7 and 1 (`probe2-min.png`, `probe2-2of7.png`, `probe2-3of7.png`, `probe2-4of7-row90-x4.png`, `probe2-max.png`).
- FACT, a definition as the dial: a definition holding the ring `Image` and the knob, placed as an instance with a remap `Data -> <cell handle>`, follows the cell's handle (alias handle tried), and its disabled twin (other pictures, `dragOrientation` `None`) shows the disabled look. A tap on the knob inside such an instance changed the parameter (`probe2-tap-absolute-dial.png`; the same on a bare knob, `probe1-tap-absolute-rotated.png`): touch reaches the knob through the instance.
- FACT, `GenericNoLabel`: the host's own red and black knob; it has no colour or picture key (SDK 6.2), so it cannot follow our tokens. Not used.
- FACT, a radio `Button` group (`buttonId` 0 .. N-1 of N) on a continuous parameter writes k / (N - 1). Useful for probes only.
- FACT, the skin's pages with every dial as the dial type (a skin-only package over the binaries of a develop package): Play, Osc A (enabled and disabled dials, 76 and 60 px), Master (90 px, bipolar and unipolar) and Macros draw the ring and the pointer in place at the values shown. A tap on a dial with `dragOrientation` `Vertical` changes nothing.
- NOT MEASURED: a drag on the knob and turning it with a Q-Link or the data wheel (the screen tool taps only); anything on the XL.
- FACT, vertical `Slider` `TrackAndThumb`: the host keeps the whole thumb picture inside the slider bounds, so the centre of the thumb travels from half the thumb height below the top edge (value 1) to half above the bottom edge (value 0). XL mixer picture (four faders at known values, source slider 224 px, bus slider 440 px, thumb 26 px): the centres stand within 3 px of that rule at every fader. A scale beside a fader marks that travel (`fader.thumb_travel`).

## List drawer facts (XL and Key 61)

- FACT, an instance map that maps a handle to its own name (`Data -> Data`, `ListOpen -> ListOpen`) inside a definition that is itself instanced (the list opener in the compact oscillator blocks) leaves the handle invalid: the opener is hidden (`showWhenDataModelInvalid: Hide`) or opens an empty list. Pass the value under another name in the parent's instance map.
- FACT, while a list is open the plugin page update does not run for a page the popup hides, so a row applied through `pluginSetParameter` into a native cell bank (`post`) is never taken and the pending edit is gone when the page republishes. RULE: a list row writes the engine parameter directly (`applyChoiceSelection`: `uiWrite`, mapped to the engine value where the row value is not the normalised engine value, as the TYPE rows i / 4 -> `kTypeChoices[i]`); the page then follows the parameter on its next update.
- RULE, current value by weight: a list row draws its name in `Titillium Web` Regular (`Value`) and, when the row's current flag is 1, in Bold (`Value current`, same text handle and bounds); each label is gated by the same flag handle in opposite senses: `Value current` by `IndexedEnabling/1/2/Parameter <flag>` (alias `Current`), `Value` by `IndexedEnabling/0/2/Parameter <flag>` (alias `NotCurrent`), each named in the label's `additionalInvalidatingHandles` with `showWhenDataModelInvalid: Hide`.
- FACT, data wheel: the wheel does not reach list rows on the Key 61 (m-167). The XL is NOT MEASURED.

## The project stores a snapshot of the Q-Link map (Key 61 and XL)

- FACT (Key 61, project file read with `scripts/mpc-project-qlinks.py`): a project keeps, per plugin track, a snapshot of the skin's Q-Link map (`program` -> `customisable` -> `mapping`: one entry per assigned Q-Link, `parameterIndex` "<tab-1> <subtab-1> <q-link-1>" -> `automationIndex`), made when the track got its plugin. When the project is opened the snapshot wins over the skin's `Q-Links.json` wherever it has an entry; the skin's file only fills the Q-Links the snapshot leaves free.
- FACT (XL): after the plugin's host parameter list was renumbered, a project saved before it pointed every Q-Link at an index beyond the plugin's parameter count. The knob displays showed the host's fallback text `PLUGIN PARAMETER <index>` with an empty value bar, no knob turn reached the plugin (status `q_knob_N: ... turned +0.00/128 in all`), and the host's Q-LINKS page (MODE Screen) showed knobs without names. A freshly inserted plugin track takes the skin's map and works.
- For dead Q-Links or `PLUGIN PARAMETER <n>`, check the stored map before diagnosing the plugin. When Q-Links.json is available, `scripts/install-mpc-package.sh` uses `scripts/device-test-project.sh stage` to prepare a cleared copy of a stale Sbtest map. The installer activates it between package swap and host restart. Missing projects and failed staging are reported. For other projects use `scripts/mpc-project-qlinks.py PROJECT.xpj --clear OUT.xpj` or reinsert the plugin track.
- SOURCES: Open MPC `docs/NOTES.md` ("params.lock": saved projects, automation lanes and Q-Link maps store parameter indices) and `docs/SKIN_VARIANTS.md` ("What the device does": the host binds a skin at insert time). Open MPC does not describe the fallback text or which map wins; those two are the facts above.

## Key 61 Q-Link Status panel

The MPC host owns this pop-up. The Q-Link menu enables it, and touching a Q-Link brings it up. The host screenshot in [m-174](../measurements/README.md#m-174) showed the panel enabled while the saved `ShowQLinksStatusOverlay` value still read `0`. Use the live host state as the source for any temporary override and restore. The settings file can lag the state of the panel.

The [SDK host contract](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/host-contract.md) exposes Q-Link parameter writes. The [skin action reference](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md#42-actions) exposes bank selection and focus loss for a skin's own overlays. Neither documents a command to read, disable or dismiss the host Q-Link Status panel. The existing display controller reads the saved preference through `qlink_setting.h` and clips the SynthyBoy layer behind the host panel. The Key 61 test tools inject button or knob events. They offer no live read or write of the Q-Link Status preference. The host Lua Q-Link bindings expose touch, rotation and values (see [MPC host scripting](mpc-host-scripting.md)). A host-side interface for taking a live preference snapshot and temporarily suppressing the panel has yet to be verified.

## Conformance with the SDK and Open MPC sources (validator rules)

| Topic | Documented pattern (source) | Ours | Rule |
|---|---|---|---|
| Label | key order `version, textStyle, type, handleName, [text]`, `acceptsHWFocus` "No", a Text Label has a handle (SDK `ui-reference.md` 6.3, 1.9); handle `Invalid` did not render (Open MPC `SDK-PORTING.md` section 4) | every Text Label has handle `Data`; the sync tool writes the SDK key order | validator errors on a missing handle, a wrong key order, a focusable Label |
| Button | integer tokens for `buttonId` and `numButtonsInGroup` (SDK 6.4) | toggle 1 of 1, radio 0 .. N−1 for N > 1 | schema checks tokens, semantic validation checks the pair |
| Touch picture | a fully transparent picture has no touch area, alpha 3 is enough and invisible (Open MPC `SDK-PORTING.md` section 10); the SDK says pictures are not scaled to the entry (6.4) | the shared 1 x 1 picture `native_button_hit.png` has alpha 3; its size differs from the entry bounds, and no source says the hit area then follows the bounds | validator error on a fully transparent Button picture |
| Q-Links | all 16 keys, 1-based `Tab` / `SubTab`, `-1` unassigned, `Bank Direction` from the four enum values (SDK 8.1, 8.3) | `Row` on every tab; only parameters that answer yes in `effCanBeAutomated` can be automated (SDK `host-contract.md` Load sequence 4): the Q proxies and native handles answer no; no source says whether a Q-Link still drives such a parameter | `skin-qlinks.schema.json`, `check_qlink_handles` |
| Lists | `MenuOverlay` shows no rows for an external VST2 and a tap outside closes it (Open MPC `NOTES.md` "Native picker") | host `MenuOverlay` (`nativeListOverlay`) with plugin-driven Labels/Buttons and an injected closing tap beside the drawer | `check_list_popup` |
| Text entry | `TextEditOverlay` is meaningful only for text-valued handles (SDK 6.12); precise input in ports is drawn keyboards and steppers (Open MPC `NOTES.md`; a drawn tap arrives as two presses) | native keyboard from skin Buttons (`components/native/keyboard`), the context and text as plugin-written handles | the Button and handle rules above |
| Skin variants per device | `TUI - <product>.json` etc. are optional, the plain file must exist (SDK 8.4); the same files serve 32 and 64 bit models | one shared skin for all devices | validator rejects a hardware-specific file that shadows the shared skin |
| Package | folder `<manufacturer> - VST - <name>`, under 128 characters, without `" # @ , ; : < > * ^ | ? \ /`; `plugin.json` with `format` "vst2", `numOutputs` above 0, `kind`, a four character `uid`, binaries inside the folder (SDK `plugin-folder-format.md`); `version.xml` `uiversion` 0.1.0.0 (SDK 2) | conforms; the official zips come from the Open MPC release tool (`<Name>-<version>-mpc-<cpu>.zip`), `scripts/package-mpc-release.py` is the in-repo packager | `check_plugin_manifest` in `validate_synthyboy_skin.py` |


## Shared dial captions on OSC and Mod (host simulation)

The plugin publishes the OSC position face and settings view from one layout read. The position and centered phase dials obtain their captions from the same host handles as their values. Mod DELAY and BEATS also share a handle. A mode change requests a deferred name refresh even when the normalized value is unchanged. The host tests exercise the metadata (`osc_source_label_host`, `mod_detail_display_host`) and a change of target during a touch (`views_host`). Hardware repaint timing remains unverified.

## Active planes on Key 61

The [cursor coverage check](../measurements/README.md#m-823) puts the host pointer below the plugin in the normalized DRM order. At the same screen position ENV covered the pointer and the matrix allowed it through. A transparent native area and an opaque graph can therefore differ even when input reaches both. The overlay has no adjustable zpos on this device. A composed host and overlay capture omits the pointer plane. Compare the alpha masks at their physical CRTC positions before interpreting a missing pointer.

## XL visibility at the end of a group

The eighth card of the main effects chain showed the L/M/H splitter, its incoming link and the three empty band lanes after Distortion, Chorus and five EQ instances. LFO 1 Edit → More → Copy exposed the eighth action, THIS SHAPE TO OSC C. ENV 3 showed the third active footer position. These observations cover the installed XL skin, not the freshness of the manual photographs.

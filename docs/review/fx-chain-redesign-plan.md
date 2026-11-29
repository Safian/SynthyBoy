# FX Screen & Chain Redesign Plan (MPC XL)

**Status:** Read-only architectural plan (base commit `55796829`, branch `agy/fx-plan5`).  
**Target hardware:** Akai MPC XL (`1280×800` skin, `1280×628` tab canvas at `y = 110..738`, plugin-drawn display layer for effect graphs only; every interactive control is a native component from `components/native/*`).  
**Reference artwork:** `reverb-target-design.webp` (full-screen target layout), `chain-detail.png` (chain tile close-up), `vital-fx-a.png` / `vital-fx-b.png` (per-effect panel inspiration).  
**Governing rules:** `AGENTS.md`, `shell-mpc/ui/AGENTS.md`, `components/AGENTS.md`, `docs/dsp-knowledge/skin-host-behaviour.md`, `docs/dsp-knowledge/mpc-display.md`, and `docs/review/page-load-pattern.md` (10-point page-loading checklist).

## Executive Summary (Baseline vs Target)

| Metric | Current FX Tab (`55796829`) | Redesigned FX Tab (Target) | Delta |
|---|---:|---:|---:|
| `skin/defs_fx.json` lines | **22,195** | **~2,400** | **−89%** |
| Definitions in `skin/defs_fx.json` | **27** | **14** | **−48%** |
| Expanded tab nodes (plain / with `repeats`) | **3,090 / 3,132** | **~356 / ~356** | **−88.6%** |
| Hidden-at-0 nodes (`UndH`) | **3,121** (99.6%) | **~248** | **−92.1%** |
| Gate expressions (`gate_exprs`) | **2,421** | **~210** | **−91.3%** |
| Unique PNGs on FX tab / total image refs | **72 / 2,382** | **~33 / ~140** | **−54% / −94%** |
| Decoded RGBA footprint (FX tab) | **10.40 MB** | **~4.8 MB** (0 MB FX-only dial strips) | **−54%** |
| New host parameters appended past `4083` (`SKIN_PARAM_MAX = 4096`) | — | **0** (reuses freed `kFxHeader` + `kFxChain` slots) | **0** |
| Read-only exit cache (`leftTab`) + cold pre-population | **None** (4-bank teardown) | **`suspend()` + `prepareFxPresentation()`** | **10/10 compliant** |

---

## 1. Clean-Up Audit: Superfluous Skin, Dead C++, and Obsolete Assets

### 1.1 Why `skin/defs_fx.json` Is 22,195 Lines (3,132 Expanded Nodes)

Measured with the ordered-pairs expander (`object_pairs_hook=list`, counting `"repeats"` on `comp_def`, matching `docs/review/page-load-pattern.md:91-218` and `AGENTS.md:137`):

- **FX tab entry (`skin/TUI.json:14915-15126`):** `FX Native Surface` (`fxNativeEditorSurface`, 3,127 nodes) + 4 overlay markers/sentinels (`Overlay Marker fx left`, `Overlay Marker fx right`, `Overlay Instance fx`, `Overlay Background Sentinel fx`) + `FX Native Gallery Headline` (`Label`, `Parameter 3896`, `skin/TUI.json:15053-15096`) = **3,132 expanded nodes** (**3,090** without `repeats`; `fxNativeGalleryRow1` at `skin/defs_fx.json:3627` and `fxNativeGalleryRow2` at `skin/defs_fx.json:3684` each have `"repeats": 8`).

Five duplication multipliers account for **98.9%** of the file:

| # | Subtree in `skin/defs_fx.json` | Exact Lines | Instances on FX Tab | Expanded Nodes (w/ `repeats`) | Why It Exploded & How to Collapse It |
|---|---|---:|---:|---:|---|
| 1 | `NativeActive fxNativeParameterCells` (`L18391-18467`) → `fxNativeParameterCells` (`L5647-11768`, 179 cells) + `NativeInactive fxNativeParameterCells` (`L12460-18389`, 179 cells) + 6 `NativeInactive fxNativeCell*` defs (`L11770-12458`) + 6 active `fxNativeCell*` defs (`L7-781`) | **13,599 ln** (61.3% of file) | 1 | **1,435** (741 active + 691 inactive + 3 wrappers) | Instantiates **13 distinct geometric layouts** (`IndexedEnabling/{1,2,6,7,8,9,10,13,14,15,16,17,18}/19/Parameter 2771`) × up to 16 slots × **48 separate domain-specific choice handles** (`Parameter 2772..2819`) × **6 cell kinds**, and then **doubles the entire 179-cell subtree** as `NativeInactive` solely to dim cells when `Parameter 3661 == 0`. **Collapse:** ONE fixed-position 10-slot control bank + 4 generic retargeted choice dropdown slots (`Parameter 3065, 3069, 3073, 3077`) + ONE translucent off-veil `Image` (`osc_off_veil.png`, proven in `skin/defs_osc.json:7154-7179`). Drops **1,435 → ~110 nodes** (−92%). |
| 2 | `fxNativeHeader` (`L1069-2034`, 25 children = 31 nodes) + `fxNativeHeaderRack` (`L783-924`) + `fxNativeHeaderPoolRack` (`L926-1067`), instantiated **32 times** inside `fxNativeEditorSurface` (`L18469-22195`, 3,727 ln) | **4,977 ln** (22.4% of file) | **32** | **1,024** (32 × 32) | Instantiates one complete 31-node header **per engine FX item (`item 0..31`)** because legacy header handles were indexed per item (`Parameter 3060..3187`). Inside each copy sit **13 per-effect tab buttons** (`FX panel 2/3/5/6/9 ...`), **5 compressor band buttons** (`Band LOW/MID/HIGH` + disabled twins), and **2 rack dropdowns** (`rack` + `rack pool`). **Collapse:** ONE retargeted `fxHeader` (`18` nodes) + ONE shared 3-tab switcher and ONE rack dropdown in `fxEffectPanel` (`14` nodes). Drops **1,024 → ~32 nodes** (−97%). |
| 3 | `fxNativeBandLane` (`L3722-5343`, 39 children) + `fxNativeBandCard` (`L5345-5645`, 8 children) | **1,923 ln** | 3 | **432** (3 × 144) | 3 splitter band lanes × (13 cards × 9 nodes + 8 separate gated tile-face `Image`s + labels + add). **Collapse:** Keep `BandLane` for Splitters (`L/H`, `L/M/H`, `M/S`), cap `max_cards` at **8** (matching the 8-tile chain row), replace 8 gated tile-face `Image`s with 1 9-frame `FilmStrip` `Image`, and simplify card children (`5` nodes/card). Drops **432 → ~141 nodes** (−67%). |
| 4 | `fxNativeChainRow` (`L2428-3410`, 16 cards) + `fxNativeChainCard` (`L2036-2426`, 10 children) + 6 legacy bar buttons/images in `fxNativeEditorSurface` (`L20530-20740`) + `fxNativeChainAdd` (`L3412-3516`) | **1,479 ln** | 1 | **185** (177 + 8) | 16 legacy split power/select cards (10 nodes each) + separate `FX Chain Add Menu`, `FX Chain Filtered Add`, `FX Chain Back`, `FX Chain Page 1`, `FX Chain Page 2`, `FX Chain Move`. **Collapse:** 8-slot `fxChainRow` using shared `fxChainTile` (icon filmstrip + name + active/bypassed/selected face) + connectors + inline `+` tile. Drops **185 → ~66 nodes** (−64%). |
| 5 | `fxNativeGalleryCard` (`L3518-3606`) + `fxNativeGalleryRow1` (`L3608-3663`, `repeats: 8`) + `fxNativeGalleryRow2` (`L3665-3720`, `repeats: 8`) + `FX Native Gallery Headline` (`skin/TUI.json:15053-15096`) | **201 ln** (+44 ln in `TUI.json`) | 2 rows + 1 label | **51** (25 + 25 + 1) | Entire effect gallery is replaced by tapping `+` in the chain row (`nativeListOverlay`). **Delete completely** (−51 nodes, also eliminates the deferred label-overlap violation in `scripts/validate_synthyboy_skin.py:275`). |

### 1.2 Complete Inventory of Every Definition in `skin/defs_fx.json`

| Lines in `skin/defs_fx.json` | Definition Key | Direct / Exp (w/ `rep`) | Disposition |
|---|---|---:|---|
| `L7-132` | `fxNativeCellUni` | 3 / 3 | **REPLACE** with `fxDialPillUni` (shared 76 px knob + caption + pill) |
| `L134-259` | `fxNativeCellBi` | 3 / 3 | **REPLACE** with `fxDialPillBi` (shared 76 px bipolar knob + caption + pill) |
| `L261-349` | `fxNativeCellSwitch` | 2 / 2 | **REPLACE** with `fxTogglePill` (`components/native/button` switch recipe) |
| `L351-517` | `fxNativeCellChoice` | 4 / 4 | **REPLACE** with `fxChoiceDropdown` (`components/native/selector` 204×48 dropdown) |
| `L519-683` | `fxNativeCellNumber` | 4 / 4 | **DELETE** (all integer FX params—`chorus.voices` 1..4, `hyperdim.unison` 0..7—use `fxChoiceDropdown` or `fxDialPillUni`; drops `fx editor number menu` ref from FX tab) |
| `L685-781` | `fxNativeCellReadOnly` | 2 / 2 | **DELETE** (was only used for legacy non-interactive cells) |
| `L783-924` | `fxNativeHeaderRack` | 3 / 3 | **REPLACE** with single `fxPanelRackDropdown` (`Selector` 176×40) |
| `L926-1067` | `fxNativeHeaderPoolRack` | 3 / 3 | **DELETE** (single `Parameter 3061` dynamically populates 3 vs 10 racks in `nativeListOverlay`, `synthyboy_mpc.cpp:6964-6968`) |
| `L1069-2034` | `fxNativeHeader` | 25 / 31 | **DELETE** (replaced by 1× `fxHeader` + `fxEffectPanel` header strip) |
| `L2036-2426` | `fxNativeChainCard` | 10 / 10 | **REPLACE** with `fxChainTile` (`components/native/fx_chain_tile`) |
| `L2428-3410` | `fxNativeChainRow` | 16 / 176 | **REPLACE** with 8-slot `fxChainRow` (with connectors + inline `+`) |
| `L3412-3516` | `fxNativeChainAdd` | 2 / 2 | **DELETE** (replaced by inline `fxChainAddTile` inside `fxChainRow`) |
| `L3518-3606` | `fxNativeGalleryCard` | 2 / 2 | **DELETE** (gallery removed) |
| `L3608-3663` | `fxNativeGalleryRow1` | 1 (`rep=8`) / 24 | **DELETE** (gallery removed) |
| `L3665-3720` | `fxNativeGalleryRow2` | 1 (`rep=8`) / 24 | **DELETE** (gallery removed) |
| `L3722-5343` | `fxNativeBandLane` | 39 / 143 | **TRIM** to 8 cards/lane + 1 FilmStrip tile face (47 nodes/lane) |
| `L5345-5645` | `fxNativeBandCard` | 8 / 8 | **TRIM** to 5 nodes/card using `fx_chain_tile` artwork |
| `L5647-11768` | `fxNativeParameterCells` | 179 / 741 | **REPLACE** with `fxPanelControls` (10 unified slots + 4 generic choices = ~100 nodes) |
| `L11770-12458` | `NativeInactive fxNativeCell{Uni,Choice,Number,Switch,Bi,ReadOnly}` (6 defs) | 2–3 each | **DELETE** (replaced by 1 translucent off veil) |
| `L12460-18389` | `NativeInactive fxNativeParameterCells` | 179 / 691 | **DELETE** (replaced by 1 translucent off veil) |
| `L18391-18467` | `NativeActive fxNativeParameterCells` | 2 / 1,434 | **DELETE** (wrapper no longer needed) |
| `L18469-22195` | `fxNativeEditorSurface` | 45 / 3,084 | **REBUILD** cleanly (~352 nodes: `fxHeader` + `fxChainRow` + `fxEffectPanel` + 3× `fxNativeBandLane`) |

### 1.3 Dead & Superfluous C++ Files, Symbols, and Skin Validator Entries

| File & Exact Lines | Symbol / Code | Reason & Action |
|---|---|---|
| `shell-mpc/ui/fx_gallery_picture.h:1-172` | Entire header (`namespace fxgallery`, `drawPicture`, `cardRectOfType`, `pictureRect`) | Gallery is removed. Only consumer in repo is `shell-mpc/overlay/fx_ui.h:38`. **Delete file** and remove reference from `shell-mpc/ui/AGENTS.md:8`. |
| `shell-mpc/overlay/fx_ui.h:124-125,1573` | `typeNames_[ui::fxl::kNumKinds - 1]` | **Already dead code** (initialized in constructor, never read anywhere in repo). **Delete.** |
| `shell-mpc/overlay/fx_ui.h:113-117,159,207-210,232-233,630-674,752-754,1554,1565-1568` | `galleryRect()`, `galleryShown()`, `publishNativeTexts()`, `refreshGallery()`, `galleryCardRect()`, `drawGallery()`, `galleryOpen_`, `gallerySig_`, `galleryScope_`, `galleryN_`, `galleryKinds_`, `galleryHeadline_`, `galleryNote_` | Gallery removed; `+` tile opens `nativeListOverlay` directly. **Delete.** |
| `shell-mpc/overlay/fx_ui.h:70-73,264-271,305-326,520-522,741-746,1505-1534,1554,1556,1582-1585` | `dragRect()`, `nativeBackRect()`, `nativePageRect()`, `firstCard()`, `canPageChain()`, `chainPage_`, `dragEnabled_`, `draggedItem_`, `dragSignature_`, `dragOverPage_`, `canMoveCard()`, `moveCard()` | Chain-bar drag, BACK, and Page 1/2 buttons are replaced by Screen Header `<` `>` move arrows (`moveSelected`), `< SPLITTER` header back action, and automatic 8-slot sliding window `windowStart_`. **Delete.** (Keep `bandDrag_`/`bandMove` at `fx_ui.h:272-304,503-514` for splitter band lanes.) |
| `shell-mpc/native_text.h:41` | `nativetext::FxGalleryHead` | Gallery headline deleted from `skin/TUI.json:15053-15096`. **Rename to `FxGalleryHeadUnused`** (keep enum ordinal so `kDrawLines`/`kTextEdit` never shift) and stop writing to it in `fx_ui.h:150,209`. |
| `shell-mpc/native_fx_chain.h:14-19,38-39,55-61,108-112,152-159,172` | `Gallery`, `Choose`, `Back`, `Page`, `MainLocked`, `MainGallery`, `BandLocked`, `FilteredAdd`, `FilteredGallery`, `gallery()`, `lastGallery_` | Gallery, filtered-add, chain-bar Back, and Page 1/2 are gone. **Replace** with 8-slot `Icon[0..7]` + `Selected[0..7]` + `Menu` (`+` tile). |
| `shell-mpc/native_fx_header.h:11-18,39-42,152-172` | 32-item fanout (`item * kFields`), legacy `Layout { SingleOff..MoreOn }`, `layoutFor (kind, on)` | Replaced by 1 retargeted header with explicit action fields (`Power`, `Rack`, `Page`, `Remove`, `MoveLeft`, `MoveRight`, `ActiveRack`, `ExitBand`) and exact 0/1 gates (`CanMoveLeft`, `CanMoveRight`, `InBand`, `HasSelection`, `HasNotice`). |
| `shell-mpc/native_fx_cells.h:15-40` | 18-entry `kFxLayouts[]`, `fxStackedCellH`, `kFxSide*` | Replaced by 2 canonical panel layouts (`1 = EffectPanel`, `2 = SplitterLanes`) with fixed slot coordinates. |
| `shell-mpc/overlay/fx_editor_model.h:63-78,112-186,236-243,500-530` | `powerRect()`, `removeRect()`, `rackRect()`, `tabsRect()`, `pathRect()`, `nameRect()`, `noticeRect()`, `sideMode()`, `sideFits()`, `sideLines()`, `sideHeight()`, `nativeBandShown()`, `nativeBandRect()`, `displayShown()` | Legacy per-layout stacking/side geometry and compressor-band special case; replaced by fixed panel layout geometry (`fx_native_layout.h` / `FxEditorModel::layout()`). |
| `shell-mpc/native_ui_params.h:92-93` | `kFxBandBase` (`3444..3475`, 32 handles), `kFxBandMode` (`3476`) | Compressor `Band` (`LOW`/`MID`/`HIGH`) becomes a normal Choice slot (`Choice 2`, `Parameter 3073`) instead of 32 per-item band handles + 5 segmented buttons. Keep `kFxBandBase..kFxBandMode` range reserved in `native_ui_params.h` so `kPzAction` onward never renumbers; delete polling/display/write branches in `synthyboy_mpc.cpp:2140-2141,2677-2681,4386-4395,6517-6527`. |
| `scripts/validate_synthyboy_skin.py:275` | `("defs_fx.json:fxNativeGalleryCard", "name")` entry in `COVER_ALLOWLIST` | **Delete allowlist entry** once `fxNativeGalleryCard` is removed; add `"fxHeader"` to `HEADER_FORMS` (`scripts/validate_synthyboy_skin.py:56-60`). |
| `skin/TUI.json` (`replacementStrings`) | 31 stale entries for `Parameter 3065..3185` (every `3061 + 4*k`, `k = 1..31`) | Were per-item Rack choice strings for items 1..31; **delete** so repurposed handles `3065, 3069, 3073, 3077` render dynamic `effGetParamDisplay` text instead of `"MAIN"/"BUS 1"`. |

### 1.4 Obsolete & Unreferenced PNG Assets to Delete from `skin/` (56 Files)

Verified by cross-tab scan of all `skin/*.json` files (zero non-FX references):

1. **Already unreferenced on disk (5 files):** `skin/fx_add_popup_marker.png`, `skin/fx_editor_modal_marker_1.png`, `skin/fx_editor_modal_marker_2.png`, `skin/fx_editor_modal_marker_3.png`, `skin/fx_rack_popup_marker.png`.
2. **FX-only 64 px dial filmstrips (4 files, 8.13 MB decoded RGBA saved!):** `skin/play_sub_level_64.png`, `skin/play_sub_level_64_disabled.png`, `skin/play_sub_pan_64.png`, `skin/play_sub_pan_64_disabled.png` (FX switches to shared `play_sub_level_76.png` / `play_sub_pan_76.png`, already used by `defs_osc.json` and `defs_env.json`, with 1 translucent off veil instead of `_disabled` strips).
3. **Old FX chain & gallery artwork (12 files):** `skin/fx_chain_add.png`, `skin/fx_chain_back.png`, `skin/fx_chain_bypassed.png`, `skin/fx_chain_bypassed_selected.png`, `skin/fx_chain_gallery_card.png`, `skin/fx_chain_move.png`, `skin/fx_chain_off.png`, `skin/fx_chain_on.png`, `skin/fx_chain_page_1.png`, `skin/fx_chain_page_2.png`, `skin/fx_chain_selected.png`, `skin/fx_chain_unselected.png`.
4. **Old FX header & cell artwork (11 files):** `skin/fx_header_power_off.png`, `skin/fx_header_power_on.png`, `skin/fx_active_off.png`, `skin/fx_active_off_disabled.png`, `skin/fx_active_on.png`, `skin/fx_active_on_disabled.png`, `skin/native_action_6ff2dbde284ebae1842f.png` (old REMOVE button), `skin/selector_dropdown_294x44.png`, `skin/selector_dropdown_294x44_disabled.png`, `skin/name_value_box_80x48.png`, `skin/name_value_box_80x48_disabled.png`.
5. **Deprecated FX-only segmented `RadioButton` panel/band faces (24 files):**
   - `skin/choice_segmented_main_95832d038fbf7e65_{200,300}x56_{on,off}.png` (4)
   - `skin/choice_segmented_tone_43c973a325d9bf64_{200,300}x56_{on,off}.png` (4)
   - `skin/choice_segmented_bands_c4190247ea4a113c_200x56_{on,off}.png` (2)
   - `skin/choice_segmented_upward_ae92836f6519b6cc_200x56_{on,off}.png` (2)
   - `skin/choice_segmented_output_5dbf351336f2e66e_300x56_{on,off}.png` (2)
   - `skin/choice_segmented_mid_2_3cb728a64a3761dd_200x56_{on,off}.png` (2)
   - `skin/choice_segmented_mod_a4d1abed0b2be4c4_200x56_{on,off}.png` (2)
   - `skin/choice_segmented_low_5fbdda1b8c72e849_103x56_{on,off}.png` (2)
   - `skin/choice_segmented_mid_f78628ad511eefec_103x56_{on,off}.png` (2)
   - `skin/choice_segmented_high_b43e72eed0488d78_104x56_{on,off}.png` (2)

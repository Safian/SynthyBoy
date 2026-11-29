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

---

## 2. Target Visual Design & Native Component Architecture

### 2.1 Reference Artwork Analysis

- **`reverb-target-design.webp` (full-screen target):**
  - **Top Chain Row (hamburger-less):** horizontal sequence of dark rounded slate tiles, each showing a crisp minimalist line icon above a short uppercase name (`DIST`, `FILTER`, `COMP`, `CHOR`, `DELAY`, `REVERB`), joined by thin horizontal cyan connector segments. The selected tile (`REVERB`) carries an `accent.cyan` (`#2ee6f0`) border, subtle cyan-tinted interior, and cyan icon/text. Immediately after the last tile sits a connector segment and a square-ish dark rounded `+` tile.
  - **Bottom Effect Panel:** one full-width dark rounded card containing:
    - Top-left: vertical `accent.cyan` bar + bold uppercase effect name (`REVERB`).
    - Below title: shaded dropdown (`Hall ▾`, matching `components/native/selector`).
    - Center-left: inset dark rounded display window showing decaying cyan vertical bars (reverb tail visualization).
    - Right: 5 circular rotary dials in a single horizontal row (`Pre-Delay`, `Decay`, `Damp`, `Width`, `Mix`), each with a cyan value arc, centered parameter label underneath, and a dark rounded value pill (`12 ms`, `2.8 s`, `45 %`, `120 %`, `35 %`) beneath the label.
- **`chain-detail.png` (tile close-up):** confirms tile proportions (~1.6:1 width:height), centered minimalist icon above uppercase label, 2 px cyan outline + soft interior tint on selected tile, 2 px horizontal cyan connector line centered vertically between tiles, and square-ish `+` tile on the right.
- **`vital-fx-a.png` / `vital-fx-b.png` (panel layout inspiration only):** motivates grouping per-effect controls into **Left Mode/Sync Dropdowns + Center Live Display + Right Parameter Dials** (e.g., Chorus voices/tempo/sync left + modulation/filter display + feedback/mix/cutoff/spread/depth/delays; Compressor mode/bands left + transfer/band display + attack/release/thresholds/ratios/mix; Delay tempo/mode left + echo display + feedback/mix/cutoff/spread; Distortion type/filter-order left + waveshaper display + drive/mix/filter knobs; EQ band modes left + response display + cutoff/gain/resonance; Filter model/style left + filter response + cutoff/reso/drive/mix; Flanger/Phaser sync/rate left + comb/notch display + feedback/mix/center/depth/offset).

### 2.2 Exact `1280×628` Tab Geometry (MPC XL)

All coordinates below are in **FX tab space** (`1280×628`, anchored at screen `y = 110..738`). Every control uses an existing or newly added shared component under `components/native/*` (`AGENTS.md:87-89`, no screen-drawn control faces).

```
y=0..56     ┌─────────────────────────────────────────────────────────────────────────┐
            │ EFFECT   [MAIN][BUS 1][BUS 2]                           [<] [>] [⏻] [🗑] │  Zone 1: fxHeader (56 px)
            └─────────────────────────────────────────────────────────────────────────┘
y=64..160   ┌─────────────────────────────────────────────────────────────────────────┐
            │ [DIST]──[FILTER]──[COMP]──[CHOR]──[DELAY]──[REVERB*]──[+]               │  Zone 2: fxChainRow (96 px)
            └─────────────────────────────────────────────────────────────────────────┘
y=168..620  ┌─────────────────────────────────────────────────────────────────────────┐
            │ ┃ REVERB                     [ MAIN ][ TONE ][ MOD ]     [ RACK: MAIN▾] │  Panel Header (56 px)
            │ ┌──────────┐ ┌─────────────┐  (●)     (●)     (●)     (●)     (●)       │  Row 1: Slots 0..4
            │ │ Hall   ▾ │ │ ▌▌▌▌▍▍▎▎▏▏  │Pre-Dly  Decay   Damp    Width    Mix       │  (y=240..404)
            │ └──────────┘ │   Display   │ [12ms]  [2.8s]  [45%]   [120%]  [35%]      │
            │  Choice 1..3 │  (292×248)  │  (●)     (●)     (●)     (●)     (●)       │  Row 2: Slots 5..9
            │  (y=320..544)└─────────────┘  (hidden on 1-row pages like Reverb MAIN)  │  (y=420..584)
            └─────────────────────────────────────────────────────────────────────────┘  Zone 3: fxEffectPanel (452 px)
```

| Zone | Component Def | Tab Rect (`x y w h`) | Exact Child Layout & Component Source |
|---|---|---|---|
| **Zone 1 — Screen Header** | `fxHeader` | `0 0 1280 56` | `components/native/header` (`height=56, padding=8, content=40, gap=8`, `components/sizes.json:726-729`): Left `EFFECT` title (`8 8 100 40`, `font.page_title`, `text.value`); Centre-left Rack View Switcher `MAIN` / `BUS 1` / `BUS 2` (`segment` buttons `120 8 80 40`, `208 8 80 40`, `296 8 80 40`, hidden when `InBand == 1` and replaced by `< SPLITTER` `120 8 116 40` + breadcrumb `244 8 360 40`); Right selected-effect `IconButton`s (`40×40`, `y=8`): `<` (`1080`), `>` (`1128`), Power (`1176`), Trash (`1224`). |
| **Zone 2 — Chain Row** | `fxChainRow` | `0 64 1280 96` | `components/native/fx_chain_tile` (hamburger-less): 8 visible tile slots (`132×84` at `x = 12 + i*148, y = 6`), 8 connectors (`16×6` at `x = 144 + i*148, y = 45`), inline `+` tile (`72×84` at `x = 12 + count*148, y = 6` for `count = 0..7`, and at `x = 1196, y = 6` when `count = 8` and pool not full). Symmetric 12 px left/right margins (`12 + 8×132 + 8×16 + 72 = 1268`). |
| **Zone 3 — Effect Panel** | `fxEffectPanel` | `8 168 1264 452` | `components/native/panel` (`surface.panel` + 1 px `panel.border` keylines, zero large panel PNG) + `components/native/fx_panel`: Header strip (`y=0..56`): `accent.cyan` bar (`16 12 4 32`), Title (`30 8 280 40`), Notice (`316 12 236 32`), shared 3-tab strip (`560/678/796`, `112×36`, `y=10`), Rack Move dropdown (`1072 8 176 40`, `Selector`). |
| **Panel Left Choices** | `fxChoiceDropdown` ×4 | `(16, 72/152/232/312, 204, 64)` | `components/native/selector` (shaded gradient dropdown `204×44` + 16 px left-aligned caption above, centred value inside, `chevron_gap = 4`, `AGENTS.md:77-81`). Opens `nativeListOverlay`. |
| **Panel Display Aperture** | `ui::FxDisplay` (overlay) | Panel `(236, 72, 292, 248)` → Screen `(244, 350, 292, 248)` | Plugin-drawn `shell-mpc/ui/fx_display.h` inside dark rounded `surface.control` frame. Zero host nodes (drawn on DRM overlay plane). |
| **Panel Control Grid** | `fxPanelControls` (10 slots) | Row 1: `(544 + col*142, 72, 136, 164)`<br>Row 2: `(544 + col*142, 252, 136, 164)` | `components/native/fx_dial_pill` (`76×76` shared knob `play_sub_level_76.png` / `play_sub_pan_76.png` at `(30, 4)`, centered caption `(0, 86, 136, 24)`, rounded pill `fx_value_pill_112x36.png` at `(12, 114, 112, 36)` + centered Value Label). Slots `3,4,7,8,9` also carry a gated `fxTogglePill` (3 nodes) for On/Off switches. |
| **Splitter Band Lanes** | `fxNativeBandLane` ×3 | Panel `(8, 64 + l*70, 1248, 64)` | `components/native/band_lane` trimmed to 8 cards/lane + 1 FilmStrip tile face (`y=232..442` tab coords); splitter params reuse Row 2 Slots `5..8` below (`y=452..616`). |
| **Off Veil** | `Image` (`fxOffVeil`) | `8 224 1264 396` | Single translucent `Image` over the panel body (`acceptsHWFocus: "No"`), gated on `kFxEditorPower == 0 && HasSelection == 1`, reusing `osc_off_veil.png` (or 16×16 shared translucent PNG if stretch-confirmed via `mpc-expert`). |

### 2.3 Shared Native Components to Add or Extend (Recipes + Catalogue)

Every control face is generated by its component recipe from `components/colors.json` + `components/sizes.json` (`components/AGENTS.md:15-17`, `AGENTS.md:87-89`):

1. **Extend `components/native/button/button.py` (`action_art`, lines `146-165`) & `components/native/icon_button/icon_button.py` (`ICONS`, line `13`):**
   - Add three icon geometries to `button.art` in `components/sizes.json:666-713` and `action_art`:
     - `"trash"`: minimalist bin outline + lid + 2 vertical ribs (`stroke = 2.2`, scaled to 40×40).
     - `"move_left"`: left-pointing chevron `<` (`stroke = 2.6`, scaled to 40×40).
     - `"move_right"`: right-pointing chevron `>` (`stroke = 2.6`, scaled to 40×40).
   - Add filled enabled + disabled samples at `height.intermediate` (40 px) to `components/native/icon_button/catalog.json`, update `docs/ui-components/icon_button.md`, and emit skin assets `skin/hdr_fx_{power_on,power_off,power_dis,trash,trash_dis,left,left_dis,right,right_dis}_40x40.png` (9 tiny 40×40 PNGs = 57.6 KB RGBA total!).
2. **Extend `components/native/header/header.py` (`RIGHT_KINDS`, line `25`, `right_face`, line `94`) & `components/native/header/catalog.json`:**
   - Support `{"kind": "icon", "icon": "power"|"trash"|"move_left"|"move_right", "state": "on"|"off"|"disabled"}` in `right` zone.
   - Add the `"fx-page"` spec (`EFFECT` + `MAIN|BUS 1|BUS 2` segments + `<` `>` `power` `trash` right icons) to `components/native/header/catalog.json` and document it in `docs/ui-components/header.md` (removing FX from "Not yet: FX and Play" at `header.md:3`).
3. **New component `components/native/fx_chain_tile/` (`fx_chain_tile.py`, `catalog.json`, `img/`, `docs/ui-components/fx_chain_tile.md`):**
   - Style tokens added to `components/sizes.json` (`fx_chain.*`) and `components/colors.json` (`fx_tile.*` referencing `surface.panel`, `panel.border`, `accent.cyan`, `text.value`, `text.muted`):
     - Tile faces (`132×84`, radius `10`): `skin/fx_tile_idle_132x84.png`, `skin/fx_tile_selected_132x84.png` (2 px `accent.cyan` border + subtle cyan vertical tint), `skin/fx_tile_bypassed_132x84.png`, `skin/fx_tile_bypassed_sel_132x84.png`.
     - Add tile face (`72×84`, radius `10`, centered `+` glyph): `skin/fx_tile_add_72x84.png`.
     - Horizontal connector (`16×6`): `skin/fx_tile_connector_16x6.png` (2 px `accent.cyan` gradient line matching `chain-detail.png`).
     - Minimalist 17-frame icon FilmStrip (`48×32` per frame → `48×544` total = 104 KB RGBA!) in two tints (`skin/fx_tile_icons_idle_17f.png` in `text.caption`, `skin/fx_tile_icons_sel_17f.png` in `accent.cyan`): frame 0 blank, frames 1..13 = Chorus (double wave), Compressor (3 vertical bars), Delay (2×4 dot grid), Distortion (waveshaper curve), EQ (3-node curve), FX Filter (resonant LP slope), Flanger (comb teeth), Phaser (allpass wave), Reverb (isometric cube), Hyper/Dimension (layered diamonds), Utility (stereo width arrows), Bode (shifted spectrum bars), Convolve (decaying impulse wave); frames 14..16 = Splitters L/H (2 bands), L/M/H (3 bands), M/S (M|S bars).
4. **New component `components/native/fx_dial_pill/` (`fx_dial_pill.py`, `catalog.json`, `img/`, `docs/ui-components/fx_dial_pill.md`):**
   - Composes `components/native/level/level.py` (`play_sub_level_76.png` / `play_sub_pan_76.png`, `AGENTS.md:73`: labels below knob stay centred!) with a token-driven rounded value pill (`skin/fx_value_pill_112x36.png`: fill `field.surface`, border `field.border`, radius `radius.field`).
   - Also provides the compact `fxTogglePill` (`112×44` pill toggle using `components/native/button/button.py` `action_art(look="active"|"shaded")`, emitting `skin/fx_toggle_on_112x44.png` / `skin/fx_toggle_off_112x44.png`).
5. **New component `components/native/fx_panel/` (`fx_panel.py`, `catalog.json`, `img/`, `docs/ui-components/fx_panel.md`):**
   - Composes `components/native/panel/panel.py` (flat `surface.panel` + `panel.border` keylines, zero large panel PNG!) + vertical cyan title accent bar (`skin/fx_panel_accent_4x32.png`) + shared 3-tab switcher faces (`skin/fx_subtab_on_112x36.png`, `skin/fx_subtab_off_112x36.png` via `button.action_art(look="active"|"shaded")`) + `Selector` dropdown faces (`skin/fx_dropdown_204x44.png` for left choices, `skin/fx_dropdown_176x40.png` for panel rack route, both via `selector.render_dropdown_variant` shaded gradient!).
6. **Update `components/native/band_lane/band_lane.py` & `components/sizes.json:946-968`:**
   - Reduce `band_lane.max_cards` from `13` → `8`, widen `band_lane.card_pitch` cleanly across `1248 px`, and collapse the 8 separate tile-face `Image`s into ONE 9-frame `FilmStrip` `skin/band_lane_tiles_9f.png` (`190×576`, 438 KB RGBA — same memory as 9 individual PNGs, −21 skin nodes across 3 lanes).

---

## 3. Add Logic, Header Actions, Parameter Handle Contract, and Rack Architecture

### 3.1 Engine & Parameter Capability Audit (Existing vs Required)

| Capability | Engine (`core/include/synthyboy/fx_rack.h`) | Existing Plugin/Params (`shell-mpc/`) | What Must Be Added / Changed |
|---|---|---|---|
| **Add effect (`+` tile → `nativeListOverlay`)** | **Supported:** `fxAddModule(plain, type, rack, writes)` (`fx_rack.h:73`), `fxMove` for splitters (`fx_rack.h:81`). | **Mostly supported:** `kFxChain + fxchain::Menu` (`Parameter 3273`) is **already** in `choicelist::kSlotHandles[129]` → `ListOpen = Parameter 4043` (`native_choice_list.h:44`); `populateChoiceList` (`synthyboy_mpc.cpp:6973-6986`) already lists `offeredKinds` as `"ADD EFFECT"`. | **Fix rack target in `FxUi::addEffect` (`fx_ui.h:1416-1444`):** currently hardcodes rack `0` (`fxAddModule(..., 0, ...)` and `fxMove(..., 0, inMain, ...)`). Change to append to `activeRack_` (`0=Main, 1=Bus 1, 2=Bus 2`), or `scope_` when inside a splitter band. Remove gallery fallback (`galleryOpen_`, `FilteredAdd`, `MainGallery`). |
| **Power (on/off) of selected effect** | **Supported:** `fxSetOn(plain, item, on, writes)` (`fx_rack.h:83`). | **Supported:** `fxheader::Power` (`native_fx_header.h:61`), `FxUi::setPower` (`fx_ui.h:401`), `kFxEditorPower` (`Parameter 3661`, `native_ui_params.h:126`). | Collapse 32 per-item Power handles to **1** handle (`Parameter 3060`) + 0/1 `HasSelection` gate (`Parameter 3083`). Keep operable when effect is off (`shell-mpc/ui/AGENTS.md:29`). |
| **Trash (delete) selected effect** | **Supported:** `fxRemoveSlot(plain, slot, writes)` (`fx_rack.h:75`) for pool slots; `fxSetOn(false)` + leave band for instance-0 modules (`fx_ui.h:423-449`). | **Supported:** `fxheader::Remove` (`native_fx_header.h:56`), `FxUi::removeSelected` (`fx_ui.h:423-449`). | Collapse 32 per-item Remove handles to **1** handle (`Parameter 3063`, `ResetOnGestureEnd`). **Important fix (`native_fx_header.h:50`):** currently `cell(Remove)` returns empty when `!on()`, disabling Trash on a bypassed effect! Allow Trash whenever `HasSelection == 1` (even when bypassed). |
| **Move Earlier (`<`) / Move Later (`>`)** | **Supported:** `fxMove(plain, item, rack, index, writes)` (`fx_rack.h:81`) renumbers `fx.order` and `fxiNN.order` cleanly within any rack (0..9). | **Missing from header params:** previously done by touch-dragging `FX Chain Move` (`fx_ui.h:1512-1534`). | **Add** `fxheader::MoveLeft` (`Parameter 3064`), `fxheader::MoveRight` (`Parameter 3066`), and read-only 0/1 gates `CanMoveLeft` (`Parameter 3067`), `CanMoveRight` (`Parameter 3068`). **Add `FxUi::moveSelected(IInstanceView&, int delta)`** (`delta = -1 \| +1`): finds `selectedItem_` in its current rack (`activeRack_` or `scope_`), calls `fxMove(..., rack, curIdx + delta, writes)`, keeps `selectedItem_` selected, and updates `windowStart_` if needed. **Allow moving bypassed effects too** (remove old `fxItemOn` restriction from `dragEnabled_` at `fx_ui.h:726`). |
| **Racks: Main / Bus 1 / Bus 2 (+ Splitter Bands 3..9)** | **Supported:** `kNumPoolRacks = 3` (`Main, Bus 1, Bus 2`), `kNumFxRacks = 10` (`+ 7` band racks for instance-0 non-splitters, `fx_rack.h:18-20`). | Currently dumps all 3 buses into one flat chain (`fx_ui.h:558-570`) and has 32 per-item `Rack` dropdowns (`Parameter 3061..3185`). | **Two-part rack UX (see §3.2):** (1) Screen Header `MAIN \| BUS 1 \| BUS 2` switcher (`Parameter 3070`) filters the chain row to ONE serial bus at a time so connector lines truthfully depict serial signal flow; (2) single Effect Panel `RACK` move dropdown (`Parameter 3061`, `ListOpen = Parameter 4044`) moves the selected effect to any allowed rack (3 buses for pool/splitters, 10 racks incl. splitter bands for instance-0 modules) and follows it there. |

### 3.2 Where the Rack Choice Goes (Main / Bus 1 / Bus 2)

1. **Viewing a rack's chain (`MAIN` / `BUS 1` / `BUS 2`) → Screen Header (`fxHeader`, centre-left):**
   - Rendered as a 3-button `header` `segment` switch (`MAIN`, `BUS 1`, `BUS 2`, `80×40` px each at `x = 120, 208, 296`, `y = 8`, active look `button.action_art(look="active")`, matching Mod's `ALL | BY SOURCE | BY DEST` in `docs/ui-components/header.md:116`).
   - Bound to `ActiveRack` (`Parameter 3070`, integer `0..2`).
   - **Why here:** `reverb-target-design.webp` connects tiles with serial signal-flow lines (`DIST — FILTER — COMP — CHOR — DELAY — REVERB — +`). Showing one bus per view guarantees that every connected tile is genuinely in series in the engine, keeps typical chains at 1–6 effects (fitting all 8 visible tiles with zero paging), and makes `+` unambiguously append to the currently viewed bus (`Main`, `Bus 1`, or `Bus 2`).
   - When the user enters a Splitter Band (`scope_ >= 3`, by tapping a `BandLane` tile/card on a Splitter), `InBand` (`Parameter 3071 == 1`) hides `MAIN | BUS 1 | BUS 2` and shows `< SPLITTER` (`Parameter 3072`) + the band breadcrumb (`Parameter 3082`, e.g. `"L/M/H > MID"`).
2. **Moving the selected effect to another rack → Effect Panel Header right (`fxPanelRackDropdown`):**
   - One compact shaded dropdown (`176×40` at panel `(1072, 8)`, `Data = Parameter 3061`, `ListOpen = Parameter 4044`), displaying `"MAIN"`, `"BUS 1"`, `"BUS 2"`, or `"L/H LOW"`..`"M/S SIDE"`.
   - Tapping it opens `nativeListOverlay` (`"RACK"`, `synthyboy_mpc.cpp:6953-6970`) populated dynamically with `state.rackCount()` choices (3 for pool slots/splitters, 10 for instance-0 non-splitters). Choosing a target rack calls `FxUi::moveToRack(inst, target)` and switches `activeRack_` / `scope_` to follow the moved effect.

### 3.3 Complete Parameter Handle Contract (Zero Parameters Added Past `4083`)

`scripts/validate_synthyboy_skin.py:33` enforces `SKIN_PARAM_MAX = 4096`, and `shell-mpc/native_ui_params.h:216-218` currently ends at `Parameter 4083` (`kListCurrent` = `4077..4083`). Collapsing 32-item `kFxHeader` (`3058..3187`) and removing `fxchain::Gallery` (`3257..3272`) frees **144 existing handles** inside those blocks, including **31 existing `ListOpen` slots** already registered in `choicelist::kSlotHandles` (`shell-mpc/native_choice_list.h:45-46`). **No parameter index outside `kFxHeader`/`kFxChain`/`kFxValueBase..kFxLayout` shifts.**

| Block & Host `Parameter N` | Offset (`N − 2719`) | Symbol | Range / Steps | `ListOpen` (`kSlotHandles`) | Purpose & Skin Binding |
|---|---:|---|---|---|---|
| `2739..2748` | `20..29` | `kFxValueBase + 0..9` | continuous / 0..1 | — | Unified control slots `0..9` (Uni dial, Bi dial, Toggle, Number). |
| `2755..2764` | `36..45` | `kFxKindBase + 0..9` | `0..4` (`kFxKindLast=4` for FX slots) | — | Slot kind gate (`0=Hidden, 1=UniDial, 2=BiDial, 3=Toggle, 4=Number`). |
| `2771` | `52` | `kFxLayout` | `0..2` | — | Panel body layout (`0=Empty, 1=EffectPanel, 2=SplitterLanes`). |
| `2772..2819` | `53..100` | `kFxDomainBase + 0..47` | unchanged | `3922..3960` | **Kept unchanged in C++ for Filter 1/2 (`nativeFilterMenu`, `synthyboy_mpc.cpp:2296`)**; no longer bound in `defs_fx.json`. |
| `3058` | `339` | `kFxHeader + Source` | `0..32` | — | Selected item (`0` empty, `1..32` active; tracks card switches for Q-Link refresh). |
| `3059` | `340` | `kFxHeader + Layout` | `0..2` | — | `0=Empty, 1=EffectPanel, 2=SplitterLanes`. |
| `3060` | `341` | `kFxHeader + Power` | `0/1` switch | — | Selected effect Power (`fxHeader` Power IconButton). |
| `3061` | `342` | `kFxHeader + Rack` | `0..9` | **`4044`** (`slot 130`) | Selected effect Move-To-Rack (`fxPanelRackDropdown` → `nativeListOverlay`). |
| `3062` | `343` | `kFxHeader + Page` | `0..2` (`stepFloat=0.5`) | — | Sub-panel tab index (`0=Tab0, 1=Tab1, 2=Tab2`). |
| `3063` | `344` | `kFxHeader + Remove` | `0/1` (`ResetOnGestureEnd`) | — | Selected effect Trash / Delete (`fxHeader` Trash IconButton). |
| `3064` | `345` | `kFxHeader + MoveLeft` | `0/1` (`ResetOnGestureEnd`) | — | Move selected effect earlier (`<` IconButton). |
| `3065` | `346` | `kFxHeader + Choice0` | dynamic | **`4045`** (`slot 131`) | Panel Choice Slot 0 (`fxChoiceDropdown` #0 → `nativeListOverlay`). |
| `3066` | `347` | `kFxHeader + MoveRight` | `0/1` (`ResetOnGestureEnd`) | — | Move selected effect later (`>` IconButton). |
| `3067` | `348` | `kFxHeader + CanMoveLeft` | `0/1` read-only | — | Exact 0/1 gate for `<` enabled vs disabled face. |
| `3068` | `349` | `kFxHeader + CanMoveRight` | `0/1` read-only | — | Exact 0/1 gate for `>` enabled vs disabled face. |
| `3069` | `350` | `kFxHeader + Choice1` | dynamic | **`4046`** (`slot 132`) | Panel Choice Slot 1 (`fxChoiceDropdown` #1 → `nativeListOverlay`). |
| `3070` | `351` | `kFxHeader + ActiveRack` | `0..2` | — | Screen Header Rack View (`0=MAIN, 1=BUS 1, 2=BUS 2`). |
| `3071` | `352` | `kFxHeader + InBand` | `0/1` read-only | — | Exact 0/1 gate (`1` inside splitter band `scope_ >= 3`). |
| `3072` | `353` | `kFxHeader + ExitBand` | `0/1` (`ResetOnGestureEnd`) | — | `< SPLITTER` back action in Screen Header. |
| `3073` | `354` | `kFxHeader + Choice2` | dynamic | **`4047`** (`slot 133`) | Panel Choice Slot 2 (`fxChoiceDropdown` #2, incl. Compressor `BAND`). |
| `3074` | `355` | `kFxHeader + TabCount` | `0..3` read-only | — | `0/1`: tab strip hidden; `2`: 2 tabs; `3`: 3 tabs. |
| `3075, 3076, 3078` | `356,357,359` | `kFxHeader + Tab{0,1,2}Label` | revision fraction | — | Dynamic tab names (`MAIN`, `TONE`, `MOD`, `BANDS`, `UPWARD`, `OUTPUT`, `MID 2`, `SHAPE`, `SHIFT`, `DELAY`, `TAIL`). |
| `3077` | `358` | `kFxHeader + Choice3` | dynamic | **`4048`** (`slot 134`) | Panel Choice Slot 3 (`fxChoiceDropdown` #3 → `nativeListOverlay`). |
| `3079` | `360` | `kFxHeader + Title` | revision fraction | — | Panel title (`REVERB`, `DISTORTION`, ... via `effGetParamDisplay`). |
| `3080 / 3081` | `361 / 362` | `kFxHeader + Notice / HasNotice` | text / `0/1` gate | — | Convolve missing-content notice + exact 0/1 gate (`IndexedEnabling/1/2/`). |
| `3082` | `363` | `kFxHeader + BandPath` | revision fraction | — | Band scope breadcrumb (`L/M/H > MID`). |
| `3083` | `364` | `kFxHeader + HasSelection` | `0/1` read-only | — | Exact 0/1 gate (`1` when active rack has ≥ 1 effect; never `NonZero`). |
| `3084..3087` | `365..368` | `kFxHeader + ChoiceGate[0..3]` | `0/1` read-only | — | Exact 0/1 presence gates for `Choice0..Choice3`. |
| `3223` | `504` | `kFxChain + View` | `0..2` | — | `0=Hidden, 1=CanAdd (+ shown), 2=Full (no +)`. |
| `3224` | `505` | `kFxChain + Count` | `0..8` | — | Number of visible effect tiles (`0..8`) in the active rack window. |
| `3225..3232` | `506..513` | `kFxChain + Select[0..7]` | `0/1` action | — | Tap selects tile `i`; `effGetParamDisplay` = short tile label (`DIST`, `FILTER`, `COMP`, `CHOR`, `DELAY`, `REVERB`, ...). |
| `3241..3248` | `522..529` | `kFxChain + Power[0..7]` | `0/1` read-only | — | Bypassed/powered visual state of tile `i`. |
| `3257..3264` | `538..545` | `kFxChain + Icon[0..7]` | `0..16` (17 frames) | — | Reuses freed `Gallery[0..7]`: minimalist icon FilmStrip frame (`1..13` effects, `14..16` splitters). |
| `3265..3272` | `546..553` | `kFxChain + Selected[0..7]` | `0/1` read-only | — | Reuses freed `Gallery[8..15]`: exact 0/1 gate for selected cyan tile face + cyan icon/label. |
| `3273` | `554` | `kFxChain + Menu` | `0..16` | **`4043`** (`slot 129`) | `+` Add Tile `Data` handle → opens `nativeListOverlay` (`"ADD EFFECT"`). |
| `3661` | `942` | `kFxEditorPower` | `0/1` read-only | — | Selected effect power gate (`IndexedEnabling/0/2/Parameter 3661` shows `fxOffVeil`). |
| `3663..3761` | `944..1042` | `kFxBandLanes` | `3 × 33` unchanged | — | Splitter band lanes (`0..7` cards bound per lane; `8..12` left idle so `kLfoPick` onward never shifts). |

*Note on `Choice0..Choice3` (`3065, 3069, 3073, 3077`):* their 31 stale per-item `replacementStrings` entries in `skin/TUI.json` (`3065..3185`) **must be deleted** so the host renders dynamic `effGetParamDisplay` text on the closed dropdowns (proven on Osc/Mod/Play/Voice, `docs/dsp-knowledge/skin-host-behaviour.md:11-17`). `Parameter 3061` (`Rack`) also drops its static `replacementStrings` because `effGetParamDisplay` already returns `fxl::rackName(state.rack)` (`synthyboy_mpc.cpp:4745-4746`).

---

## 4. Page-Loading Audit (10-Point Checklist, Expander Counts & Fixes)

### 4.1 Ordered-Pairs Expander Measurements (Including `repeats`)

Run over `skin/TUI.json` + all 13 `skin/defs_*.json` with `object_pairs_hook=list` (method in `docs/review/page-load-pattern.md:91-218`, extended to multiply `comp_def["repeats"]` per `AGENTS.md:137` and `docs/dsp-knowledge/mpc-display.md:637`):

| Subtree | Baseline (`55796829`, w/ `repeats`) | Redesigned Target (w/ `repeats`) | Reduction |
|---|---:|---:|---:|
| Tab root (`FX Native Surface` + markers/sentinels + gallery headline) | 6 | 5 | −1 |
| Screen header (`fxNativeHeader` ×32 → `fxHeader` ×1) | 1,024 | **16** | **−98.4%** |
| Chain bar (`fxNativeChainRow` + 6 legacy buttons/images → 8-slot `fxChainRow` + connectors + inline `+`) | 185 | **76** | **−58.9%** |
| Gallery (`fxNativeGalleryRow1/2` × `repeats: 8`) | 50 | **0** | **−100.0%** |
| Effect panel (`NativeActive/Inactive fxNativeParameterCells` 1,435 → `fxEffectPanel` 1 frame + header/tabs/rack 13 + 4 choices 20 + 10-slot bank [10 Uni + 6 Bi + 5 Toggle = 96] + veil 1 + empty hint 1) | 1,435 | **136** | **−90.5%** |
| Splitter band lanes (`fxNativeBandLane` ×3, 13 cards + 8 tile images → 8 cards + 1 tile FilmStrip) | 432 | **126** | **−70.8%** |
| **Total FX Tab Expanded Nodes** | **3,132** (3,090 plain) | **359** | **−88.5%** |
| **Hidden-at-0 Nodes (`UndH`)** | **3,121** (99.6%) | **~248** | **−92.1%** |
| **Unique PNGs / Total Image Refs / Decoded RGBA** | **72 / 2,382 / 10.40 MB** | **~33 / ~140 / ~4.8 MB** | **−54% / −94% / −54%** |

*(All `repeats` in `defs_fx.json` — `L3627` and `L3684`, both `repeats: 8` on the deleted gallery rows — are eliminated, so plain count == real expanded count = **359**, well below the `≤ 450` ceiling in `AGENTS.md:137`.)*

### 4.2 Audit Against the 10-Point Page-Loading Checklist (`AGENTS.md:137-146`)

| # | Checklist Rule | Current Status & Exact Violation (`file:line`) | Exact Fix in Redesign |
|---:|---|---|---|
| **1** | **Compact tab tree** (≤ ~450 expanded nodes incl. `repeats`, never > 1,000) | **FAIL:** **3,132** real expanded nodes (heaviest single tab in skin; Key 61 arrival 1.15–1.34 s, `docs/review/page-load-pattern.md:235,278`). | Collapse `defs_fx.json` to **359** expanded nodes (table above). Eliminate both `repeats: 8` gallery rows. |
| **2** | **Retarget, do not duplicate** | **FAIL:** 32× `fxNativeHeader` (`defs_fx.json:18469-22195`), 2× 179-cell `fxNativeParameterCells` (`L5647-18467`), 48 domain-specific choice cells, 13 geometric layout copies, 13 per-effect tab buttons (`L1370-1850`). | 1 retargeted `fxHeader`, 1 `fxEffectPanel`, 10 fixed control slots, 4 generic choice slots (`3065, 3069, 3073, 3077`), 1 shared 3-tab strip, 1 translucent off veil. |
| **3** | **No blank-at-0 root gates** | **FAIL:** 3,121 / 3,132 nodes (99.6%) sit under hidden-at-0 gates; `fxNativeHeader` uses `NonZero/Parameter 3059` (`defs_fx.json:1118,1268,1313`) and `NonZero/Parameter 3476` (`L1920`). | Keep `fxHeader` (`EFFECT`, `MAIN\|BUS 1\|BUS 2`), `fxChainRow` frame, and `fxEffectPanel` frame ungated at root. Gate every conditional element with exact `IndexedEnabling/1/2/` on 0/1 handles (`HasSelection = 3083`, `CanMoveLeft/Right = 3067/3068`, `InBand = 3071`, `HasNotice = 3081`, `ChoiceGate[0..3] = 3084..3087`, `Selected[0..7] = 3265..3272`), never `NonZero`. Enforce `bounds.version = 2` on every gated node (`55796829`). |
| **4** | **Lean artwork** | **PARTIAL:** Tab `backgroundData` already uses `colour: "ff090d19", image: ""` (`skin/TUI.json:14925-14931`, PASS), **but** FX carries 4 orphaned 64 px dial strips (**8.13 MB** RGBA), 24 segmented PNGs, 12 old chain PNGs, 4 `fx_active_*` PNGs. | Reuse shared `play_sub_level_76.png` + `play_sub_pan_76.png` (already in Osc/Env; 0 MB new dial strips), flat `panel.py` keylines (0 KB), 1 compact 17-frame icon strip (`fx_tile_icons_{idle,sel}_17f.png`, 208 KB total), and 1 shared off veil. |
| **5** | **Ordinary root frame** (`setUiFullOpen(false)`) | **PASS** on entry (`fx_ui.h:191`: `inst.setUiFullOpen(false)`), **missing** explicit call in `leftTab()` (`fx_ui.h:148-155`). | Keep `inst.setUiFullOpen(false)` on entry AND add `inst.setUiFullOpen(false)` in `FxUi::leftTab()` so Frame 24 can never leak across tab handoff. |
| **6** | **Read-only cache on exit** (`suspend()` + `renewInputRevisions()`) | **FAIL (severe):** `FxUi::leftTab()` (`fx_ui.h:148-155`) tears down all 4 banks to empty/0 (`setNativeFxCells(0, nullptr)`, `setNativeFxHeader({})`, `setNativeFxChain({})`, `setNativeFxBands({})`) and wipes `FxGalleryHead`. Worse, **8 in-tab action sites** (`fx_ui.h:835,893,945,981,990,1000,1007,1016`) also call `leftTab(inst)`, causing tear-down flashes inside the FX tab itself! | Add `suspend()`, `suspended()`, and `renewInputRevisions()` (matching `native_play_env_lfo.h:46-65` and `native_env_bank.h:16-42`) to `NativeCellBank` (`native_fx_cells.h`), `fxheader::Bank` (`native_fx_header.h`), `fxchain::Bank` (`native_fx_chain.h`), and `fxbands::Bank` (`native_fx_bands.h`). Add `suspendNativeFx()` to `IInstanceView` (`instance_view.h:120-127`) and call it from `FxUi::leftTab()` (disarming writes while keeping display values readable). Remove all 8 in-tab `leftTab(inst)` calls; call `renewInputRevisions()` on tab re-entry and preset-generation changes instead. |
| **7** | **Cold pre-population** | **FAIL:** `preparePlayPresentation()` (`synthyboy_mpc.cpp:2422-2467`, called at startup `:3586`, `effSetProgram` `:3960`, and chunk restore `:5431`) seeds Play and Osc A, **but does not seed FX**. First visit to FX starts with empty banks (`layout = 0`). | Add `prepareFxPresentation()` in `synthyboy_mpc.cpp` (invoked from `preparePlayPresentation()`): builds a private `overlay::FxUi` snapshot of Main rack (first active effect, or empty chain if none) and publishes `nativeFxChain`, `nativeFxHeader`, `nativeFxCells`, `nativeFxBands` with `interactive = false` (`suspended_ = true`), without claiming gestures or Q groups. |
| **8** | **Ordered batched writes** | **PARTIAL:** `nativeUiPoll` (`synthyboy_mpc.cpp:2761-2871`) reports cells before `kFxLayout` (good), **but** (a) `fxheader::Bank::poll` (`native_fx_header.h:157-158`) explicitly writes `reportValue(1, 0.0f)` blanking the header on source swap, (b) `syncNativeCells` (`fx_ui.h:1060-1067`) calls `setNativeFxCells(0, nullptr)` on every page/rack/power change, and (c) suspended banks are not guarded from emitting zero bursts. | Remove the `0.0f` blanking pulse in `fxheader::Bank::poll` and remove `setNativeFxCells(0, nullptr)` in `syncNativeCells` (rely on `NativeCellBank` atomic revision swap + `needsReport`). In `nativeFx{Header,Chain,Bands,Cells}Poll`, report values/texts/icons **before** `kFxLayout`/`kFxHeader+Layout`/`kFxChain+View`, and skip polling when `suspended()` unless `preparedFxDue` is set. |
| **9** | **Paint-window protection** (`kNativePaintWindowMs = 150 ms` + `requestNativeControlNames()`) | **FAIL:** `reportNativeValue` (`synthyboy_mpc.cpp:2330-2340`) checks `enteringLayout` (`<= 0 -> > 0`) only for `kFxHeader` and `kFxChain+View`, **omitting `kFxLayout` and all visible-to-visible switches** (switching Reverb → Distortion or `MAIN → BUS 1` never arms the 150 ms paint window!). Furthermore, `synthyboy_mpc.cpp:2847` and `:2870` call bare `requestProxyNames()` instead of `requestNativeControlNames()`. | Add `switchingFxLayout = (offset == nativeui::kFxLayout \|\| offset == nativeui::kFxHeader \|\| offset == nativeui::kFxHeader + nativeui::fxheader::ActiveRack \|\| offset == nativeui::kFxChain + nativeui::fxchain::View) && value != nativeUiReported[offset]` to arm `nativePagePaintUntil = steadyMs() + kNativePaintWindowMs`. Replace bare `requestProxyNames()` at `synthyboy_mpc.cpp:2847,2870` with `requestNativeControlNames()`. |
| **10** | **Trailing-edge metadata deferral** | **FAIL:** `qPoll` (`synthyboy_mpc.cpp:3018-3028`) routes `fxQNamesDue` to bare `requestProxyNames()` without `nativeNamesAwaitingPaint` or `pageSwitchNamesPending`, bypassing the 150 ms paint guard on card/tab switches. | Change `synthyboy_mpc.cpp:3019-3020` to call `requestNativeControlNames()` (keeps 150 ms paint-window protection while preserving fast ≤ 0.27 s in-tab card switch Q-Link names), and set `pageSwitchNamesPending = true` on FX tab entry (`previousFxSource <= 0 && currentFxSource > 0`). |

### 4.3 Additional Speedups Beyond the 10-Point Checklist

1. **BandLane FilmStrip collapse:** replacing 8 separate gated `band_lane_tile_*` `Image`s per lane in `fxNativeBandLane` with ONE 9-frame `FilmStrip` `Image` (`band_lane_tiles_9f.png`) eliminates 21 gated nodes and 21 gate expressions across the 3 lanes at identical decoded RGBA cost.
2. **Eliminate `fx editor number menu` overlay binding on FX tab:** converting the 2 integer params (`chorus.voices`, `hyperdim.unison`) to standard choice dropdowns (`fxChoiceDropdown`) removes the `NumericOverlay` reference from FX (`ovls` drops from `['fx editor number menu', 'nativeListOverlay']` to `['nativeListOverlay']`).
3. **Prune 31 dead `replacementStrings` entries in `skin/TUI.json`:** removes 310 string entries (`Parameter 3065..3185`) parsed at skin load time.
4. **Cached display cells in `FxDisplay::draw`:** every new display drawer (`Reverb`, `Chorus`, `Flanger`, `Phaser`, `HyperDim`, `Utility`, `Bode`, `Convolve`) draws inside `FxDisplay`'s single `ui::Cell` (`shell-mpc/ui/fx_display.h:193`), so the GPU overlay skips redraw whenever the selected effect's parameters are static (only Distortion's `drawLive()` peak dots tick dynamically).

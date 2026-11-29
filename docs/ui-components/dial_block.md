# DIAL BLOCK

**KIVEZETÉSRE (2026-11-29):** the Osc page no longer uses the 310 x 120 blocks: its blocks are titled panels with dials that carry their name and value under them (`level.dial_below_children`, catalogue layout `name_below`) or at their side (`level.dial_side_children`), see [screens/osc.md](screens/osc.md) and [native-panel.md](native-panel.md). No skin definition `oscNativeBlock_*` remains; this page and its pictures stay as the historical reference until the catalogue entry is removed.

A compact block of fixed size (310 x 120 px) for a group of 56 px dials and a choice, used on the oscillator page (UNISON, PHASE, WARP 1, WARP 2, GRAIN, RANDOM). Source (catalogue pictures): `components/native/dial_block/dial_block.py`, variants: `components/native/dial_block/catalog.json`. The skin definitions are hand written in `skin/defs_osc.json` (`oscNativeBlock_dial_310x120`, `_dial_choice_310x120_off`, `_dial2_choice_310x120`, `_dial_pair_310x120`); the skin JSON is the only source of the skin, the recipe documents and pictures them.

## Rules

- The title stands at the top left of the block (the panel title style of the old bottom band: 21 px, `text.caption`, upper case).
- Every dial is the 56 px dial (`play_sub_level_56.png`); its caption and value stand at its side, both labels left aligned at ONE x (64 px from the dial's left edge: the caption above, the value under it).
- A block with a choice shows the NAME of the current choice as a text line at the bottom, at the same x. The text is the touch target of the choice's list: a transparent Button (handle `ListOpen`) is the LAST child of the block, so no Label is above it (a Label above a control takes its touch on the device); there is no dropdown face, no chevron, no arrows.
- The block size is fixed (`dial_block.*` tokens in `components/sizes.json`): a dial that does not apply keeps its place and shows the disabled look (`style.dim_artwork`; in the skin: the `_off` twin with a knob that does not drag), it is never hidden. A second dial that exists only in a state (the warp PHASE dial) leaves its place empty otherwise.

## Variants

`dial` (one dial + caption / value), `dial_choice` (one dial + choice text; its `_off` twin is the disabled look), `dial2_choice` (two dials + choice text), `pair` (two dials under one title, no choice).

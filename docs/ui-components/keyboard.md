# Native Keyboard (Component & Overlay)

The Key 61 and XL use the native keyboard for macro names and LFO shapes.

Source: `components/native/keyboard/keyboard.py`; catalogue entry: `components/native/keyboard/catalog.json`; plugin side: `shell-mpc/native_text_entry.h`; tests: `scripts/tests/test_native_keyboard.py`.

## Background & Architecture

The XL host rejects plugin text setters. Key 61 support is unconfirmed. See [host text paths](../dsp-knowledge/native-text-entry.md).

The solution is a host-native on-screen keyboard built entirely from shared native `Button`, `Image`, and `Label` components. Each key press dispatches a key code float to a dedicated plugin parameter (`TextEdit Key`). The plugin updates its internal buffer and caret, incrementing the counter on `TextEdit Text`, which causes the host `Label` to re-read and display the updated string immediately.

## Layout & Specifications

- **Overlay bounds**: `0 8 1280 620` in the tab.
- **Panel Bounds**: `(164, 220, 952, 340)` centered horizontally, styled with `surface.panel` and `control.border`.
- **Key Dimensions**: Keys and the header close button use `height.medium` from `components/sizes.json`. The external context label sits above the editable value. Key rows use `gap.column` for spacing.
- **4 Key Rows (QWERTY layout)**:
  - **Row 1**: 10 keys (`80 px` wide, `x = 204..996`).
    - Layer 0: `q w e r t y u i o p`
    - Layer 1: `Q W E R T Y U I O P`
    - Layer 2: `1 2 3 4 5 6 7 8 9 0`
  - **Row 2**: 9 keys (`80 px` wide, indented `44 px`, `x = 248..952`).
    - Layer 0: `a s d f g h j k l`
    - Layer 1: `A S D F G H J K L`
    - Layer 2: `! @ # $ % & * ( )`
  - **Row 3**: Shift/Layer (`124 px`), 7 keys (`80 px`), Backspace (`124 px`).
    - Layer 0: `SHIFT`, `z x c v b n m`, `BKSP`
    - Layer 1: `SHIFT` (highlighted active), `Z X C V B N M`, `BKSP`
    - Layer 2: `ABC`, `- _ / : ; , .`, `BKSP`
  - **Row 4**: Layer Toggle (`120 px`), CLEAR (`100 px`), SPACE (`360 px`), CANCEL (`120 px`), OK (`140 px`).
    - Layer 0/1: `?123` switches to symbols.
    - Layer 2: `ABC` switches back to letters.
    - Common controls: `CLEAR` (code 97), `SPACE` (code 1), `CANCEL` (code 99), `OK` (code 98, cyan accent).

## Layer Switching via `Local/3/layer`

Layers are toggled using the official SDK local variable radio group:
- Handle: `Local/3/layer` (3 states: `0` = lower, `1` = upper, `2` = symbols).
- Visibility gating: Components specify `additionalInvalidatingHandles`:
  - `IndexedEnabling/0/3/Local/3/layer` for lowercase keys.
  - `IndexedEnabling/1/3/Local/3/layer` for uppercase keys.
  - `IndexedEnabling/2/3/Local/3/layer` for symbol keys.
  - `RangedEnabling/0/1/3/Local/3/layer` for the one ?123 key shared by both letter layers. The ABC key returns to lowercase from the symbol layer.
- Common keys (`BKSP`, `CLEAR`, `SPACE`, `CANCEL`, `OK`, Title, Text Box) are ungated and remain visible across all layers.

## Key Code Protocol

All key buttons belong to a radio group bound to `ResetOnGestureEnd/Parameter <TextEdit Key>` with `numButtonsInGroup = 100`:
- `0`: Idle (released state, restored automatically by `ResetOnGestureEnd`).
- `1..95`: Printable ASCII characters (`ord(char) - 31`, e.g. Space = 1, '!' = 2, 'A' = 34, 'a' = 66, '~' = 95).
- `96`: Backspace (`BKSP`) - deletes character before caret.
- `97`: Clear (`CLEAR`) - clears input buffer.
- `98`: OK (`OK`) - commits string to target (macro name or LFO shape) and sets context to 0.
- `99`: Cancel (`CANCEL` / Header Close) - discards edits and sets context to 0.

## Plugin-Side Handles (appended after the last handle block, `shell-mpc/native_ui_params.h`: `kTextEdit`)

1. **`TextEdit Context`** (`kTextEditContext`): 0..18 (0 = closed, 1..16 = Macro 1..16, 17 = Shape Save As, 18 = Shape Rename). Display string: the title ("NAME MACRO 1"). The instances show the keyboard while it is in range.
2. **`TextEdit Key`** (`kTextEditKey`): 0..99, `ResetOnGestureEnd`. The plugin debounces each key independently ([m-688](../measurements/README.md#m-688)).
3. **`TextEdit Text`** (`kTextEditText`): read-only. Display string: the text and the caret (the end of it when it does not fit the 31 bytes of the host).

## Skin

`scripts/sync-skin-from-components.py` generates `native keyboard overlay` in `skin/defs_common.json` and its `native_kbd_*.png` assets. The inline modal receives input (`ignoreMousePresses: false`). `host_params.py` resolves the three handles from C++ symbols.

- Macros in `skin/TUI.json` uses contexts 1–16.
- LFO 1–10 share the `lfoScreenTop3` instance in `skin/defs_lfo.json` for contexts 17–18. Play and RND have no keyboard instance.

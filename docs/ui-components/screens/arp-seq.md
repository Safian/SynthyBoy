# ARP / SEQ screen

**Tab:** Arp (`arpseq`, function key Play, third sub-tab): one tab body. See the [manual chapter](../../usermanual/en/arp-seq.md).

## What it shows

The value of `kSeqEditor + seqeditor::kView` selects the editor:

| View | Window | Group on the right |
|---|---|---|
| 2 arpeggiator | the next 16 steps for the held keys | NOTES: RANGE, SHIFT, TRANSPOSE, KEYS |
| 3 pattern, NOTES | rows ALL and eight places of the chord | STEPS, SHIFT, TRANSPOSE, KEYS |
| 4 sequencer, NOTES | lanes NOTE, VELOCITY, LENGTH | STEPS, TRANSPOSE, KEYS |
| 5 sequencer, STEP | the same | STEP, NOTE, VELOCITY, LENGTH |
| 6 pattern, STEP | as view 3 | STEP, NOTE, VELOCITY, LENGTH |
| 7 sequencer, 8 pattern, FEEL | as NOTES | STEP, STRUM, STRUM RND; FEEL (OFFSET, CHANCE, RANDOM) in place of TIME |
| 1 arpeggiator, 9 pattern, 10 sequencer, SETUP | as without SETUP | RETRIG, PATTERN and VELOCITY RAMP in place of both groups |

0 shows nothing until the page has published its state. SYNC, START, MODE or MOTION are the same in every view, the group TIME in the views 2 to 6. The order of the numbers gives every control one range of views. SETUP and the tab are states of the page, not of the preset. A control without effect is dimmed (`publishQGroup`): the group PATTERN outside a pattern, WRAP also at SHIFT 0, the beats of RETRIG in HZ, the ramp dials while it is off, DIVISION at a SWING of 50%, the dials of a step without a note, STRUM in the sequencer. SHIFT is left out for the sequencer, which does not read it.

Every control is native. The overlay draws the contents of the window, the numbers on the step buttons and the line under the playing one. It owns the touch of the window, of the buttons behind the last step and, while the page is off, of everything but the power button.

## Definitions

`skin/defs_arp.json`, generated from the `*.skin_*` tables of `components/sizes.json`. The tab is `build_arp_tab` in `components/native/tabs/tabs.py`. Both take the places from `shell-mpc/ui/arp_native_layout.h`.

## Data

- Parameters `seq.*` through the engine handles.
- `kSeqEditor`: the step editor ([native_seq_editor.h](../../../shell-mpc/native_seq_editor.h)). The binding of a value names its step and engine, so a late write never reaches another step.
- Patterns: `content.arp_steps` and `content.seq_steps`, written through `IInstanceView::setSequencerSteps` like the drawn curves (previews during a drag, one final write).
- Readout: `LiveValues::seqStep`, `seqCount`, `seqHeld`.

## MORE

The rows are commands (`seqeditor::Command`) in the shared list. The list hides the page, so the bank stays suspended with its bindings and the page runs the command when it is back.

## Tab exit

`ArpSeqUi::leftTab` ends a drag with its final write and suspends the bank.

## Q groups

TIME [RATE, GATE, SWING, CHANCE] (DIVISION beside SWING is touch only), NOTES [the first four of the group; KEYS HIGH is touch only beside three dials], STEP [STEP, NOTE, VELOCITY, LENGTH], FEEL [OFFSET, CHANCE, RANDOM] and [STEP, STRUM, STRUM RND], SETUP [RETRIG beats, WRAP, FOLD KEY] and [TIME, TARGET]. In every view bank 3 is [SYNC, MODE or MOTION, START, the page of steps] and bank 4 the header from left to right [ARP / SEQ, the lane of the window, SETUP, HOLD], which its frame surrounds. The page, the lane and SETUP are states of the page (`QRouter::kSeqPage`, `kSeqLane`, `kSeqSetup`). The page and the lane have no knob for an arpeggiator without a pattern. START has none while it is dimmed.

## C++ owners

`shell-mpc/overlay/arp_seq_ui.h`; `shell-mpc/ui/arp_native_layout.h`, `step_pattern.h`; `shell-mpc/native_seq_editor.h`; `core/include/synthyboy/sequencer.h`.

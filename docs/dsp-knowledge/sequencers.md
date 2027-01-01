# Arpeggiator and step sequencer

## Contract

- The laws (order, step length, chord copies) are pure functions in [sequencer.h](../../core/include/synthyboy/sequencer.h). The engine and the ARP / SEQ page call the same ones.
- One step clock drives both. ARP plays the held keys in the order of the mode, or a pattern over them. SEQ plays the pattern on every held key.
- START KEY counts steps from the first key. START SONG aligns steps to the song position at every block while the transport runs. A stopped transport and HZ count from the key.
- START GRID sits on the same grid, and on a beat clock that runs on from the last position while the host stands still. A pattern has the step numbers of the song. The other modes count from the key. The first chord after a reset plays its first step with the key and the second one on the next grid line; every later chord waits for the next grid line, however long the pause was ([m-1208](../measurements/README.md#m-1208)).
- KEY RETRIGGER (`seq.retrig`) starts the count again with every new key. Under START KEY the steps start again too; under START SONG and GRID they keep the grid, and a pattern or sequence also keeps its place on it. The velocity ramp starts again in every case.
- BEAT RETRIGGER (`seq.beat_retrig`) starts a pattern again on every multiple of that many beats and cuts the step that is under way. They are multiples of the song position, or of the beat clock while the host stands still, also under START KEY.
  - The other modes keep their steps. Their order starts again with the first step at or after such a multiple, the velocity ramp at the multiple itself ([m-1240](../measurements/README.md#m-1240)); under START KEY the beats count from the key.
- START SONG follows the MPC's clock: the position jitters by up to 0.0009 beat, steps back about 0.07 beat when the tempo changes, and the block with the end of the loop still reports the position before it ([Open MPC timing notes](https://github.com/open-mpc/mpc-vst-plugins/blob/cc3b0e575319f07e0b210dcc6e4e7f46ddeda515/docs/MIDI_TIMING.md)). The waiting step keeps its number and the position corrects its time. A step on the end of the loop (`cycleStartPos`, `cycleEndPos`) is the first step of the loop. A position a beat or more away is a jump and finds its step anew. Without a reported loop the step on its end keeps the number after it.
- SWING is the [global swing](#global-swing).
- A note lasts step × GATE × the length of the pattern note, at least 1 ms.
- Keys outside KEYS LOW / HIGH play directly.
- HOLD keeps the released chord until the first key of a new one.
- Patterns hold up to 128 steps and 512 notes, sorted by step.

## Orders

- Up, Down, Up + Down, As played and the random orders go through the held keys once. RANGE repeats the whole pass that many times, each SHIFT semitones further. Down and Up + Down keep their direction inside every pass; the passes themselves move by SHIFT.
- Up + Down plays its end keys once per pass.

## Pattern of the arpeggiator

- A note with the number n plays held key n, counted from the lowest. A number outside the chord of N keys wraps: key `n mod N`, moved by SHIFT for every wrap. The wraps count up to `seq.wrap` and begin again at 0; 0 means no move. Numbers below 0 wrap downwards; the content stores them one lower, since -1 is the note ALL.
- `seq.fold` first moves every held key by octaves into the octave above `seq.fold_key`. There the wraps have no upper count.
- `seq.step_action` Chord plays all N keys from the key of the note upwards; keys past the top of the chord move by SHIFT.
- The `strum` of a note delays the keys that begin together: all of the step at the same offset, from one Chord note or from several notes, in the order of their keys, from the bottom, or from the top when it is negative. Notes that CHANCE leaves out take no place. The end of a key moves with its start.
- `offset` places a note inside its step.

## Notes on one key

Two notes on the same key follow `master.same_note`, by default both sound. Each ends only itself (`SynthEngine::noteOff`, `ownVoiceOnly`). See [voice-control.md](voice-control.md#two-notes-on-one-key).

## Velocity

- A pattern note plays at 2 × its velocity × the played velocity, limited to the full range: 0.5 leaves the played velocity unchanged. `random` adds up to that part of the full range in either direction; a result of 0 or less does not play.
- `chance` of the note and CHANCE multiply.
- A note of the arpeggiator sounds with a whole MIDI velocity, as from a keyboard; the velocity curve and the layer of a multisample are read with it.
- `seq.vel_ramp` moves the velocity in a straight line from the played one to `seq.vel_target` within `seq.vel_time` after the start; 0 s jumps to the target. With Retrigger the beat retrigger starts it again. A new key does so only with KEY RETRIGGER ([m-1240](../measurements/README.md#m-1240)).

## Modulation

Eleven settings are destinations of the matrix (`seq::modulatedParams`): RATE, the division, GATE, SWING, CHANCE, RANGE, SHIFT, TRANSPOSE, the wrap, the fold key and the target of the velocity ramp. They are global: a voice source is the one of the newest voice. `arpModulate` reads them after every control tick, so the next step already plays with them; a note that sounds keeps its length.

Measured on the reference with a macro at 100 %:

- GATE: straight over its 0 .. 200 %; 25 % depth on 0 % equals GATE 50 %.
- RATE without the beat: the knob r = 0 .. 1 sets the time of a step, 100 + 900 (1 - 2r)² ms below the middle and 100 (2 - 2r)² ms above it (1000, 676, 424, 244, 136, 100, 64, 36, 16 ms at r = 0 .. 0.8, each within 0.1 ms). The depth moves r. Ours stops at 250 Hz (4 ms), the reference goes on to 0 ms.
- RATE on the beat: nine divisions over the full depth, counted here from the middle of the division that is set. A dotted or triplet rate keeps its feel.
- RANGE: nine equal parts for 0 .. 8 (20, 30, 60 and 100 % depth on 0 give 1, 2, 5 and 8). The other whole numbers follow the same rule, not measured alone.

## Key clip player

- Static mode (`content.clip.playback_mode` 0, Mono or Poly): a held key plays the notes that begin before the region end, each at its beat and at its full length, and the pass repeats after the region length until the key is up. A note that crosses the end keeps sounding into the next pass; a note as long as the region starts again at each pass. Poly: every held key runs its own passes. The Offset span mode loops the same way from its start offset.

## Global swing

`master.swing` (25 .. 75, 50 is straight) and `master.swing_division` u (1/2 .. 1/128 note) warp the time of the arpeggiator and the clip player: what lies at beat q sounds at q + (swing - 50) / 50 times the distance of q to the nearest even multiple of u. Starts and ends of the notes and the clock of the arpeggiator follow it. Without the beat a step counts as a 1/16 ([m-1292](../measurements/README.md#m-1292)).

- The arpeggiator takes the longer one of u and its step: with a shorter u every step would lie on an even multiple and stay where it is.
- Steps that count from the key (START KEY, HZ, START SONG with a stopped transport) swing on their own beats from the key on, so the first one is straight and the second one moves. All others swing on the beats of the song.

## Imported arpeggiator

- `adoptImportedArp` turns it into `seq.*` and a pattern at load. When `launch_retrig` is `false`, `seq.start` becomes START SONG so the first chord waits for the song grid; otherwise the modes get START GRID, and a pattern gets START GRID or START KEY when it starts with the note.
- In BPM-synced patterns (`beat_sync = true`), the rate knob sets speed `2^(floor (14 rate + 0.16) - 7)`, 1 in the middle. In free-rate patterns (`beat_sync = false`), `seq.sync` is off and `seq.rate` scales `hzOfRateKnob (rate) × (0.25 / step)` so the step grid follows the Hz knob without clamping to BPM divisions. The loop is `region_end_beats` long, 4 beats when that is 0; notes behind its end do not play.
- The steps are 1/16 of the pattern, or as much finer as every note needs to lie on one (or coarser if needed to fit within 128 steps). A note that lies on none keeps its offset.
- The strum note (`kArpStrumNote`, -26) makes no sound. While it lasts it spreads the keys that begin together by velocity × length / 4 beats a key ([m-1239](../measurements/README.md#m-1239)). Its own chance does not matter.

- **Key up and retrigger:** the last key up stops a pattern, but the notes that sound play to their end; the arpeggiator modes cut them. A pattern that the beat retrigger starts again cuts them too ([m-1282](../measurements/README.md#m-1282)).
- **A key on a step:** a key that goes down exactly on a step belongs to it. With Hold the new chord replaces the old one first, so only the new one plays that step; one block later the old chord plays it ([m-1279](../measurements/README.md#m-1279)).

## Evidence

The `arp`, `sequencer`, `clip` and `midi_channel` cases of `core/tests/test_synth_engine.cpp`, the step cases of the state content test. On both devices the arpeggiator started and released every note. Its cost with the open page is [m-1175](../measurements/README.md#m-1175) on the Key 61 and [m-1177](../measurements/README.md#m-1177) on the XL. START SONG with a running loop is [m-1178](../measurements/README.md#m-1178) on the Key 61 and [m-1180](../measurements/README.md#m-1180) on the XL, the reload from a preset and a project [m-1179](../measurements/README.md#m-1179).

## Code

`core/engine/synth_engine_sequencers.cpp`, `core/include/synthyboy/sequencer.h`, `core/include/synthyboy/content_state.h`.

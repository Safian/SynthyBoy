# Arpeggiator and step sequencer

Open **Play → Arp**. The page plays the keys you hold: **ARP** walks through the chord, **SEQ** plays a pattern of your own on every held key. The power button beside the title turns it on. Off, the page keeps all settings and locks its controls. Everything is saved with the preset.

**Control reference** · [Arpeggiator](../controls/arp.md) · [Arpeggiator pattern](../controls/arp-pattern.md) · [Step sequencer](../controls/seq.md) · [Sequencer step](../controls/seq-step.md) · [Feel of a step](../controls/arp-feel.md) · [Setup](../controls/arp-setup.md) · [ARP / SEQ commands](../controls/arp-more.md)

**Try it.** Load a short, plucky sound, turn the page on, choose **ARP**, **UP + DOWN** and **SYNC**, and hold a four-note chord. Set **RANGE** to 1 to add the next octave. Turn **HOLD** on and let go: the chord keeps playing until you play a new one.

## Time

- **SYNC** ties **RATE** to the tempo. RATE then runs through the note lengths from 2 bars to 1/256, each also dotted (**1/8D**) and as a triplet (**1/8T**), from the longest to the shortest. Off, RATE is free (1–250 Hz).
- **START** chooses where the first step falls. **KEY** starts with your first key. **SONG** waits for the grid of the running song, so late keys still land in time. With the song stopped, or without SYNC, the first key starts the steps. **GRID** plays the first step with your key and puts the following ones on the grid, which runs on while the song stands still. A pattern waits for the grid.
- **GATE** is the length of a note in percent of a step (0–200%). Above 100% the notes overlap.
- **SWING** is the one swing of the instrument, for the arpeggiator and the clip player: 25% to 75%. 50% is straight, above it every second note of **DIVISION** comes late, below it early; 67% is the triplet feel, 75% the dotted one. A DIVISION shorter than an arpeggiator step counts as the step.
- **CHANCE** is the probability that a step plays.
- **RATE**, **GATE**, **CHANCE**, **RANGE**, **SHIFT** and **TRANSPOSE** are destinations of the modulation matrix. Put a macro on **GATE** and you play the length of the notes by hand.

## ARP

The window shows the next 16 steps for the keys you hold.

| Mode | Order |
|---|---|
| UP, DOWN, UP + DOWN | by pitch |
| AS PLAYED | in the order of your keys |
| RANDOM | a new draw for every step, never the same note twice in a row |
| RANDOM ONCE | one random order, repeated |
| RANDOM DRIFT | a random order that swaps two neighbours after every pass |
| PATTERN | your own pattern over the chord |

**RANGE** repeats the pass over the chord up to eight times, each time moved further by **SHIFT** semitones (12 = an octave). With RANGE at 0 SHIFT is dimmed. **TRANSPOSE** moves everything. **KEYS LOW** and **HIGH** limit the arpeggiator to a part of the keyboard. The keys outside play as usual, for example a bass under an arpeggio.

**PATTERN** opens the step editor. Its rows are the notes of the chord from low to high and **ALL**, which plays the whole chord. Tap a cell to set or clear a note, or drag to draw. One pattern fits any chord: rows above its last key start again at the first one, moved by **SHIFT**. On the tab **STEP**, **NOTE** also reaches the places below the chord: -1 is the highest key one **SHIFT** lower. A velocity of 64 plays the note as hard as you played the key, higher values louder, lower ones softer.

## SEQ

Every held key plays the pattern, transposed to that key. **KEY** in the window is the held key and the numbers are semitones from it.

- Touch a column in the window to set or move its note.
- The numbered buttons turn steps on and off. A line marks the step that plays. The arrows turn the page when the pattern has more than 16 steps.
- **NOTE**, **VELOCITY** and **LENGTH** choose what the window edits. A length above 100% ties the note into the next steps (up to 16 steps).
- **MOTION** is the direction: **FORWARD**, **REVERSE**, **PING PONG** or **RANDOM**.
- **STEPS** sets the length of the pattern, 1–128.
- The tab **STEP** has dials for the exact values of one step.

## Feel

The tab **FEEL** changes how the notes of the selected step play, in a pattern of the arpeggiator and in the sequencer.

- **OFFSET** plays the step later, up to a whole step.
- **CHANCE** is the probability of this step. It works together with the **CHANCE** of the group TIME: 50% and 50% leave a quarter of the notes.
- **RANDOM** draws the velocity up or down. A note drawn to 0 does not play.
- **STRUM** (arpeggiator only) spreads the notes of the step like a hand over strings: above 0 from the lowest key up, below 0 from the highest down. **STRUM RND** varies the time.

## Setup

**SETUP** beside HOLD shows the settings you need less often in place of the dials. Tap it again to go back.

- **RETRIG KEY** starts the pass again with every new key. Off, only the first key of a chord does.
- **RETRIG BEATS** with a length starts it again on every multiple of that length. A pattern of 16 steps with **1/2** plays its first eight 1/16 steps over and over. It needs SYNC.
- **WRAP** limits how far a pattern climbs when its rows go past the chord: after that many moves by SHIFT it starts again without one.
- **CHORD** plays the whole chord from every note of a pattern, built up from its row.
- **FOLD** moves the held keys into the octave above **KEY** first. The pattern then stays in one place wherever you play the chord.
- **VELOCITY RAMP** moves the velocity from the played one to **TARGET** within **TIME**. A low target fades a held arpeggio out. **RETRIG** starts the ramp again with the beats of RETRIG.

## More

- **Clear pattern** and **Copy steps 1-16 to 17-32** work on the pattern you see.
- **Undo** takes back the last edits of the page.
- **Random notes in scale** draws new pitches from the [scale of the Tuning page](master-and-voice.md#tuning--mpe-side) (major when it is off). It keeps the rhythm.

## Q-Links

On Key 61 each row of the table is one bank.

| Q-Links | First | Second | Third | Fourth |
|---|---|---|---|---|
| 1–4 | RATE | GATE | SWING | CHANCE |
| 5–8 | the first four dials and fields of the group on the right | | | |
| 9–12 | SYNC | MODE in ARP, MOTION in SEQ | START | the page of steps |
| 13–16 | ARP / SEQ | NOTE / VELOCITY / LENGTH | SETUP | HOLD |

Banks 1 and 2 follow the dials you see: with **SETUP**, **STEP** or **FEEL** open they turn those. Banks 3 and 4 stay the same. The last knob always turns **HOLD** on and off. NOTE / VELOCITY / LENGTH and the page of steps need a pattern, and the page moves only when it is longer than 16 steps.

[Play and macros](play-and-macros.md) · [Master and voice control](master-and-voice.md) · [User manual](../README.md)

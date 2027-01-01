# Play

![Full Play screen](../../screens/play.jpg)

[Play and Macros](../en/play-and-macros.md) · [Macros](macros.md) · [All screens](README.md)

Play brings three modules together for quick edits while you play. The top selector of each panel chooses which module it edits, and the project remembers the three selections. Edits go straight to the selected modules. Turn a Q-Link assigned to the active panel to edit its controls from the hardware. See [touch and Q-Links](../en/controls.md).

## Oscillator

![Play Oscillator panel with numbered controls 1 to 7](images/play-oscillator.jpg)

### 1. Power

Switches the selected oscillator or Noise source on or off. The preview dims when the source is off.

### 2. Source selector

Chooses Osc A, Osc B, Osc C, Osc D or Noise for this panel. Choose the sound itself with **Type and source (5)**.

### 3. Route

Chooses where the selected source sends its output. The button shows the current destination, **Filter 1** in this example.

### 4. Source preview

Shows the selected source. For a wavetable, the graph shows one cycle of the selected frame. Other types show a preview suited to their content.

### 5. Type and source

Tap the current sound, then the back arrow to choose an oscillator type and its wavetable, sample, instrument or built-in waveform. Noise uses a full-width **SOUND** field. SOUND is inactive while Noise plays a sample. Without a loaded file it controls the fallback noise generator.

### 6. LEVEL

Sets the output level of the selected source.

### 7. PAN

For Osc A–D, **PAN** sets the stereo position (**C** means centre). For Noise, this dial becomes **COLOR**: it shapes the generated noise or sets the speed of a noise sample. Adjust Noise pan in the [Mixer](../en/mixer.md).

[Oscillator types, Noise and routing](../en/oscillators.md)

## Envelope

![Play Envelope panel with numbered controls 8 to 13](images/play-envelope.jpg)

The graph fits the selected envelope into the panel. Drag a point on the curve for a quick edit or turn the ADSR knobs for precise control.

### 8. Envelope selector

Chooses Env 1 through Env 6.

### 9. Envelope curve

Drag the points on the curve to shape the envelope. The horizontal line in the **SUSTAIN** band shows the held level. The band has no time value. The **NOTE OFF** guide shows where Release starts in the drawing. After Decay reaches that level, the envelope stays there until you release the note.

- **Delay.** Drag the bottom-left point to set the wait before attack.
- **Attack and hold.** Drag the first peak to change attack time. To add hold when it is at zero, start just to the right of that peak.
- **Decay and sustain.** Drag the next point horizontally for decay time or vertically for sustain level.
- **Release.** Drag the end of the curve to change release time.

### 10. ATTACK

Sets how long the envelope takes to rise to its peak.

### 11. DECAY

Sets how long it takes to fall from the peak to the sustain level after any hold.

### 12. SUSTAIN

Sets the level held while the note stays down.

### 13. RELEASE

Sets how long the envelope takes to fall after you release the note.

[Full Envelope editor](../en/envelopes.md)

## LFO

![Play LFO panel with numbered controls 14 to 21](images/play-lfo.jpg)

The picture shows a shape LFO in **HZ** mode.

### 14. LFO selector

Chooses LFO 1 through LFO 10 or RND 1 through RND 4.

### 15. LFO display

Shows the shape and its live position while a voice is sounding. A random LFO shows the trace of its output.

### 16. SHAPE

Chooses the waveform of a shape LFO.

### 17. MODE

Chooses how the LFO starts and loops when notes are played.

### 18. RATE

Sets the speed: hertz in **HZ** mode, a note value in **BPM** mode. In **KEY** mode the played note sets it and the dial is dimmed.

### 19. LFO timing

Choose one timing mode. The lit LED shows the active choice.

- **HZ** sets a rate in hertz.
- **BPM** synchronizes the LFO to the project tempo.
- **KEY** makes the LFO rate follow the pitch of the note you play.

### 20. FADE IN

Sets how long the LFO takes to reach its full modulation depth.

### 21. SMOOTH

Tap the **SMOOTH** label to switch smoothing on or off. Green means it is on. Turn the dial below the label to set how gradually the LFO output changes.

When smoothing is off, the dial and its value are greyed out and the LFO bypasses smoothing. Switch it back on to use the stored time again.

Selecting **RND 1–4** changes the controls. Use **STYLE** to choose the random algorithm, **SYNC** or **KEY** to tie its rate to the tempo or to the note you play and the **PER VOICE / STEREO / MONO** column to choose how the voices move. The **SMOOTH** switch and time are available for the shape LFOs.

[Shape and random LFOs](../en/lfos.md)

# Limitations and troubleshooting

Chapters 8 and 9 of the [user guide](../SynthyBoy-MPC-User-Guide.md). Items marked *to confirm* come from the earlier draft and are not yet checked on a device (see [Device checks](device-checks.md)).

## Known limitations

- **Experimental display layer.** The MPC does not let a plugin draw its own screens, so SynthyBoy draws its pages on a separate display layer above the MPC's picture. A firmware update, a host pop-up over the page, or the MPC using the same layer can make the picture disappear for a while. The sound is not affected.
- **Key 61: the Q-Link Status pop-up.** When a Q-Link knob is touched, the Key 61 can show a pop-up on the right, which can make the plugin's picture flicker. Switch it off in the host's preferences. *To confirm: the exact menu path.*
- **One finger.** Only one finger is followed on the screen.
- **Stepped controls.** A Q-Link does not sweep a list or a switch from end to end: it moves one step per small turn (see [Controls](controls.md)).
- **Older projects.** A project saved with an older plugin version keeps the old Q-Link assignment of its track until the plugin is inserted again. *To confirm on the device.*
- **Device limits.** The Key 61 plays 8 voices, at most 3 unison voices, and skips five effects; the XL plays 16 voices, up to 16 unison voices, and all effects (see [Quality and devices](../quality-and-devices.md)).
- **Heavy sounds on the Key 61.** The busiest factory presets use nearly all the processing time with eight held notes. *To confirm on the device.*
- **Content files.** The content browser lists WAV and SFZ files. The factory pack contains FLAC wavetables, which are loaded from the factory content, not from the browser. *To confirm how the browser treats FLAC files.*
- **Pad pressure** needs the pad's Full Level to be off; the plugin-wide pad-pressure switch ignores channel aftertouch.

## Troubleshooting

| Problem | What to check |
| :--- | :--- |
| The plugin is not in the browser | The folder must be named `Safian - VST - SynthyBoy` inside `VST2 Plugins` on the drive. The MPC must run MPC OS 3.10.1 or later. Restart the MPC application after copying a plugin. *To confirm the external plugin settings on the device.* |
| The pages are missing or dark | The display layer can switch itself off for the rest of the session. Restart the MPC application. A host pop-up over the area hides the pages. |
| The picture flickers (Key 61) | Switch off the Q-Link Status pop-up (see above). |
| Q-Link knobs change other parameters than the ones shown | The project has an old Q-Link map: insert the plugin on that track again. |
| A knob steps a list instead of sweeping | This is by design: a small turn moves a stepped value by one step (see [Controls](controls.md)). |
| The sound is thinner on the Key 61, or an effect is silent | The Key 61 skips the reverb, flanger, Hyper/Dimension, Bode and Convolve, and plays fewer voices and unison voices (see [Quality and devices](../quality-and-devices.md)). |
| A control I expected is not on the page | It does not apply in the current state (for example FIXED PITCH while TRACK is on): it is hidden or dim. |
| The mouse wheel does nothing on a button | A button takes no wheel step; the wheel steps the control under the pointer (see [Controls](controls.md)). |
| No sound | Check the host side: the track is a plugin track with SynthyBoy loaded, the track is not muted, and its MIDI input and channel match what you play. Check our side on the Mixer page: the strip's power is on and its destination is not None, and the level is above minimum. |
| Clipping or distortion | Check the LIMIT switch on the Master page (see [Master and voice control](master-and-voice.md)). If it still distorts, lower the track or master level after the plugin. |
| The preset changed after reloading the project | The project stores the preset by name. If the name is no longer in the list, the saved sound stays. |

# Limitations and troubleshooting

For release status and project compatibility, see the [SynthyBoy release stages](../../VERSIONS.md).

## No sound

1. Turn monitoring down before testing. Select the SynthyBoy plugin track, unmute it and check MIDI input and channel.
2. In a disposable session, load **Init** and play a fresh note. If it works, return to the quiet sound.
3. In the [Mixer](mixer.md), check source power, level, mute and solo. Trace the [destination and sends](../signal-flow.md) to MAIN. Check Master and the MPC track meter.
4. If only a sample layer is missing, [restore the file](../factory-content.md#when-files-are-missing). If the track meter moves but the speakers stay silent, check the MPC output assignment and monitor path.

## Known limitations

- **Live graphics.** The MPC draws the controls. SynthyBoy draws graphs and live indicators on a [separate layer](../../dsp-knowledge/mpc-display.md). A firmware change, a host popup or competing use of that layer can hide the graphics without affecting audio.
- **Content files.** File choices depend on the oscillator. See [loading content](../factory-content.md#load-content-on-the-oscillator-screens) and [wavetable formats](../../CONTENT-PACKS.md#wavetable-files).
- **Pad pressure:** see [MPCe setup](../mpce-pads.md#host-messages).

## Troubleshooting

| Problem | What to check |
| :--- | :--- |
| The plugin is not in the browser | Check the [package path and external plugin settings](../INSTALL.md). |
| The pages are missing or dark | Dismiss any host popup. If the graphics layer stays off, restart the MPC application. |
| The picture flickers (Key 61) | [Disable the Q-Link status popup](../INSTALL.md#key-61-switch-off-the-q-link-status-pop-up). |
| Q-Link knobs change other parameters than the ones shown | Check the selected bank. If the track retained an old map, try a fresh plugin track before removing the original. |
| A knob steps a list instead of sweeping | This is by design: a small turn moves a stepped value by one step (see [Controls](controls.md)). |
| The sound is thinner on the Key 61, or an effect is silent | Check the [voice and effect limits](../quality-and-devices.md). |
| A control I expected is not on the page | It does not apply in the current state (for example FIXED while TRACK is on), so it is hidden or dim. |
| The mouse wheel does nothing on a button | A button takes no wheel step; the wheel steps the control under the pointer (see [Controls](controls.md)). |
| Clipping or distortion | Check the LIMIT switch on the Master page (see [Master and voice control](master-and-voice.md)). Lower the level feeding the first stage that distorts. If only the MPC mix clips, lower the track level. |
| The preset name is missing after reloading | When a saved name no longer matches an installed preset, the project keeps the [saved sound](presets.md#program-list). |

## Reporting a problem

Hardware coverage varies by model. Check complex presets, controller mappings and project recall on your own MPC before performing. Include your MPC model, OS version and steps to reproduce when [reporting a problem](../../../README.md#feedback).

[User manual](../README.md)

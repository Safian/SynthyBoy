# Voice and Master displays

On [Voice](screens/voice.md), `ui::VoiceDisplay` draws the window: the eight steps of the shown row, the selected step and a dot over the steps that sound. While Voice Control is off the window is dimmed and shows no dot.

On [Master](screens/master.md), `ui::MasterDisplay` (`shell-mpc/ui/master_display.h`) draws inside the native window. `MasterUi::update` reports a change only when a pixel of the picture moves.

- **Output level.** One bar per channel from −60 to 0 dBFS, read behind the output gain and the limiter: the last thing the plugin does before the MPC. A bar rises at once and falls 20 dB in 1.7 s, the return time of a Type I peak meter (IEC 60268-10). The tick keeps the highest level for 2 s. The line at −0.5 dB appears while LIMIT is on.
- **CLIP.** The button lights when a sample reaches full scale at the output or the engine's safety stage engages. `ClipHold` (`ui/clip_hold.h`) holds it for 2 s; a tap clears it.
- **Voices.** One cell per voice the device can play (`IInstanceView::voiceCap`), eight in a row. Lit cells sound, outlined cells are allowed by POLY, dim cells lie above POLY.
- **Glide.** The pitch from the last note to the new one over the time of the glide, by the law of the voice (the release curve of envelope 1, `envCurveOfKnob (50 − SLOPE / 2)` in `core/include/synthyboy/env_curve.h`). It reads OFF without a glide and PER OCTAVE while SCALED is on.

The current screen image is [master](../screens/master.jpg).

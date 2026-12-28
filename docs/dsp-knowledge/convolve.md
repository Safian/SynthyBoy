# Convolution

`core/fx-extra-b/convolve.cpp`, `convolve.h` (engine), `core/include/synthyboy/convolve_shape.h` (knob to envelope). One path. Measured at 48 kHz, partly with impulses of white noise; every knob within 0.15 dB.

A preset holds up to four impulses (`content.impulses`); `convolve.ir` = Preset IR n plays the n-th, and every Convolve of the three racks chooses its own. The IMPULSE list (`shell-mpc/overlay/impulse_list.h`) also browses the folders of WAV files. A chosen file is copied into the user store and put into the place that holds the same file, else an empty place, else the place this Convolve plays when no other does, else one no Convolve plays; with all four in use it is refused. Only the first 524288 frames of a file are kept in memory.

The key of a finished convolver holds the serial number of the decoded impulse, not its address: a freed impulse and a new one can share an address.

The impulse is built in this order, away from the audio thread:

1. Stretch: Size s (10 .. 1000 %) plays the file at 5^log10(s / 100 %) times its length; it starts one sample late.
2. Attack: a straight ramp from 0.
3. Decay: exp(-6 t / decay). 40 s (the end of the knob) is no decay, 0 is silence.
4. Damping d: a second order Butterworth low pass whose corner falls geometrically along the impulse, from 24 kHz (half the host rate) to 24 kHz (1 - 0.99 d) at its end.
5. Min Phase.
6. Level: the peak of the finished impulse over both channels becomes IR Gain. So Decay, Attack and Damping change the level of the rest of the impulse.

On the wet signal while it plays:

- Tone t (-100 .. 100 %): a second order band pass, off at 0. Centre 40 Hz x 450^((t + 100) / 200), bandwidth 13.65 - 0.1232 |t| octaves.
- Pre-delay.

Open: at Size 10 % the level is up to 0.7 dB high on short, sharp impulses (the peak falls between samples).

# Macro Performance System

[Cookbook](README.md) · Advanced · [Download the preset](assets/macro-performance-system.sbpreset)

Put four gestures under the first four Q-Links for a live bass part.

Start with **PRESET → Init**. Route Osc A to **F1**. Turn Filter 1 on, choose **Analog → 24 dB** and keep **ENV 1** on.

[![Macro name, amount dial and targets button](../controls/images/macros.jpg)](../controls/macros.md)

## Build the sound

1. Choose **Osc A → WAVE → Saw**, **VOICES** 3 and **DETUNE** 6%. Set **Filter 1** cutoff to 550 Hz and resonance to 15.
2. Set **LFO 1** to **TRI**, **BPM**, **1/8** and **Retrigger**. Under **TARGETS → ADD TARGET**, route it to **Filter 1 Cutoff** at **+20% UNI**.
3. Open **Play → Macros**. Tap each name to rename it. Tap its targets button, then **ADD TARGET**. Use **UNI** on all four routes and start all four dials at 0%.
4. Assign **1 OPEN** to Filter 1 Cutoff at **+25%**, **2 WIDTH** to Osc 1 Unison Detune at **+15%**, **3 BITE** to Filter 1 Resonance at **+25%** and **4 FADE** to Osc 1 Level at **−40%**.
5. On Key 61 select the bank for Macros 1–4. On XL use Q-Links 1–4. Hold a note, raise OPEN over two bars, add a little BITE, then turn FADE up to bring the level down.

## What you should hear

OPEN brightens the moving filter, WIDTH thickens the saw through detuning and BITE sharpens the sweep. FADE works in the opposite direction and lowers the level without guaranteeing silence.

If a gesture has no effect, inspect its route in **MOD → ALL**. For unexpected changes on the first three controls, check whether MPE XYZ is assigned to Macros 1–3.

[Macro assignments](../en/play-and-macros.md) · [Q-Link banks](../controls/macros.md)

[Cookbook](README.md) · [User manual](../README.md)

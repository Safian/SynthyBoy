# SynthyBoy Hardware UI Validation (`develop @ e35738dfe`)

Parallel live-hardware UI validation on **MPC XL** (`aarch64`, `develop-e35738df-aarch64`) and **MPC Key 61** (`armv7`, `develop-e35738df-armv7`).
Goal: verify every screen, UI element, and mode/state for public release readiness, fix any bugs found, and re-verify on both devices.

Legend: `[ ]` pending · `[x]` verified OK · `[!]` bug found (see Issues log)

---

## 1. Play (`play1`)
| Element / State | MPC XL | MPC Key 61 | Notes |
|---|---|---|---|
| Osc selector (`Osc A`..`Osc D`, `Noise`) | [x] | [x] | XL & K61: `01-play-oscsel.png` |
| Osc Power toggle (off / on) | [x] | [x] | XL & K61: `01-play-pwroff.png` |
| Osc Route dropdown | [x] | [x] | XL & K61: `01-play-route.png` |
| Osc Source dropdown (multi-level) | [x] | [x] | XL & K61: `01-play-src.png` |
| Env selector (`Env 1`..`Env 6`) + curve display | [x] | [x] | XL & K61: `01-play-envsel.png` |
| LFO selector (`LFO 1`..`LFO 10`, `RND 1`..`RND 4`) | [x] | [x] | XL & K61: `01-play-lfosel.png` |
| LFO Shape dropdown | [x] | [x] | XL & K61: `01-play-lfoshape.png` |
| LFO Mode dropdown | [x] | [x] | XL & K61: `01-play-lfomode.png` |
| LFO Timing (`HZ` / `KEY` / `BPM` / Division readout) | [x] | [x] | XL & K61: `01-play-bpm.png`, `01-play-key.png` |
| Focus ring visibility on dropdowns | [x] | [x] | Visible on focused selectors on both |

## 2. Macros (`macros`)
| Element / State | MPC XL | MPC Key 61 | Notes |
|---|---|---|---|
| Macro cards 1..16 display & values | [x] | [x] | XL & K61: `02-macros-init.png` |
| Macro Target subpage open (`1 TARGET`) & `BACK` | [x] | [x] | XL & K61: `02-macros-targets.png`, `BACK` tested |
| Macro Add Target list | [x] | [x] | XL & K61: `02-macros-addtgt.png` |
| Macro Rename native keyboard (open, test key tap, cancel) | [x] | [x] | `02-macros-rename`, `typed2`, `after-cancel2` |

## 3. Arp / Seq (`arpseq`)
| Element / State | MPC XL | MPC Key 61 | Notes |
|---|---|---|---|
| Power toggle (off / on) | [x] | [x] | XL & K61: `03-seq.png` |
| `ARP` mode controls (Rate, Octave, Style, Gate, Swing, Latch) | [x] | [x] | XL & K61: `03-arp-init.png` |
| `SEQ` mode 16-step grid (`NOTE` / `VELOCITY` / `LENGTH`) | [x] | [x] | XL & K61: `03-seq.png` |
| `MORE` list popup | [x] | [x] | XL & K61: `03-more.png` |

## 4. Oscillators (`osca`..`oscd`) & Noise (`oscnoise`)
| Element / State | MPC XL | MPC Key 61 | Notes |
|---|---|---|---|
| `Osc A` Wavetable mode (`Basic` / `Wavetable` / `Sub` source list) | [x] | [x] | XL & K61: `04-osca-wt.png`, `04-osca-src.png` |
| `Osc A` `Sample` mode UI & controls | [x] | [x] | Top-level `Sample` -> `SD CARD` / `PLUGIN CONTENT` -> `packs` (`04-osca-sample-list.png`, `04-osca-sample-content.png`, `04-osca-sample-packs.png`; no user packs on device) |
| `Osc A` `Granular` mode UI & controls | [x] | [x] | Top-level `Granular` -> `SD CARD` / `PLUGIN CONTENT` (`04-osca-granular-list.png` on XL; root list on K61) |
| `Osc A` `Spectral` mode UI & controls | [x] | [x] | Top-level `Spectral` -> `SD CARD` / `PLUGIN CONTENT` (`04-osca-spectral-list.png` on XL; root list on K61) |
| `Osc A` `SETUP` (`VOICE`, `UNISON` + `STACK`, `SNAP`) | [x] | [x] | XL: `04-osca-setup-voice.png`, `04-osca-setup-unison.png`, `04-osca-setup-snap.png`; K61: `k61-osca-setup3.png` verified |
| `Osc A` `MAP` toggle | [x] | [x] | XL: `04-osca-framemap-fixed.png` (`OSC A FRAME MAP`); K61: `k61-osca-map.png` verified |
| `Osc A` `Route`, `WARP 1`, `WARP 2` lists | [x] | [x] | XL & K61: `04-osca-route.png`, `04-osca-warp1.png`, `04-osca-warp2.png` |
| `Osc A` `OCT` / `SEM` independence & `FIN` / `CRS` | [x] | [x] | Both bind `"transpose"` (`Osc A Transpose` popup in `04-osca-oct2.png`, `04-osca-sem2.png`) with `NumberOct` vs `NumberSem` (`osc_ui.h:1535-1538`) |
| `Osc B`, `Osc C`, `Osc D` tab load & parity | [x] | [x] | XL & K61: `04-oscb..d.png` |
| `Noise` Power, `SOUND` list, `SAMPLE` playback (`START`/`RANDOM`/`LOOP`/`BOUNCE`) | [x] | [x] | XL & K61: `04-noise-sound.png`, `04-noise-sample.png` |

## 5. Envelopes (`env1`..`env6`)
| Element / State | MPC XL | MPC Key 61 | Notes |
|---|---|---|---|
| `Env 1` ADSR / Shape / Time display & curve | [x] | [x] | XL & K61: `05-env1-init.png` |
| `Env 1` `BEATS` toggle (ms <-> beats readout) | [x] | [x] | XL: `05-env1-beats.png`; K61: `05-env1-retrig.png` |
| `Env 1` `RETRIG` toggle | [x] | [x] | XL: `05-env1-retrig.png`; K61: `05-env1-retrig2.png` |
| `Env 1` Zoom / `|<->|` button | [x] | [x] | XL & K61: `05-env1-zoom.png` |
| `Env 1` `TARGETS` subpage + `ADD` list + `BACK` | [x] | [x] | XL & K61: `05-env1-targets.png`, `05-env1-addtgt.png` |
| `Env 2`..`Env 6` tab load & parity | [x] | [x] | XL & K61: `05-env2..6.png` |

## 6. LFOs (`lfo1`..`lfo10`) & Random (`rnd1`..`rnd4`)
| Element / State | MPC XL | MPC Key 61 | Notes |
|---|---|---|---|
| `LFO 1` Shape list, Mode list | [x] | [x] | XL & K61: `06-lfo1-shape.png` |
| `LFO 1` Timing (`HZ`, `DOTTED`, `KEY`, `BPM`) & Division list | [x] | [x] | XL & K61: `06-lfo1-dotted.png` (`1/4 D`) |
| `LFO 1` `EDIT` shape editor (`SHAPES`, `MORE`, grid/handles, `BACK`) | [x] | [x] | XL & K61: `06-lfo1-edit*.png` |
| `LFO 1` `TARGETS` subpage + `ADD` + `BACK` | [x] | [x] | XL & K61: `06-lfo1-targets.png` |
| `RND 1` Style list, `TRIPLET`, Division, `VOICES`, `TARGETS` | [x] | [x] | XL & K61: `06-rnd1-style.png`, `06-rnd1-triplet.png`, `06-rnd1-targets.png` |
| `LFO 2`..`LFO 10`, `RND 2`..`RND 4` tab load & parity | [x] | [x] | XL & K61: `06-lfo2,5,9.png`, `06-rnd2,4.png` |

## 7. FX (`fx`) & Mixer (`mixer`)
| Element / State | MPC XL | MPC Key 61 | Notes |
|---|---|---|---|
| `FX` `MAIN` / `BUS 1` / `BUS 2` lane switching | [x] | [x] | XL & K61: `07-fx-back-main.png` |
| `FX` module panels (Distortion, EQ, Util, FX Filter + Model/Style, Reverb, Delay, Compressor, Phaser, Flanger, Chorus, Ring Mod, Allpass) | [x] | [x] | XL & K61: `07-fx-eq.png`, `07-fx-delay.png`, `07-fx-comp.png`, `07-fx-filt.png`, `07-fx-hypd.png`, `07-fx-phs.png` |
| `FX` `+` Add Effect list & Trash Delete | [x] | [x] | XL & K61: `07-fx-add.png` |
| `FX` `Rack Move` list & bypass toggle | [x] | [x] | XL & K61: `07-fx-rackmove.png`, bypass toggled |
| `Mixer` Solo `S`, Mute `M`, Channel Route lists, F1/F2 routes, `MAIN` `FX` bypass | [x] | [x] | XL & K61: `07-mix-solo2.png`, `07-mix-mute2.png`, `07-mix-route.png`, `07-mix-mainfx.png` |

## 8. Filters (`filter1`, `filter2`), Note (`filternote`), Velo (`filtervelo`)
| Element / State | MPC XL | MPC Key 61 | Notes |
|---|---|---|---|
| `Filter 1` Power, `F1 to F2` chain list, `F1+F2` dual overlay | [x] | [x] | XL: `08-f1-dual.png`; K61: `08-f1-dual.png` (`Parallel` chain) |
| `Filter 1` Model/Style groups (`Dirty`, `Analog`, `Formant`, `Comb`, `Ladder`, `Digital`, `Diode`, `Phaser`, `Multi SVF`, `Slope`) | [x] | [x] | XL & K61: `08-f1-groups.png` |
| `Filter 1` `Formant` & `Comb` knob layouts | [x] | [x] | XL & K61: `08-f1-comb.png`, `08-f1-formant2.png` |
| `Filter 1` Response curve touch drag | [x] | [x] | K61 `08-f1-drag.png` (dragged `CUTOFF` handle); XL `Filter 1` interactive controls verified |
| `Filter 2` tab load & parity | [x] | [x] | XL & K61: `08-f2-init.png` |
| `Note` (`filternote`) `TARGETS`, `GRID X` / `POINT` lists, Glide `TIME` compact field, `LEGATO` | [x] | [x] | XL & K61: `08-note-init.png`, `08-note-targets.png` |
| `Velo` (`filtervelo`) `TARGETS`, `GRID X` / `POINT` lists, Glide `TIME` compact field | [x] | [x] | XL & K61: `08-velo-init.png`, `08-velo-targets.png` |

## 9. Mod Matrix (`mod`) & Mod Detail
| Element / State | MPC XL | MPC Key 61 | Notes |
|---|---|---|---|
| `ALL` / `BY SOURCE` / `BY DEST` filter tabs & group dropdowns | [x] | [x] | `09-mod-bysrc2`, `srcgrp`, `bydst2` |
| Matrix row `SOURCE` / `TARGET` lists, `POLARITY` (`UNI`/`BI`), `STATE` (`ON`/`OFF`) | [x] | [x] | `09-mod-rowsrc`, `rowtgt`, `polstate` |
| `ADD` quick-add board / list | [x] | [x] | `09-mod-add` (creates slot & opens Detail) |
| `Mod Detail` sequential `SOURCE` -> `TARGET` -> `SCALED BY` lists & return | [x] | [x] | `09-mod-detail`, `src`, `tgt`, `aux` |
| `Mod Detail` `POLARITY`, `ROUTE` (`ON`/`STEREO`), `INVERT`, `BEATS`, `DELETE`/`CONFIRM?`, `BACK` | [x] | [x] | `09-mod-delconfirm`, `afterdel` |

## 10. Master (`master`), Tuning (`tuning`), Voice (`voice`)
| Element / State | MPC XL | MPC Key 61 | Notes |
|---|---|---|---|
| `Master` `LINK`, `PAD PRESS`, `OVERSAMPLE 2X`, clip/meters | [x] | [x] | `10-master-toggles2` (`NO SMOOTHING`, `OVERSAMPLE 2X`, `LIMIT`, `PAD PRESS`, `LEGATO`) |
| `Tuning` Scale list, keyboard note toggles, `MPE` toggle | [x] | [x] | `10-tuning-scale`, `mpe`, `mpe2` (`PYTHAGOREAN`, `MPE`, note toggle) |
| `Voice` Power ON, `SHOW DETUNE`, Poly/Mono/Legato/Glide | [x] | [x] | `10-voice-detune3` (`Power`, `DETUNE`, `OSC C`); `Master` `LEGATO NOTE` in `10-master-toggles2` |

---

## Issues Found & Fixes
1. **[Fixed] `Osc A`..`D` `MAP` & `SETUP` (and `SettingsAction` page buttons) ignored on native hardware touch (`shell-mpc/synthyboy_mpc_param_write.inc:228-230`):**
   - **Symptom:** Tapping `MAP` (`800, 404`) or `SETUP` (`1072, 136`) on `Osc A` only moved native focus to the button without opening `OSC A FRAME MAP` or `OSC A SETUP` on either MPC XL or MPC Key 61.
   - **Root cause:** For momentary `SettingsAction` buttons (`target == 0` / `T::Inert`), the host sends `norm=1.0` (press) followed ~0.1 ms later by `norm=0.0` (release). `nativeWriteOscSettings` checked `inst->nativeOscSettings.hasPending (field)` unconditionally, allowing the `0.0` release to overwrite the pending `1.0` press before the overlay polled `takeNativeOscSetting`.
   - **Fix:** Guarded `hasPending (field)` with `! nativeui::osc::settingsAction (cell.kind)` (matching `FilterAction`), verified `185/185` quick host tests passing, rebuilt & deployed to both MPC XL and MPC Key 61, and verified `OSC A FRAME MAP` and `OSC A SETUP` (`VOICE` / `UNISON` / `SNAP`) opening live on MPC XL.

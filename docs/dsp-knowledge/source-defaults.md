# Source defaults of absent parameters

The source preset file omits every parameter that stands at its default. The importer must then use the SOURCE's default (the rows `serumDefault` of `core/serum-import/serum_map.cpp`, the LFO, envelope and noise readers of `serum_voice.cpp`), never zero and never the engine's own default. `python3 scripts/serum-defaults-table.py --host PARAMS.txt` lists every row against the host-visible default of the reference instrument (`synthyboy_serum_reference --list-params` on the initial state: the value and the text of each parameter); a parameter the host does not list is measured by rendering the parameter absent against explicit candidates.

## Voice path (file units)

| Module | Parameter | Source default | Known from |
|---|---|---|---|
| Osc | Volume (linear gain) | 0.5625 (host 75 %, -5.0 dB) | host list |
| Osc | Pan, Fine, Coarse, Uni Warp, Uni Warp 2, Uni Span | 0 | host list |
| Osc | Unison / Detune / Blend / Stereo width | 1 / 0.25 / 75 / 100 | host list |
| Osc | Pitch Track, Pitch Bend Track | on | host list |
| Osc | Start / End / Loop Start / Loop End | 0 / 100 / 0 / 100 | host list |
| Osc | Loop Mode, Reverse, Random Start | one-shot, forward, 0 | host list |
| WT | Initial Phase, Random Phase | 180 degrees, 100 | host list |
| Warp | Warp, Warp 2 type | none; amount 0, Var 0 | host list |
| Noise | Level (linear gain) | 0.0625 (host 25 %, -24.1 dB) | host list; `noiseOsc` reader |
| Noise | Enable, Pitch Track, Phase, Random Phase | off, off, 0, 0 | host list |
| Noise | Pitch, Fine, Octave | ignored by the reference ([m-570](../measurements/README.md#m-570)) | capture |
| Sub | Level (linear gain), Shape, Phase, Cont. Phase | 0.5625 (75 %), sine, 0, off | host list |
| Filter | Freq | 0.5 (425 Hz) | host list |
| Filter | Reso | 10 | host list; capture [m-572](../measurements/README.md#m-572) |
| Filter | Var | 0 for every type | capture [m-572](../measurements/README.md#m-572) |
| Filter | Drive, X, Y | 0 | host list |
| Filter | Wet, Stereo, Level | 100, 50, 0.5 (unity) | host list |
| Filter | Type | MG Low 12 | host list |
| Env 1 | Attack, Hold, Decay, Sustain, Release | 1 ms, 0, 1 s, 1 (0 dB), 15 ms | host list |
| Env 2 to 4 | Attack | 0.5 ms (the others as Env 1) | host list |
| Env | Attack / Decay / Release curve | 50 / 66.6 / 66.6 | host list |
| LFO | Rate (sync), Smooth, Rise, Delay, Phase | quarter note, 0, off, off, 0 | host list |
| Global | Main volume (linear gain), Direct, Bus 1, Bus 2 | 0.25 (host 50 %, -9 dB), 0.5, 0.5, 0.5 | host list |
| Global | Bend range, Porta time, Legato, Transpose | 2, 0, off, 0 | host list |
| Routing | Bus sends, Filter balance | 0, -100 | host list |

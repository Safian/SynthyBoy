# Third-party software and notices

SynthyBoy is licensed under AGPL-3.0-or-later (see [LICENSE](LICENSE) and [NOTICE](NOTICE)). The only third-party file in this repository is the display font below. The MPC plugin is built against the headers of the official MPC plugin SDK, which are not part of this repository.

## Font

`shell-mpc/overlay/fonts/TitilliumWeb-SemiBold.ttf` is Titillium Web SemiBold, licensed under the SIL Open Font License 1.1 (`OFL.txt` sits next to it). The distance-field font atlas in `shell-mpc/overlay/sdf_font_data.h` is generated from it; the font keeps its own licence.

## Code written for this project

The packages below are written for SynthyBoy under AGPL-3.0-or-later and contain no third-party source. Where an algorithm is a published method, the implementation is our own. Manuals of other products were used only to understand what a feature does, never copied.

| Path | Content |
| :--- | :--- |
| `core/tuning/` | `.scl`, `.kbm` and `.tun` parsers, the 128-key tuning table and an interface for an external tuning source |
| `core/formula/` | formula compiler and frame renderer, with a grammar written for this project |
| `core/shapes/` | custom LFO shapes, velocity and note curves |
| `core/wavetable-edit/`, `core/wavetable-render/` | wavetable data model, tools and renderer (independent implementation of the component types of the `.vitaltable` format) |
| `core/vital-import/` | importer for `.vital`, `.vitaltable` and `.vitallfo` files, with its own JSON reader |
| `core/serum-import/` | importer for Serum 2 preset files, with its own container and audio decoders (see below) |
| `core/sample-osc/` | sample oscillator and WAV reader |
| `core/filters-extra/`, `core/fx-extra-a/`, `core/fx-extra-b/` | additional filters and effects, including an own FFT and partitioned convolution |
| `core/src/sha256.cpp` | SHA-256 (RFC 6234) |

## Import formats

The `.vital` importer contains a table of the setting names used in that preset format (730 rows). The names are facts of the file format, that is, interoperability data, and the table is part of the binary under AGPL-3.0-or-later. No preset, wavetable or LFO file from any other product is bundled with SynthyBoy.

### File formats read without a library

The importers read Zstandard (RFC 8878), zlib / DEFLATE (RFC 1950, 1951), CBOR (RFC 8949), UBJSON, FLAC (RFC 9639) and RIFF/WAVE with decoders written from those specifications. No zstd, zlib or FLAC library is linked and no third-party source is included. The reference `zstd` command line tool is used only by the tests to cross-check the decoder and is not distributed. Third-party preset files used for testing are never committed.

## MTS-ESP

No MTS-ESP code or header is part of this repository, and SynthyBoy does not link the MTS-ESP client library. The `master.tuning.mts_esp` parameter is served through an interface only (`synthyboy::IEngine::setTuningSource`, declared in `core/include/synthyboy/engine.h` and `core/include/synthyboy/tuning.h`); until a host integration provides a tuning source, the engine behaves as if no master is connected. "MTS-ESP" is a trademark of ODDSound Ltd. If the client library is ever linked, its licence text and the pinned revision will be recorded in this file first.

---

VST is a registered trademark of Steinberg Media Technologies GmbH.

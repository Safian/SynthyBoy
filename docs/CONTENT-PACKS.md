# Installed content packs

Each pack contains a `contentpack.json` manifest and the files it lists. The manifest records the license, attribution, pack ID and SHA-256 hashes. Factory packs ship under CC0-1.0.

16 bit mono lossless FLAC (`fLaC`, RFC 9639, block size 2048) for shipped factory/add-on packs, or 16/24/32-bit WAV / 32-bit float WAV (and user FLAC), 2048 samples per frame, N frames = N x 2048 samples (1..256 written for factory packs; the engine reads up to 257). `core/engine/osc/content_set.cpp` reads it with `parseWavetableWav` (which accepts both `"fLaC"` and RIFF/WAVE; unknown RIFF chunks are skipped, so extra chunks such as `clm ` are harmless), removes each frame's mean, and builds its own mip levels. When a preset references `<slug>.wav` with the canonical 44-byte WAV SHA-256 and `<slug>.flac` is in the pack, `IContentStore` reconstructs the canonical WAV bytes from the FLAC and verifies the SHA-256 against those bytes. Frames should be clean up to their intended harmonic count, DC free, with headroom; a scan should not jump in level.

The [factory catalogue](usermanual/factory-content.md) lists shipped content and describes how to load user files. The [runtime contract](ARCHITECTURE.md#5-content-packs) describes file references and missing content.

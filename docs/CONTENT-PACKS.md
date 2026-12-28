# Installed content packs

A pack contains the files and a [`contentpack.json` manifest](../schemas/contentpack.schema.json) identifying its license, attribution, ID and SHA-256 hashes. The [factory catalogue](usermanual/factory-content.md) owns the shipped contents and license. See [architecture](ARCHITECTURE.md#5-content-packs) for references and missing content.

## Wavetable files

The [wavetable parser](../core/include/synthyboy/wavetable_file.h) handles PCM WAV and FLAC at 16, 24 or 32 bits and IEEE 32-bit float WAV. Mono is read directly and stereo uses the left channel. The file cap is 16 MiB. Factory packs use 16-bit mono FLAC with frame-sized blocks. WAV sample and wavetable import use the same RIFF chunk scan. The first complete `data` chunk determines both the reported length and the decoded samples, and the same pass reads `inst`, `smpl` and `clm ` metadata.

A frame has 2,048 samples unless WAV metadata provides a `clm ` frame size. That chunk's `<!>number` accepts sizes 64 through 8,192. With `clm `, a file shorter than one frame is a single cycle. Otherwise the parser drops any partial tail. It resamples nonstandard frames to 2,048 samples by their harmonics 0 through 1,023. Without a chunk, a short or nonmultiple file of 16 through 4,096 samples is treated as one cycle. The parser retains up to 257 frames. Longer nonmultiples without a frame size are refused. The engine removes each frame's mean and builds its mip levels.

A reference names a file of its pack as it is stored, with the SHA-256 of those bytes. `scripts/verify-content-pack.py` checks the references of the presets against the packs. Give source frames headroom and consistent scan levels.

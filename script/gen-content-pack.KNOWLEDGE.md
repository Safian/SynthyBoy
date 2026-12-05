# How SynthyBoy factory samples are made

[Sample synthesis source](src/factory_samples.py) · [Pack generator](gen-content-pack.py) · [Usage](gen-content-pack.USAGE.md)

## Method

- **Samples.** The generator synthesises audio in Python. Additive models combine decaying partials for plucks, mallets and glass. Filtered noise supplies breath, attack transients and textures. It writes PCM WAV with pitch or loop metadata where the source defines it.
- **Multisamples.** Separate renders cover different root notes. An SFZ map assigns each render to a range of keys. The marimba also uses velocity ranges to select between softer and harder strikes.
- **Impulse responses.** The room and plate combine early reflections with a decaying, frequency-damped noise tail. The cabinet models the frequency response and short decay of a speaker and cabinet. Convolve uses the resulting stereo impulses.

## Lessons

- **Treat sample metadata as part of the sound.** A root note controls how the sample is transposed. A loop defines the sustained part of the waveform. SFZ zones determine which render plays for each note and velocity.
- **Use the same generator and NumPy version for byte comparisons.** File-specific seeds reproduce the noise components. Numeric library differences can still change a quantised sample and therefore its file hash.
- **Keep the references in sync.** Presets identify assets by pack ID, relative path and SHA-256. Updating a WAV or SFZ changes its hash even if the filename stays the same. A pack can pass its integrity check while a preset still refers to an older hash. [Content pack format](../docs/CONTENT-PACKS.md) · [What happens when files are missing](../docs/usermanual/factory-content.md#when-files-are-missing)

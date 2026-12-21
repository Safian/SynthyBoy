# Grain Engine controls

[Manual chapter](../en/oscillators.md#grain-granular) · [All screens](README.md) · [Function index](functions.md)

![Numbered Grain Engine controls](images/osc-grain-engine.jpg)

Open GRAIN > GRAIN with a loaded sample, BPM density and BPM length selected, and a Y-axis target assigned. Grains density and Percent length expose their own controls instead of the BPM divisions.

### 1. Back

Returns to the main oscillator page.

### 2. Load Sample

Opens the file browser when the oscillator has no sample loaded. *(Not shown.)*

### 3. Mode (Density)

Chooses free-running density, tempo-synced density or a target number of grains.

### 4. Division (Density)

Sets the tempo division between grains in BPM Sync density mode.

### 5. Grains

Sets the target number of overlapping grains in Grains density mode. *(Not shown.)*

### 6. Mode (Length)

Chooses absolute grain length, tempo-synced length or a percentage of the time between grains.

### 7. Division (Length)

Sets the tempo division for grain duration in BPM Sync length mode.

### 8. Percent

Sets length as a percentage of the interval between grains. With Grains density, the stored Free length determines the spawn rate, then Percent sets the overlap. At 300%, each grain lasts three intervals. *(Not shown.)*

### 9. Pattern

Selects how unison grain voices stagger their starts.

### 10. Max

Divides the grain budget equally among unison voices, rounding down. Each voice can play at most 48 grains at once. With two voices, settings above 96 have no further effect.

### 11. Jump

Enables the immediate grain start behavior at note-on.

### 12. Reverse (Spawn)

Makes the grains play in reverse.

### 13. Warp 1 (Random Warp)

Randomizes the first warp's amount for individual grains.

### 14. Warp 2 (Random Warp)

Randomizes the second warp's amount for individual grains.

### 15. Manual (Position)

Uses the manual position setting to place the grain read head.

### 16. Key Track (Position)

Scales grain scan speed with the played note.

### 17. Xfade

Sets the duration of the crossfade across a loop boundary.

### 18. Axis

Selects the parameter assigned to the graph's vertical coordinate.

### 19. Y

Adjusts the vertical-axis value. It appears when an axis target is assigned.

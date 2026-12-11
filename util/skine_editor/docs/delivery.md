# Skin Studio validation and delivery

## Validation and diagnostics

The shared bridge reports schema and semantic results for SynthyBoy. Generic imports report structural findings and separate reference-schema differences. Neither diagnostic result authorizes deployment. See the [bridge operations](formats.md#bridge) and [MPC skin validator](../../../docs/MPC.md#package-layout).

## Deployment

The desktop package manager browses, inspects, imports and exports `.skin` archives. See the [manifest and fingerprint contract](formats.md#package-and-compatibility). The app cannot install or activate skins on a device.

Skin Switch checks the exact functional UI fingerprint, matching list container, GPU palette v2 and unchanged marker/protocol images. Layout, action, binding or Q-Link changes may pass the editor's schema check yet fail this gate. Experimental exports stay offline. Use the [theme archive workflow](../../../docs/ui-components/theme.md#neon-and-studio-skin-packages) for release selection and the verified device activation procedure.

## Tests and acceptance

Run the [Skin Studio development checks](../AGENTS.md). Shared Python fixtures exercise ordered native/modular round-trips, generic isolation, snapshots, preview, palette fidelity and package gates. Flutter tests cover Dart document, geometry, provider, projection and workspace behavior. Hardware compatibility requires the matching installed build and physical checks. A build on one desktop platform does not verify another.

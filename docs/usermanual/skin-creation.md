# Skin creation and customization

Customize controls and appearance independently from the sound engine.

- **Reskin:** change artwork, fonts, colors and control appearances.
- **Alternative interfaces:** create different layouts for a compatible engine and parameter contract.
- **Workflow dashboards:** arrange the exposed controls you need, such as cutoff, resonance, envelope amount, macros and effects.

Use [Skin Studio](https://github.com/Safian/MPCSkinStudio) for visual editing and its [tutorials](https://github.com/Safian/MPCSkinStudio/blob/main/util/skine_editor/docs/usermanual/README.md). For foreign plugins see its [import scope](https://github.com/Safian/MPCSkinStudio/blob/main/util/skine_editor/docs/workflows.md#generic-inspection-and-editing). Modify and distribute only assets you have permission to use.

## Source references

- [Native skin layout and tool formats](https://github.com/Safian/MPCSkinStudio/blob/main/util/skine_editor/docs/formats.md)
- [Component and token ownership](../../components/AGENTS.md), [native component catalogue](../ui-components/README.md)
- [Screen overview](en/introduction.md#the-screen), [screen bindings and GPU regions](../ui-components/screens/README.md)
- [Host parameter map](../dsp-knowledge/host-parameters.md), [GPU display contract](../../shell-mpc/ui/AGENTS.md), [theme reference](../ui-components/theme.md)
- [Host behavior](../dsp-knowledge/skin-host-behaviour.md), [MPC SDK UI reference](https://github.com/inmusic-software/mpc-plugin-builder-sdk/blob/main/docs/ui-reference.md)
- [Package layout and build](../MPC.md)

## First manual skin modification

1. Keep an untouched copy of the installed plugin; use its matching source and work on a separate branch.
2. Start with one existing control or image. Preserve bindings, tab identities, bounds mode, drawing regions, touch apertures and marker artwork according to the source references.
3. Edit the owning recipe/token for generated controls or edit hand-kept JSON/artwork directly. Review generated changes before packaging.
4. Run the [skin formatting, generation and validation workflow](../../.agents/skills/synthyboy-skin-lists-ui/SKILL.md#skin-editing).

To stage skin files without rebuilding C++, use the [skin-only build](../MPC.md#build). For installation, build the complete package using the matching architecture and follow the [installation guide](INSTALL.md).

Test readability, touch interaction, disabled states, lists, GPU graph alignment, Q-Links and sound on each intended hardware generation. Restore the untouched package if the result fails. See [validation and deployment gates](https://github.com/Safian/MPCSkinStudio/blob/main/util/skine_editor/docs/delivery.md).

Back to the [User Manual](README.md).

# Skin Studio design system

## Visual identity and tokens

Desktop chrome and exported instrument appearance are separate. On SynthyBoy skins, use the [shared palette](preview.md#palette), [native component geometry](../../../docs/ui-components/README.md) and [rendered control states](../../../components/AGENTS.md). Keep captions legible and enabled, focused and disabled states distinguishable. Moving or resizing a component must preserve its native hit region and existing bindings.

## Asset-slot lifecycle

Shared artwork is changed by its native recipe, not by painting new parameter text, hit areas or graph state into a bitmap. The [palette renderer](preview.md#palette) stages regenerated artwork outside the source document and reports unmodified assets. [AI image candidates](ai-architecture.md#image-pipeline) are concept images outside that workflow. Unknown resource or control contracts remain unverified.

### Graphic contracts by slot type

| Asset | Review |
| --- | --- |
| Background | Match viewport bounds and alpha, and check contrast behind actual controls. |
| Icon, pointer or dial | Match the owner geometry, transparent bounds, centre, track and rotation. |
| Filmstrip | Follow the owner frame dimensions, order and state mapping. |
| Native button, list or switch | Keep focus, enabled and disabled artwork distinct without changing action or touch geometry. |
| Dynamic graph | Use the actual display owner. Its [preview](preview.md#preview) supplies a C++ fixture. |
| Protocol asset | Keep markers and detection images intact. |

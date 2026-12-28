# Native block panel (PANEL)

A labelled card groups related controls. Master and Voice use group headings and keylines. See [panel.py](../../components/native/panel/panel.py).

![Panel](../../components/native/panel/img/catalog-panel.png)

- **Drawing:** drawn by the host from plain fills only: fill `surface.panel`, a 1 px border `panel.border` (four shared `keyline` definitions), the title as a native Text label in the colour `text.caption` (`panel.title`: x 14, y 4, height 28, font 16). No image file, no texture memory.
- **Behaviour:** takes no touch and has no focus (`ignoreMousePresses`, `acceptsHWFocus: No`). On the tab the panels are first in the list, so every control, marker and caption lies above them.
- **Inset panel (Osc page):** on the page itself the panel is TWO shapes and a label (3 nodes): the border colour (`panel.border`) rectangle, on it the `surface.panel` fill 1 px further in, then the title (`osc.font_em.panel_title` = 18 px, `text.caption`): `panel.inset_panel_parts(rect, title, title_handle=...)`. The block that carries its controls IS the panel (`panel.framed_definition(size, children, title)`: the definition's own background is the border colour, its first child the fill, then the title and the controls, 2 nodes). The title can be a static text or the name of a handle (`Title` / `Caption`). The host draws only a plain rectangle: the corners are square (rounded corners would need one picture per panel size, which the thin-graphics rule forbids).
- **Catalogue:** [approved panel](../../components/native/panel/catalog.json).

See the [stacked name-value field](name-value.md).

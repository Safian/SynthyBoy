# Natív blokkpanel (PANEL)

Címkézett kártya, amely egy képernyőblokk vezérlőit fogja össze (Master: OUTPUT, PITCH, VOICES, GLIDE, SCALE, TUNING, MPE; Voice: SEQUENCE, RANDOM, SCALING, TARGETS). Forrás: [`components/native/panel/panel.py`](../../components/native/panel/panel.py).

![Panel](../../components/native/panel/img/catalog-panel.png)

- **Rajz:** a host rajzolja, csak egyszínű kitöltésekből: kitöltés `surface.panel`, 1 px keret `panel.border` (négy közös `keyline` definíció), cím natív Text címkével `text.caption` színben (`panel.title`: x 14, y 4, magasság 28, betű 16). Nincs képfájl, nincs textúramemória.
- **Viselkedés:** nem fogad érintést, nincs fókusza (`ignoreMousePresses`, `acceptsHWFocus: No`). A fülön a panelek állnak elöl a listában, így minden vezérlő, jelölő és felirat fölöttük van.
- **API:** `panel_definitions([(kind, (w, h), title, subtitle)], keyline=...)` a definíciókat adja (oldalanként saját `keyline` névvel, mert a skin egy nevet egyszer regisztrál); `panel_entry(name, kind, rect, gates=...)` helyezi el; a Key 61 miatt a passzív elem is kap érvényes modellt (`Parameter 0`).
- **Elhelyezés adatból:** a panelek téglalapjai a képernyő C++ elrendezésfejlécében vannak (`shell-mpc/ui/master_native_layout.h`, `shell-mpc/ui/voice_native_layout.h`), ugyanonnan, ahonnan a C++ Q/állapot adapterek a blokkjaikat veszik.
- **Beágyazott panel (Osc oldal, 2026-11-29):** a lap oldalán a panel KÉT alakzat és egy címke (3 csomópont): a határszín (`panel.border`) téglalap, rajta 1 px-szel beljebb a `surface.panel` kitöltés, majd a cím (`osc.font_em.panel_title` = 18 px, `text.caption`): `panel.inset_panel_parts(rect, title, title_handle=...)`. A vezérlőit hordozó blokk MAGA a panel (`panel.framed_definition(size, children, title)`: a definíció saját háttere a határszín, első gyereke a kitöltés, utána a cím és a vezérlők, 2 csomópont). A cím lehet statikus szöveg vagy egy handle neve (`Title` / `Caption`). A host csak sima téglalapot rajzol: a sarkok szögletesek (lekerekítés panelméretenként egy képet kívánna, a vékony-grafika szabály tiltja).
- **Állapot:** a katalógusban még nem jóváhagyott (`catalog.json`: `approved: false`); az eszközön az owner ellenőrzi.

A közös név–érték mező egymás alatti (stacked) változata ugyanehhez az újratervezéshez készült: [nativ-nev-ertek-mezo.md](nativ-nev-ertek-mezo.md).

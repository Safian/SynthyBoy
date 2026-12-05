# Komponensek

Ez a szabály a teljes `components/` könyvtárra és minden alkönyvtárára érvényes.

- Minden komponens képeinek egyetlen tárolási helye a komponens saját `img/` mappája. A LEVEL esetében ez a `components/native/level/img/`. Ez vonatkozik az előnézetekre és a vezérlő által használt képekre, köztük a filmstripekre is.
- A komponens fejlesztésekor ellenőrizd, hogy az ott lévő képek az aktuális megvalósítást mutatják. Ha a megjelenés változott, ugyanabban a módosításban frissítsd az érintett képeket a meglévő útvonalukon. A régi változat a Git-előzményekből érhető el.
- A komponens képgenerátora (`components/native/<név>/<név>.py`) közvetlenül a komponens saját `img/` mappájába írja a végleges képet. A dokumentáció és a katalógus erre hivatkozzon. A csomagépítéshez vagy összehasonlításhoz létrehozott példány csak ideiglenes kimenet.

## Komponensenkénti tesztelés

Önálló komponens módosításakor az adott komponens izolációs próbáját és az érintett viselkedés célzott tesztjét futtasd. A repó gyökeréből a LEVEL önálló ellenőrzése: `python3 scripts/tests/test_native_component_isolation.py level`. Másik komponensnél a saját mappanevét add meg. Változatlan commiton használd a már lefutott teszt eredményét. A képernyőbekötést és a `skin/TUI.json` szerkesztését akkor ellenőrizd együtt, amikor ezek is változnak (a `skin/TUI.json` és a nem regisztrált definíciók közvetlenül szerkesztettek; a regisztrált komponensek skin-részét a generátor írja, lásd alább).

## Közös natív stílus és terjesztés (owner, 2026-11-24)

- A natív színek egyetlen forrása `components/colors.json`, a méreteké és helyi elrendezéseké `components/sizes.json`. A natív gyártófüggvények, a képgenerátorok és a kézzel karbantartott katalógus-HTML a kis `components/style.py` betöltőn keresztül ugyanazokat a névvel ellátott adatokat olvassák. Ne adj hozzá másolt hex/RGB/RGBA színt, beégetett képpontméretet vagy fallback-palettát. Verziók, paraméterazonosítók, mintadarabszámok és normalizált arányok nem stílusadatok.
- Egy natív komponens hordozható csomagja: `components/native/<név>/<név>.py`, a saját `img/` és szükség szerint `catalog.json`, valamint mellettük, a fenti közös `components/` helyen az EGY `style.py`, `colors.json`, `sizes.json`. A natív komponensek használhatják egymás publikus API-ját; az összetett komponens a meglévő alapkomponenseket használja, ne másolja azok megvalósítását. Hordozható terjesztéskor a használt natív komponensfüggőségeket és azok képeit is csomagold. A komponensenként külön másolt/generált tokenfájl nem kanonikus forrás.
- A katalógus HTML-oldalai (`docs/ui-components/kepes-katalogus.html`, `native-katalogus.html`) kézzel karbantartottak: közvetlenül szerkeszd őket, nincs generátor. Képeket és változatokat a saját komponens metaadatában válassz, méretfeliratot közös tokentől vagy képmérettől származtass.
- UI-átalakítás közben (overlay-vezérlők kivezetése, oldalak natív cellákra váltása) a tulajdonos döntése szerint nincs teszt- és buildfuttatás; az integrációs kör fordítása az ellenőrzés.

## Skin-generálás a komponensből (owner, 2026-11-30)

- A `components/native/skin-sync.json` felsorolt komponenseit (jelenleg: `band_lane`, `mod_row`, `macro_card`, `panel`, `level`, `keyboard`, `tune`, `fx_chain_tile`, `fx_dial_pill`, `fx_panel`, `choice_list`: the base list definitions, one popup `nativeListOverlay` for every list) a `scripts/sync-skin-from-components.py` generálja a `skin/` mappába: a regisztrált definíciókulcsok (`componentDefinitions.localComponentDefinitions` elemei a céltárfájlban, pl. `skin/defs_fx.json`) és a komponens képei. A `"kind": "tabs"` bejegyzés (`components/native/tabs/tabs.py`) a `skin/TUI.json` ismétlődő füleit generálja (LFO, RND, Env, Osc, Noise, Filter, Note, Velo): a fül `tabName` szerint cserélődik, a sorrend marad; egy alakhoz egy builder, egy fülhöz egy táblasor. A definíciócsaládok (a számmezők, listacellák, tárcsák, gombok, kapcsolók, panelek: a `components/sizes.json` `*.skin_*` táblái, a builder a rajzoló komponens modulja, a regisztrációban `"builder:defs_x.json"` alakban) ugyanígy generáltak; a kézzel tartott alakok listája: `python3 scripts/skin-shapes.py --hand`. Ezeket kézzel soha ne szerkeszd; a forrás a komponens (`components/native/<név>/<név>.py`).
- Regisztrált komponens módosítása után futtasd a `python3 scripts/sync-skin-from-components.py` parancsot, és commitold együtt a komponenst és a legenerált skin-változást. A `--check` kapcsoló nem ír, eltérésnél unified diffet ír és nem nulla kóddal lép ki (ezt futtatja a `scripts/tests/test_skin_sync.py`); a kézzel elhelyezett példányokat (pl. a három `Band lane` példány, a `Mod Native Normal/Scroll Row` példányok a `skin/TUI.json`-ban; a regisztrációban `"in"`: a példányokat tartalmazó fájlok) a komponens `expected` függvényével veti össze.
- A nem regisztrált komponensek és definíciók továbbra is kézzel szerkesztettek a `skin/defs_<család>.json` fájlban. Új komponens regisztrálása: a builder (`függvény(skins_dir) -> {kulcs: definíció}`) kimenete legyen bájtról bájtra a skin mostani tartalma (vagy a különbség tudatos, tulajdonosi döntés), majd vedd fel a regisztrációs fájlba.

## A natív UI paraméterszámai: `components/native/host_params/host_params.py` (owner, 2026-11-30)

- A skin `Parameter N` száma a paraméter HOST-INDEXE: a helye a host paraméterlistán (`shell-mpc/host_list.inc`, egy sor paraméterenként, csak amit valami használ: skin, Q-Link vagy a plugin a hosttal beszél róla). A natív UI handle host-indexe `hostmap::internalToHost(hostmap::kNativeUiBase + nativeui::<offset>)`. Komponens ezt a számot soha nem másolja be: `host_params.parameter("kTextEditKey")` (vagy `parameters(...)`, `parameter_numbers(...)`, `offset(...)`) a fejléceket egy kis próbaprogramba fordítja (`c++`), így a fejlécek és a `host_list.inc` az egyetlen forrás; olyan handle, ami nincs a listán, hibát ad (előbb a sorát fel kell venni). A handle-ek számai a listán nem feltétlenül egymást követők: soros számolás (`első + mező`) tilos, minden handle számát külön kell kérni.
- **Hozzáfűzési szabály:** új host paraméter a `shell-mpc/host_list.inc` VÉGÉRE kerül, soha nem közé és nem átrendezve; a skin számai sosem mozdulnak el. Ami kikerül a listáról, azt a használójával együtt kell törölni (a doksi `docs/dsp-knowledge/host-parameters.md` generált: `tools/host-param-map/host_param_map.py doc`, a `host_parameters_doc` ctest ellenőrzi, hogy minden sornak van használója). A skin 4096 alatti indexkorlátja (XL) ezzel nem érhető el.

## Paraméter-típus -> UI-kit megfeleltetés (owner, 2026-12-04)

- **`int` / numerikus érték (egész vagy folytonos szám):** SOHA nem dropdown (`selector_face` nyíllal TILOS). Megengedett UI-kit komponensek: **numerikus értékmező** (`name_value_box` / stepper, nyíl nélkül) vagy **poti** (`dial`).
- **`list` / választó (`enum` / diszkrét opciólista):** **dropdown** (`selector_face` nyíllal -> `nativeListOverlay`), vagy **poti** (`dial`), vagy 2–4 rövid opciónál **rádió-gombcsoport** (`choice_grid`).
- **`bool` / kapcsoló:** **toggle gomb** (`active_text` / power / pill).
- **`string` / szerkeszthető szöveg:** **natív billentyűzet** (`native keyboard overlay` / `ng/kbd`).

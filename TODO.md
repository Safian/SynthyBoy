# SynthyBoy — nyitott teendők

Szabály: a kész tétel törlődik (a történet a commit-üzenetekben van). Egy tétel egy sor: mi a hiba vagy a teendő, hol, és mikor kész. Minden tétel kap egy `T-NNN` számot; a számok állandók, törölt szám nem kerül újra kiosztásra. `[OWNER]` = a tulajdonos döntése kell, mielőtt valaki nekiáll. `[DEVICE]` = csak az eszközön (Key 61 / XL) ellenőrizhető. `[EAR]` = füllel kell megítélni. Az eszközön megnézendő tételek egy szakaszban állnak, képernyőnként; mindegyik alatt egy `megjegyzés:` sor van, oda írja az owner, mi történt a teszten (a megjegyzésből lesz javítás vagy törlés).

## Kiadás-kritikus (gépileg ellenőrizhető)

1. **A `shell-mpc/accept.sh` legyen zöld minden kiadásjelölt előtt**: végigfut hiba nélkül (`ACCEPT OK`), a `stub_host`, a TSan, az ASan, a `views_host`, a `mixer_binding_host` és a paraméterellenőrzések is.
2. **Hivatalos kiadásjelölt zipek (`armv7` + `aarch64`), SHA-256 összegek, `tested.json`, verzió**: a `--release` zipek újraépülnek az aktuális fáról (`scripts/package-mpc-release.py`, `scripts/product_version.py`), az összegek és a `tested.json` megvannak. Kész, ha a zipek újraépültek, és a zip-telepítő ellenőrzések (`scripts/tests/test_package_mpc_release.py`) zöldek.

## 1.0

- [ ] T-342 Paraméterindex-freeze az 1.0-tól. Az 1.0 kiadott host-paraméterlistája legyen a rögzített alap. A későbbi változások őrizzék meg a kiadott index és paraméterkulcs párokat, hogy a mentett Q-Link hozzárendelések és automatizálási sávok ugyanarra a vezérlőre mutassanak. Kész, ha az alaplista a repóban van, és egy ellenőrzés jelzi a kiadott index átszámozását vagy másik paraméterhez rendelését.

## Eszközön megnézendők (az owner végigjárja; a megjegyzés a tétel alá kerül)

### Osc

- [ ] T-128 [DEVICE] XL (később Key 61): hallgasd meg és vizsgáld meg azokat a gyári wavetable-öket, amelyeket a wavetable-lab ugrálónak pontozott; kész, ha mindegyik javítottnak, újrapontozottnak vagy a jelentésben felsoroltnak minősül.
  - megjegyzés: 

### Mod / Macros

- [ ] T-156 Hosszú nyomás a TARGETS-en egy vezérlőn (6+ soros lapozás, ADD, X, Q-Link): a hosszú nyomás a plugin saját érintésfigyelése (`shell-mpc/overlay/env_ui.h` `kLongPressMs`, 600 ms); az SDK-ban nincs hosszú nyomás akció (`ui-reference.md` 4.2: csak `Mouse Down`, `Double Click`, `Enter Pressed`, nincs `Mouse Up`), és egy forrás sem írja le, hogy a host a lenyomás idejét a pluginnak továbbítja-e. Kész, ha forrás vagy az owner szava eldönti, marad-e a hosszú nyomás.
- [ ] T-052 Key 61: játssz hangokat egy Mod slottal, nézd az élő moduláció pontjait, és mérd meg a 7 többlet jelentett kezelőt a `measurements.csv`-be; kész, ha a pontok mozognak, és a költség fel van jegyezve.
  - megjegyzés: 

### Master / Voice / presetek

- [ ] T-148 Master KEY mód (elnémított indulás, az élő és a szekvenszer MIDI szétválása lejátszás közben): egy forrás sem írja le, hogy a host az élő és a szekvenszer MIDI-t megkülönbözteti-e a plugin felé (`host-contract.md` MIDI szakasz); a szétválás a plugin saját logikája. Kész, ha a viselkedés forrásból vagy az owner szavából eldől.

### Host, gombok, Q-Linkek, szövegbevitel

- [ ] T-030 A tartalom-undo változás (görbepont UNDO/REDO, a nyitott LFO / görbeszerkesztő modelljének újratöltése a Parameter 4082 után) arm32 és aarch64 fordítása és `accept.sh`-ja pusholás előtt hátravan; a viselkedést a `content_undo_curves_host` és a `content_undo_ring_host` fedi, a hoston való viselkedésére nincs forrás. Kész, ha az arm32 / aarch64 fordítás és az `accept.sh` zöld.
- [ ] T-178 OFF modulokkal mentett és újratöltött projekt (szürke kép, megálló animáció, nincs írás Q-Link vagy érintés alatt, bájtra azonos chunk, nincs piszkos csillag): a chunk újratöltést a `chunk_load_host` és a `chunk_review_host` fedi; arra, mikor jelöli a host a projektet módosítottnak, nincs forrás (az SDK `host-contract.md` "State" szakasza csak a chunkot írja le). Kész, ha forrás vagy az owner szava eldönti, kell-e a piszkos csillag vizsgálata.
- [ ] T-179 A két példányos Macros -> Osc -> Play átmenet "0 elavult képkocka": az elavult képkockát a plugin saját számlálója méri; arra, hogyan váltja a host a példányok oldalát, nincs forrás (az Open MPC `NOTES.md` csak az insert-kori skinkötést írja le). Kész, ha forrás vagy az owner szava eldönti, kell-e a vizsgálat.
- [ ] T-184 A 16 Q-Link gomb OLED neve, célja és az LFO SMOOTH Q4/Q5 az XL-en: a nevek a `Q-Links.json` és `effGetParamName` útján jönnek (SDK `ui-reference.md` 8, `host-contract.md`), a kód ezt a q_router tesztekkel követi (`q_router_host`, `q_router_review_host`); arra, mit mutat az XL OLED ismeretlen vagy odatévedt indexnél, nincs forrás (`open-mpc-qlinks.md` 5. szakasz). Kész, ha forrás vagy az owner szava eldönti, kell-e a vizsgálat.
- [ ] T-188 A fizikai VOLUME Q-Link a master hangerőt ugrás nélkül mozgatja: a `master.volume` az 1. host paraméter (host index 0), a host a 0. paramétert minden prepare-nél 1.0-ra majd vissza állítja (SDK `host-contract.md` 7. lépés, Open MPC `NOTES.md`), amit a kód a `synthyboy_mpc.cpp` "parameter 0 toggle" ágában visszatartja; arra, hogy a VOLUME Q-Link melyik host paramétert hajtja, nincs forrás. Kész, ha forrás vagy az owner szava eldönti.
- [ ] T-192 Key 61: futtass 2-4 SynthyBoy sávot együtt; kész, ha nincs Spectral indítási tüske, a 4. sáv belefér a RAM-ba, és a pluginlista görgetése nem omlik össze.
  - megjegyzés: 
- [ ] T-189 Megosztott .xpl csempe megnyitása és betöltése (XL); USB-egér hotspot, z-sorrend, kattintás és görgetés (XL, Key 61): egy forrás sem írja le, hogyan kezeli a host a megosztott .xpl-t külső pluginhoz és az USB-egeret a plugin-oldalon (Open MPC `docs/SDK-PORTING.md` 16. szakasz csak az .xpl plugin-útvonalát írja: a host eltérő útvonalnál "not for this plugin"-t mond). Kész, ha forrás vagy az owner szava eldönti.
- [ ] T-190 XL padek (Full Level be és ki) és Key 61 MIDI 72..98 billentyű és pad: üss meg több erősséggel; kész, ha a mért velocityk a `measurements.csv`-ben vannak.
  - megjegyzés: 
- [ ] T-194 Készítsd el a kiadás hősképernyőképeit a Key 61-en és az XL-en, és válaszd ki őket; kész, ha a kiválasztott fájlok be vannak commitolva.
  - megjegyzés: 

### Fülre: motorváltozások

- [ ] T-213 [EAR] XL (tier high): hallgasd a torzított oszcillátorokat (Dist / Sync warpok, tartott hangok és akkordok) a kétlépcsős 4x decimátorral az előző buildhez képest; 1,6 mintával később szólnak; kész, ha az owner elfogadja, vagy a változás vissza van csinálva.
  - megjegyzés: 
- [ ] T-214 [EAR] XL (tier high): hallgasd a 15 Dist / Quantize warpot 2,0-ás sávkorláttal (átlagosan kevesebb aliasing, az egyes Quantize, Linear Fold, Sine Fold, Sine Shaper hangokon legfeljebb +6,2 dB); kész, ha az owner elfogadja, vagy a változás vissza van csinálva.
  - megjegyzés: 
- [ ] T-319 [EAR] Fülre: hallgasd a Flip / Mirror / Pulse warpot a 2,0-ás sávkorláttal (4x, tier medium / high / XL; kevesebb alias, a Sync / Sync Var marad 3,2-n); kész, ha az owner elfogadja, vagy a változás vissza van csinálva (`warpReadsAt2` a `warp.h`-ban).
  - megjegyzés: 

## Eszközmérések (eszköz és mérőeszköz kell; nem szemrevételezés)

- [ ] T-344 A `docs/screens/*.jpg` képernyőképek frissítése az XL-ről: kész, ha a képek az aktuális kinézetet mutatják.
- [ ] T-343 Key 61, több sávos CPU/RAM-próba (CPU-kilógók): kész, ha lefutott és az eredménye mérési sor a `docs/measurements/measurements.csv`-ben.
- [ ] T-130 Key 61, 256 képkockás wavetable: a kattanásmentes élő tábla-váltás ellenőrzése hallgatással; kész, ha tábla-váltáskor nincs kattanás.
- [ ] T-136 Key 61: hallgasd össze a 16 hangos Spectral akkord lecsengő hangjait `900` és `1700 us` indítási kerettel (`docs/dsp-knowledge/spectral-start.md`), és jegyezd fel a választott értéket; kész, ha az érték le van írva.
- [ ] T-191 Rögzítsd a Key 61 0 dBFS feletti (`+7,11 dB`) loopback hangját, hogy eldőljön, hardveres konverterklippelés vagy OS-limiter okozza, és dokumentáld; kész, ha az ok le van írva.
- [ ] T-198 Mérd Key 61-en az `effSetProgram` hívás saját idejét sorozatos preset-betöltésnél; a plugin a régi hangot 8 ms alatt kivezeti és utána vált (`kPresetFadeSeconds`), csak a host hívási késleltetése nyitott. Kész, ha a szám a `docs/measurements/measurements.csv`-ben van.

## Kód, dokumentáció, döntések (eszköz nélkül)

- [ ] T-349 A `Mod` `suspendNative` és az LFO / Filter csomópontok csökkentésének befejezése (a fülváltás költsége a belépő fül csomópontjait követi: `skin-host-behaviour.md` "Tab switch cost follows the tab entered"); a hiányzó adat: melyik csomópont-szám alatt gyors a Key 61 fülváltása; erre egy forrás sincs. Kész, ha a csomópontok csökkentése megtörtént és a `skin-sync`, a validátor zöld.
- [ ] T-350 Kiadásjelölt és nyilvános export: `scripts/release-candidate.sh --source-url <az új SynthyBoyVST repó címe>` (a cím a tulajdonostól jön, `MPC_SDK` beállítva), majd `scripts/export-public-repo.py` pillanatkép az új repóba. Kész, ha megvan a két zip az ellenőrző összegekkel és az export `--check` 0 hibát ad.
- [ ] T-348 A skinnek 37 füle van, az SDK `ui-reference.md` 3.5 legfeljebb 32 fület enged ("tabs beyond those limits are not supported"); a skin mindkét eszközön fut (`docs/MPC.md`), az SDK ellenőrző a "37 tabs; at most 32" hibát adja, amit a `scripts/build-mpc.sh` kiszűr, a validátor figyelmeztet (`PROVEN_MAX_TABS`). Egy forrás sem írja le, mi történik 32 fölött; a hiányzó adat: a 32 fölötti fülek támogatottsága. Kész, ha a fülek száma 32-re csökken (az LFO 1..10 + RND 1..4 egy lapra vonása a `skin-host-behaviour.md` szerint elvetett) vagy a 37 forrásból elfogadott.
- [ ] T-347 Az XL projektbetöltés lefagyott (Loading Track Outputs 31/32), amikor a skin csak a Mixer sávfeliratokban tért el (`showWhenDataModelInvalid` "Hide" -> "Show" és a közös `sharedNativeLabel459` típus; `docs/dsp-knowledge/skin-host-behaviour.md` "A skin change that froze the host on project load"); az `e8a6d1219` commit az új `mixerDestination56LabelStyle`, `mixerSliderLEVEL254LabelStyle`, `mixerSliderLEVEL470LabelStyle` definíciókat a régiek mellé veszi, és a skin ma betölt; az SDK `ui-reference.md` 5.2 a `Show` értéket "mindig rajzolt"-nak írja, az okot egy forrás sem adja. Kész, ha az ok forrásból vagy az owner szavából ismert, vagy a régi definíciók törölhetők.
- [ ] T-346 A rálátó görbék (a plugin rajzolta réteg) hiányoznak, amikor a DRM plane nem látszik (készenlét, a host képnézői). A terv: a nyugvó kép a host elsődleges framebufferébe kerül, a plane csak animáció alatt (`shell-mpc/overlay/drm_linux.h` az elsődleges buffert csak olvasásra képezi le, `PROT_READ`). Nincs forrás arra, hogy egy plugin a host scanout bufferébe írhat-e és hogy a host nem írja-e felül (az SDK és az Open MPC források a framebufferről nem szólnak, a plugin-rajzolt réteg saját építés); a hiányzó adat: az írható leképezés megengedett-e és a host újrarajzol-e rá. Kész, ha ez forrásból vagy az owner szavából eldől, és a nyugvó oldal a plane nélkül mutatja a görbéket.
- [ ] T-334 A panel konténer listanyitói Enterre a `ListOpen` Button fogantyúján `Toggle Switch`-et írnak (`components/style.py` `list_open_actions (button=...)`); arra, hogy a `ResetOnGestureEnd/Parameter <slot>` leképezésen át a `Toggle Switch` újra élesít-e (a nyitó írás > 0.5 nyitási kérés, soha nem tárolt), nincs forrás (SDK `ui-reference.md` 4.2, 7.2 csak a modifier nevét és a `Toggle Switch` handlert írja). A kód: a plugin oldali újraélesítés lehetősége `shell-mpc/choice_list_slots.h`. Kész, ha forrás vagy az owner szava dönt a plugin oldali újraélesítésről.
- [ ] T-338 Félretett oldalon belüli listapanel (`list.container` = `panel`, nem az alapértelmezés; a tulajdonos: "A mi választónk jobb! Az marad! Ezt tedd el! Később még megnézzük, mit lehet ebből kihozni!"): a Key 61-en szellős (az egész oldalt takarja, de a sorok csak a bal 426 px-ben állnak, 50 px magasak), a 72 px-es címsor üres, és két oldaljelölő pötty kilátszik (kép: `.hw-local/mpc-perf/manual-test/k61-panel-osc-source-basic.png`). Kész, ha a tulajdonos újra elővette, és a panel elrendezése el van döntve.
- [ ] T-327 Rajzolt elemek natív kiváltása (agent recommendation, felmérés forrásból, eszközön nem próbálva; SDK `ui-reference.md`, Open MPC `SDK-PORTING.md`): az Osc 2D/STACK rádiócsoport, a Master glide görbe és az FX CPU-jelzők kész (eszközön nem ellenőrizve). Hátra: 1 kiváltható (Voice lépéspontok 8 jelzőlámpával), 3 részben (burkológörbe és Multisample ENVELOPE natív `Envelope` DAHDSR-rel: elvész a futó pont, vonalzó, szellemgörbe, zoom; Osc REGION vonalak Sliderrel), 3-at egy eszközpróba dönt el (`XYPad` a formáns padhoz és a hangjelölőkhöz, `HaloDisplay` a Play modulációs ívhez, `qlinkBoundsData` a Q-keretekhez), 8 nem (hullámkép, LFO alak és szerkesztő, szűrőgörbe, PZ és NOTE/VELO görbeszerkesztő, FX kijelzők, makró-grafikon: a `Plotter` nem rajzol). Kész, ha az owner eldöntött, melyik próba induljon, és a Voice, a Mod oldal egy-egy elem kiváltásával rajzolt kép nélkül maradna.
- [ ] T-093 Kiadás utáni feladatok az owner jelére: katalóguslista a kiadási képpel és címkével, Open MPC PR, közösségi poszt (ellenőrzőlista C3–C8).
- [ ] T-019 Nyitott: az owner füle egy 4x warp presettel a kétlépcsős decimátor előtte/utána (a commit önállóan elhagyható), és az owner döntése, hogy a Math economy 4x alakja (`dot128`, 128 tap, csak a `low,warp=4x` bench lépésben) is a két lépcsőre költözik-e (ha igen, a `kDecimator4` / `dot128` törlődik); a pitch-ratio és az előtöltés törlése a T-218-ban; az XL A/B/A és az AArch64 tárgykód ellenőrzése kész (m-148, m-149).
- [ ] T-020 Nyitott: az owner füle egy Dist warp presetnél előtte/utána (`--no-aa 16` adja a régi olvasást); a polinomformák nem kerülnek be, az XL-en a könyvtár gyorsabb ([m-152](docs/measurements/README.md#m-152)).
- [ ] T-022 [EZKÖZÖN] Füllel ellenőrizni a gyors felfelé menő szűrőburkolókat (minden mozgó cutoffos render megváltozott minden tieren) és az XL szintkeverését (költsége [m-155](docs/measurements/README.md#m-155)); a simító sorozat eszközköltségére nincs kapcsoló, amivel szemben mérhető volna. Kész, ha meghallgatva van.
- [ ] T-076 Adatkerék nyitott listapanelen: forrásból (SDK `ui-reference.md` 5, 6.1; Open MPC `NOTES.md` "Input probe", `SDK-PORTING.md` 15) a kerék a hardverfókuszos komponensre hat; arra, hogyan veszi át a fókuszt egy sor, amikor a nyitó megtartja azt, nincs forrás. A mért állapot: `m-167` (Key 61: a kerék nem éri el a sorokat, a megnyomása a host TRACK SETTINGS-ét nyitja; XL nincs mérve); a popup konténerben a kerék a host popupban halott (`skin-host-behaviour.md`).
- [ ] T-086 [OWNER] Döntés és hozzászólás Andy vlogkommentjének tényhelyesbítéseiről.
- [ ] T-087 Az 1.0 utáni teendők (`param lock`, `MIDI learn`, nagy felbontású wavetable, RR hangprioritás, burkolónkénti kezdőpont, wavetable-zajra): a kiadás után válogasd szét; kész, ha mindegyikből tétel vagy törlés lett.
- [ ] T-221 Key 61: a host Q-Link áttekintő nézete preset-váltás után az új Q értékekkel és nevekkel (a host újraolvasása után, plugin-frissítés nélkül) rögzítendő, az eredmény `measurements.csv` sor.
- [ ] T-312 [OWNER] Az MPC felé 191 motorparaméternek van közvetlen host-indexe, 2575 motorkulcsnak nincs. A Play és Q-Link proxyk az aktuális céljukat tudják írni, de a plugin ezeket az `effCanBeAutomated` hívásnál nem jelöli automatizálhatónak. Kész, ha egy Key 61 munkamenet alapján megvannak a ténylegesen hiányzó sávok kulcsai a `shell-mpc/host_list.inc` bővítéséhez, vagy a tulajdonos megerősíti, hogy a közvetlen lista elég.
- [ ] T-340 Osc A wavetable: a fejléc forrásneve a Q4 forgatásakor a nevek frissítése után (`kPageSwitchSettleMs`, 2,5 s) követi a görbét (állapotsorok `osc_source_label*`, `play_osc_source_label_*`); a kódot az `osc_source_label_host` fedi, az Open MPC "Names and display text" szabálya szerint a host a neveket `audioMasterUpdateDisplay`-re olvassa újra (`open-mpc-parameters-lock-naming.md`); arra, mennyi a host újraolvasási késése, nincs forrás. Kész, ha forrás vagy az owner szava dönt arról, kell-e gyorsabb út (pl. a cellaérték léptetése).

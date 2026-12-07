# SynthyBoy — nyitott teendők

Szabály: a kész tétel törlődik (a történet a commit-üzenetekben van). Egy tétel egy sor: mi a hiba vagy a teendő, hol, és mikor kész. Minden tétel kap egy `T-NNN` számot; a számok állandók, törölt szám nem kerül újra kiosztásra. `[OWNER]` = a tulajdonos döntése kell, mielőtt valaki nekiáll. `[DEVICE]` = csak az eszközön (Key 61 / XL) ellenőrizhető. `[EAR]` = füllel kell megítélni. Az eszközön megnézendő tételek egy szakaszban állnak, képernyőnként; mindegyik alatt egy `megjegyzés:` sor van, oda írja az owner, mi történt a teszten (a megjegyzésből lesz javítás vagy törlés).

## Kiadás-kritikus (gépileg ellenőrizhető)

1. **A `shell-mpc/accept.sh` legyen zöld minden kiadásjelölt előtt**: végigfut hiba nélkül (`ACCEPT OK`), a `stub_host`, a TSan, az ASan, a `views_host`, a `mixer_binding_host` és a paraméterellenőrzések is.
2. **Hivatalos kiadásjelölt zipek (`armv7` + `aarch64`), SHA-256 összegek, `tested.json`, verzió**: a `--release` zipek újraépülnek az aktuális fáról (`scripts/package-mpc-release.py`, `scripts/product_version.py`), az összegek és a `tested.json` megvannak. Kész, ha a zipek újraépültek, és a zip-telepítő ellenőrzések (`scripts/tests/test_package_mpc_release.py`) zöldek.

## Kiadási teendők 0.9-től

Ezt a szakaszt a 0.9-es verziótól kell elővenni.

- [ ] T-342 Paraméterindex-freeze az 1.0-tól. Az 1.0 kiadott host-paraméterlistája legyen a rögzített alap. A későbbi változások őrizzék meg a kiadott index és paraméterkulcs párokat, hogy a mentett Q-Link hozzárendelések és automatizálási sávok ugyanarra a vezérlőre mutassanak. Kész, ha az alaplista a repóban van, és egy ellenőrzés jelzi a kiadott index átszámozását vagy másik paraméterhez rendelését.

- [ ] T-350 Kiadásjelölt és nyilvános export: `scripts/release-candidate.sh --source-url <az új SynthyBoyVST repó címe>` (a cím a tulajdonostól jön, `MPC_SDK` beállítva), majd `scripts/export-public-repo.py` pillanatkép az új repóba. Kész, ha megvan a két zip az ellenőrző összegekkel és az export `--check` 0 hibát ad.

## Eszközön megnézendők (az owner végigjárja; a megjegyzés a tétel alá kerül)


### Osc

- [ ] T-128 [DEVICE] XL (később Key 61): hallgasd meg és vizsgáld meg azokat a gyári wavetable-öket, amelyeket a wavetable-lab ugrálónak pontozott; kész, ha mindegyik javítottnak, újrapontozottnak vagy a jelentésben felsoroltnak minősül.
  - megjegyzés: 

- [ ] [DEVICE] Ellenőrizd a skálaváltás és a Snap Note hanghatását az XL-en. A jobb alsó zongorán a fehér C és a fekete C# a megfelelő hangot kapcsolja. Kész, ha a kiválasztott skála és a Snap Note állapota a várt hangmagasságot adja.

- [ ] [DEVICE] Ellenőrizd a Setup From Akai Hardware MIDI-billentyűzetes bemenetét az XL-en. Az XL padjairól a két oktáv G♯-ja ugyanazt a zongorabillentyűt kapcsolta be, majd ki, a referenciakép friss. Kész, ha az XL-re kötött és a SynthyBoy sávra irányított MIDI-billentyűzeten két oktáv azonos hangja is így vált, kikapcsolt kapcsolónál pedig a kijelölés érintetlen marad.

- [ ] [DEVICE] Ellenőrizd az OSC Setup Unison potijain a húzást XL-en. Kész, ha az aktív potik kijelzett értéke követi az érintőképernyős húzást.

- [ ] T-353 [DEVICE] Ellenőrizd a Setup, MAP, SLICE és GRAIN hátralévő választóit mindkét MPC-n. Kész, ha az aktuális érték megjelenik, a legördülő mező listája nyílik, és a választott listaelem vagy rádiógomb értéke visszaolvasható.
  - megjegyzés: XL-en ellenőrizve a Ratio és Ratio Source megjelenése, a Contig. fázismemória, a Fixed gain, a Stack Intervals, az 1x/2x/3x, a Major és Custom Scale, a Snap Note, a MAP Curve 3, a NOISE KIND Noise és Sample állása, a SLICE Auto, One slice és ±400%, valamint a GRAIN Density BPM, Length BPM és Random visszajelzése. A Key 61-en a Setup Pitch, Memory és Law, a MAP Curve, a Sample Slice Mode, Play és Scan Range, a Grain Density Mode, Length Mode és Spawn Pattern, valamint a Noise Kind minden állása visszaolvasható volt.

- [ ] [DEVICE] Ellenőrizd az XL-en a natív VOICES számmező függőleges húzását. Kész, ha Wavetable és a többi érintett forrástípus 1–16 közötti értéke a húzás után visszaolvasható.

- [ ] [DEVICE] Ellenőrizd az XL-en a Noise Sample mód fejlécbeli mintaválasztóját (`oscHeaderNoiseSample` / `oscHeaderSample`). Kész, ha Sample állásban a fejléc megnyitja a közös fájlböngészőt (`kNoiseSampleOsc`), a választott minta neve megjelenik és visszaolvasható, miközben Noise állásban a generátorlista (`noise.sample`) megmarad.

- [ ] [DEVICE] Ellenőrizd az XL-en az OSC A és C forrásválasztójának nyitását (`SettingsBank::postSourceOpener`, `displayWake`). Kész, ha tabváltás, típusváltás, újranyitás és a natív VOICES szerkesztés bezárása után is az első megnyitásra megtelik a SELECT fiók/panel.

- [ ] [DEVICE] Ellenőrizd az XL-en a SLICE és GRAIN oldalak kapcsolóit (`oscNativeSetting_toggle`). Kész, ha minden érintett kapcsoló felirata és kiemeléssel jelzett be/ki állapota egyértelműen olvasható és kapcsolható eszközön is.

- [ ] T-354 [DEVICE] Ellenőrizd az Oscillator Setup típusfüggő mezőinek hanghatását az [OSC review](.agents/REVIEW.md#osc-ad--options-és-detail-funkcióaudit) alapján. Kész, ha a látható mezők mérhetően hatnak, és célzott hangteszt lefedi a Semitones és Ratio módot, valamint a fájlalapú KEY FOLD útvonalát.
  - megjegyzés:

- [ ] T-355 [DEVICE] Ellenőrizd az Oscillator Setup ActiveText kapcsolóit Key 61-en. Kész, ha a kapcsolás visszajelzése és a feltételesen látható kapcsolók működése eszközön igazolt.
  - megjegyzés:

- [ ] Az OSC részletrácsból hiányzik a Sample SLICE kézi szeletválasztójának bipoláris poti-változata, a Spectral SCAN KEY TRACK és a Multisample ENV OVERRIDE kapcsolója. Kész, ha a megfelelő nézetekben a natív mezők láthatók, kezelhetők és a fülek beleférnek az elemszámkapuba.

### Mod / Macros

- [ ] T-156 Hosszú nyomás a TARGETS-en egy vezérlőn (6+ soros lapozás, ADD, X, Q-Link): a hosszú nyomás a plugin saját érintésfigyelése (`shell-mpc/overlay/env_ui.h` `kLongPressMs`, 600 ms); az SDK-ban nincs hosszú nyomás akció (`ui-reference.md` 4.2: csak `Mouse Down`, `Double Click`, `Enter Pressed`, nincs `Mouse Up`), és egy forrás sem írja le, hogy a host a lenyomás idejét a pluginnak továbbítja-e. Kész, ha forrás vagy az owner szava eldönti, marad-e a hosszú nyomás.
- [ ] T-052 Key 61: játssz hangokat egy Mod slottal, nézd az élő moduláció pontjait, és mérd meg a 7 többlet jelentett kezelőt a `measurements.csv`-be; kész, ha a pontok mozognak, és a költség fel van jegyezve.
  - megjegyzés: 

### Master / Voice / presetek

- [ ] T-351 [DEVICE] Tuning & MPE (14 kontroll és a javítás a `.agents/REVIEW.md`-ben). Kész, ha a fizikai Q-Link és a kapcsolók állapotjelzése ellenőrzött, a User file és az MTS-ESP/NOTE-ON elérhetőségét a felület egyértelműen jelzi, és a Mark Only kijelzése igazolt a hardveren.
  - megjegyzés:

- [ ] T-148 Master KEY mód (elnémított indulás, az élő és a szekvenszer MIDI szétválása lejátszás közben): egy forrás sem írja le, hogy a host az élő és a szekvenszer MIDI-t megkülönbözteti-e a plugin felé (`host-contract.md` MIDI szakasz); a szétválás a plugin saját logikája. Kész, ha a viselkedés forrásból vagy az owner szavából eldől.

### Host, gombok, Q-Linkek, szövegbevitel

- [ ] T-030 A tartalom-undo változás (görbepont UNDO/REDO, a nyitott LFO / görbeszerkesztő modelljének újratöltése a Parameter 4082 után) arm32 és aarch64 fordítása és `accept.sh`-ja pusholás előtt hátravan; a viselkedést a `content_undo_curves_host` és a `content_undo_ring_host` fedi, a hoston való viselkedésére nincs forrás. Kész, ha az arm32 / aarch64 fordítás és az `accept.sh` zöld.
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

- [ ] T-344 A `docs/screens/*.jpg` képernyőképek frissítése az XL-ről: kész, ha a képek az aktuális kinézetet mutatják, a [számozott kontrollreferencia](docs/usermanual/controls/README.md) hiányzó nézeteihez van forrásfotó és minden látható kontroll számozott, a két FX előnézetet eszközfotó váltja fel, és a generátor ellenőrzése zöld.
- [ ] T-343 Key 61, több sávos CPU/RAM-próba. A korábbi debug build négy Spectral sávos alapmérése: m-169–m-171. Kész, ha az aktuális build 2–4 egyidejű sávval mért CPU-kilógói és a rendelkezésre álló RAM a `docs/measurements/measurements.csv`-be kerültek.
- [ ] T-130 Key 61, 256 képkockás wavetable élő váltása tartott hangon. Az Sbtestben mindkét irányban igazolt a tábla cseréje, a Master csúcs az állandósult értéken belül maradt (m-172). Kész, ha kimeneti hang alapján eldőlt, van-e rövid kattanás; a mintánkénti folyamatos jel erről a futásról nem áll rendelkezésre.
- [ ] T-136 Key 61: hallgasd össze a 16 hangos Spectral akkord lecsengő hangjait `900` és `1700 us` indítási kerettel (`docs/dsp-knowledge/spectral-start.md`), és jegyezd fel a választott értéket; kész, ha az érték le van írva.
- [ ] T-191 Rögzítsd a Key 61 0 dBFS feletti (`+7,11 dB`) loopback hangját, hogy eldőljön, hardveres konverterklippelés vagy OS-limiter okozza, és dokumentáld; kész, ha az ok le van írva.
- [ ] T-198 Mérd Key 61-en az `effSetProgram` hívás saját idejét sorozatos preset-betöltésnél; a plugin a régi hangot 8 ms alatt kivezeti és utána vált (`kPresetFadeSeconds`), csak a host hívási késleltetése nyitott. Kész, ha a szám a `docs/measurements/measurements.csv`-ben van.

## Kód, dokumentáció, döntések (eszköz nélkül)

- [ ] T-358 A Skin Studio Flutter-felülete ellenőrzésre vár. Kész, ha az `util/skine_editor/app` könyvtárban a `flutter analyze` és a `flutter test` sikeres.

- [ ] Takarítsd ki az OSC régi típusoldalainak nem olvasott `specVisible_` és `groupBlock_` állapotmezőit és a régi Choice-léptető maradványait. Kész, ha a típusoldalak natív választói és navigációja továbbra is működnek.
- [ ] T-357 [EAR] Külső presetimport hanghűsége: a `wamwam 2` automatikus importjában a mért Tube/Sine Shaper görbék és a háromsávos detektor javítása után a cutoff teljes tartománya, a modulált cutoff és rezonancia szintkorrekciója, valamint a drive szerinti erősítés működik. A száraz szűrőág a mért Drive-görbét használja. A phaser kezdeti fázisa és alapgörbéje, a háromsávos kompresszor alapbeállításai és az L6 FX-szűrő lineáris útja és cutoff modulációja mérve és javítva. Az MG Low 12 nedves ágának túl korai telítése és a háromsávos detektor csúcstartása javítva. A 16 szólamú unison RAND-görbéje, a hidegindítás első fázisai és a monó fázisfolytonosság javítva. A wavetable-kimenet indítási szűrőválasza, a warp lekeverési késése és a monó zajminta folytonossága mérve és javítva. Az MG Low 12 cutoff időzítése és a phaser all-pass jelútja, visszacsatolása és sweepje javítva. A háromsávos kompresszor váltója az eredeti frekvenciákat és a mért mélysáv-jelutat használja. A sztereó teljesítményen alapuló kompresszordetektor, a sávonkénti release, a kimeneti DC-szűrés és a makeup átváltása mérve és javítva. Azonos bemeneten a kompresszor hibája közelít a száraz váltó hibájához (m-214), a teljes klip spektruma még eltér (m-215). A Sine Shaper köztes warp-értékei és az MG Low 12 alsó cutoff-tartománya, bemeneti Drive-ja és rezonanciája mérve és javítva. A mintás zaj az eredeti lineáris szintet kapja (m-216–m-220). A két oszcillátor kihagyott kezdőfázisa, az importált wavetable léptetett frame-határa és hangolási referenciája javítva (m-221–m-224). A forrás első hangjának mért indítási szintkülönbsége előfutással eltűnik (m-225). Az egymástól teljes csenddel elválasztott nyitó monó hangok unison-kezdőfázisai javítva (m-226–m-227). A mért legato és összeérő nyitó átmenetek utáni különálló hangok kezdőfázisa javítva (m-250–m-251). Más hangelőzmények és a mért sorozaton túli hangok pontos kezdőfázisa nyitott. Az importált LFO kapcsolt végpontja, a néma oszcillátor fázisfolytonossága, az MG Low 12 Var erősítése és a fájlos zaj lassú Color-tartománya javítva (m-228–m-232). Az Envelope LFO tartott végértéke, a modulált FX Filter száraz/nedves erősítése és az undriven L6 átvitele javítva (m-233–m-236). A közvetlen wavetable-kimenet magasainak esése és a két warp kettős mintaszakasz-átlagolása javítva (m-237–m-239). A túl nagy sztereó cutoff-eltolást az importált hangszűrő Stereo vezérlőjének köbös görbéje javítja (m-244–m-245). A teljes klip spektrumában, a közvetlen wavetable-kimenet fázisában és az MG Low 12 modulált cutoff-válaszában maradt eltérés (m-246). A phaser nagy Depth melletti integrátorerősítése és a modulálható Mix görbéje javítva (m-240–m-242). A szélső effektbeállításoknál maradt kis phasereltérés. A kompresszor burkolóhibája azonos bemeneten a preset Mix állásán is csökkent, az azonos forrásbemenetes újramérés alapján a fő hiba már a kompresszor előtt jelen van (m-243). Az egységes import–render mérés az eredeti MIDI-n reprodukálja az eredményt, a vegyes legato és különálló frázison a RAND szerinti fázisátadás hibáját azonosítja (m-247–m-248). A második preset önálló importfedettségi eset. A mért cutoff-eltérésre egyetlen időeltolás nem adott általános javulást (m-249). A teljes klip burkolója még eltér. Kész, ha azonos MIDI-vel, illesztett szinten egyezik az eredetivel, a klip lejátszását érintő kimaradások rendezettek, és az importált preset a natív MPC hostban is ellenőrzött. A csomagolt ARM64 plugin az XL-en elkülönített VST2 tesztben mindkét frázist lejátszotta, és mért néma ablak nélkül közelítette a referenciát (m-252). A vegyes frázisban a legnagyobb hangonkénti hullámforma-eltérés a második különálló hangon látszik, és állandó mintaeltolás nem javítja (m-253). Az MPC alkalmazás valós idejű lejátszása még ellenőrizendő. A közös replay két formátummal fut; a létraszűrős eset és a száraz oszcillátor eltérése (m-247, m-255), az aux-görbék és a tartománykorlátozás vizsgálata, további Vital-presettek, valamint az MPC host-visszamérés nyitott. Azonos frame-en a magas felhangkorlátozást külön ellenőrizni kell (m-257). A simított pozíció után maradó kis, előjel szerint különböző időfüggő modulációs hibát akkor vedd elő, ha a több táblaméretes visszamérésen hallható hibát vagy kapuhibát okoz (m-260). Az aux görbékhez és a kParamOut skálájához külön referencia-söprést kell összevetni a konverter eredményével.
- [ ] T-349 Key 61 hardveres ellenőrzés: válts Mod, LFO, RND és Filter között. Ellenőrizd a Mod lista zárását és a késői írások eldobását, az ADD TARGET helyes forrását, a Filter STYLE kijelzését és a Q-Link célpontját. Kész, ha az élő ellenőrzés sikerült, a képek frissültek, és egy külön A/B/A mérés igazolja a fülváltás idejét.
- [ ] T-346 Az Osc A nyugvó görbéje az XL-en a host képében marad halványítás és ébresztés közben. A 2D–STACK–2D és a POWER-próbában az overlay átveszi a rajzolást, majd a görbe visszakerül a host képébe (`../.hw-local/mpc-perf/xl-t346-wave-handoff/`). A Key 61-en a GPU-réteg tartja láthatóan a görbét. Hostpufferbe írás nélkül is látszott a váltás mindkét irányában, halványítás alatt és ébresztés után (m-177). Nyitott: a statikus képben látható kis oldaljelölők eltakarása anélkül, hogy az oldalazonosítás sérülne. A külön, helyi Key 61 böngészős élőkép (`scripts/k61-live-screen.py`) mutatja a görbét a 2D–STACK átmenetben és standby alatt is. A gyári MPC Remote Screen Viewerben az Osc A görbéje üres. Az XL nyers primary-plane mentésében látható görbe sem jelent meg a Viewerben (`d3a53e633`). A gyári Viewer támogatása félretéve. Folytatható, ha az MPC hostja hozzáférést ad a Remote Screen képforrásához. Az eltérés [ismert hibaként szerepel az OSC kézikönyvében](docs/usermanual/en/oscillators.md). Az újbóli eszközpróbán a gyári Viewerben a görbének nyugalomban, 2D–STACK váltás közben és standby alatt is látszania kell.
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
- [ ] T-340 Osc A wavetable: a fejléc forrásneve a Q4 forgatásakor a nevek frissítése után (`kPageSwitchSettleMs`, 2,5 s) követi a görbét (állapotsorok `osc_source_label*`, `play_osc_source_label_*`); a kódot az `osc_source_label_host` fedi, az Open MPC "Names and display text" szabálya szerint a host a neveket `audioMasterUpdateDisplay`-re olvassa újra (`open-mpc-parameters-lock-naming.md`); arra, mennyi a host újraolvasási késése, nincs forrás. Kész, ha forrás vagy az owner szava dönt arról, kell-e gyorsabb út (pl. a cellaérték léptetése).

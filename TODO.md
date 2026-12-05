# SynthyBoy — nyitott teendők

Szabály: a kész tétel törlődik (a történet a commit-üzenetekben van). Egy tétel egy sor: mi a hiba vagy a teendő, hol, és mikor kész. Minden tétel kap egy `T-NNN` számot; a számok állandók, törölt szám nem kerül újra kiosztásra. `[OWNER]` = a tulajdonos döntése kell, mielőtt valaki nekiáll. `[DEVICE]` = csak az eszközön (Key 61 / XL) ellenőrizhető. `[EAR]` = füllel kell megítélni. Az eszközön megnézendő tételek egy szakaszban állnak, képernyőnként; mindegyik alatt egy `megjegyzés:` sor van, oda írja az owner, mi történt a teszten (a megjegyzésből lesz javítás vagy törlés).

## Kiadás-kritikus (első 10)

1. **A `shell-mpc/accept.sh` legyen zöld minden kiadásjelölt előtt**: végigfut hiba nélkül (`ACCEPT OK`), a `stub_host`, a TSan, az ASan, a `views_host`, a `mixer_binding_host` és a paraméterellenőrzések is.
2. **Hátralévő `armv7` (Key 61) futásellenőrzések**: az újratervezett `Osc` képernyő utómunkái (`T-026`) és a `PRESET` dupla koppintás lefagyásának ellenőrzése. Kész, ha mindkettő tiszta a Key 61-en.
3. **Egy közös checkoutban véletlenül bekerült commitok és az XL betöltési SEGV kérdése**: az owner döntse el, marad-e vagy visszacsinálódik a `program_list.h` / `state.cpp` változás (`335abd47b`, `37d41f579`), erősítse meg, hogy az XL `effSetChunk` SEGV megszűnt, és hogy a `mixerDestination56LabelStyle` (`e8a6d1219`) fagyás nélkül betölt a Key 61-en és az XL-en.
4. **A rálátó görbék hiányoznak, amikor a plane nem látszik (készenlét, a host képnézői)**: a `T-125` csak az ébredést igazolta (`m-093`, `m-095`); készenlétben a plane ki van kapcsolva, ezért a görbék eltűnnek. A javítás a `T-302`. Kész, ha készenlétben is látszanak a görbék.
5. **A listapanel ellenőrzése minden képernyőn**: hátravan az eszközön látni a nyitást, a levélsoros és a panel melletti lezárást, a fülváltásos lezárást és a görgetőkereket (`T-076`, `T-200`). Kész, ha mindkettő működik az eszközökön.
6. **Hivatalos kiadásjelölt zipek (`armv7` + `aarch64`), SHA-256 összegek, tiszta zip-telepítés**: a legutóbbi UI- és skinjavításokkal kell újraépíteni a `--release` zipeket; hátravan a host-UI hibajelzés arra az esetre, ha az overlay nem indul. Kész, ha a zipek újraépültek, az összegek és a `tested.json` megvannak, és a telepítés tiszta mindkét eszközön.
7. **Key 61 preset- és CPU-kilógók**: a Key 61 és az offline preset-szintek közti hibák zárása, a maradék 147 preset meghallgatása (`T-150`) és egy több sávos Key 61 CPU/RAM-próba. Kész, ha mindhárom lezárult.
8. **Key 61 `audioMasterUpdateDisplay` akadások, elavult oldalak és a `37 > 32` build-hibakimenet**: a többmásodperces host-fagyások csökkentése (`7.4–11.2 s`), a 32 és 37 fülös kezelés eldöntése (`scripts/build-mpc.sh`), a `Mod` `suspendNative` és az LFO/Filter csomópontok csökkentésének befejezése. Kész, ha a Key 61 fülváltásai nem lassúak és nem villantanak rossz fület.
9. **Az újratervezett éles képernyők egyben ellenőrzése és a maradék skinhibák javítása**: nézd meg a `FX`, `Env 1–6`, `Filter 1/2`, `Master/Voice`, `Mixer` sztereó mérők, `Macros`, `Mod` és `Play` 2. fázis képernyőket mindkét eszközön; tisztítsd a `LFO SMOOTH` feliratot és a `Macros` felső tartalmát. Kész, ha mindegyik tiszta mindkét eszközön.
10. **Képernyőképek**: frissítsd a `docs/screens/*.jpg` képeket az XL-ről. Kész, ha a képek az aktuális kinézetet mutatják.

## Eszközön megnézendők (az owner végigjárja; a megjegyzés a tétel alá kerül)

- [ ] T-325 Eszközön megnézni: a Mixer faderei a felső és az alsó megállásnál a skála legfelső, illetve legalsó jelén állnak (Key 61 és XL; a skála a `fader.thumb_travel` szabályból jön).
### Listák (minden képernyő)

- [ ] T-200 Eszközön megnézni (az oldalon belüli listapanel): az XL-en a Voice STEP lista nyolc sorral nyílik és a sor kiválasztása lépést vált; minden lista levélsora lezárja a listát, a panel melletti koppintás és a fülváltás is; a cím és a lapozósor a fül határain belül látszik (Key 61 és XL).
  - megjegyzés: 

### Play

- [ ] T-058 Key 61 + XL: a Playen forgasd a fizikai Q-Link 4-et (kompakt LFO RETRIG); kész, ha az érték végigmegy a hat módon mindkét eszközön.
  - megjegyzés: 
- [ ] T-158 Key 61 + XL: Play SMOOTH: válts LFO-t és hívj elő presetet; kész, ha a kapcsoló, az idő-tárcsa és az érték követi mindkettőt.
  - megjegyzés: 
- [ ] T-159 Key 61 (XL jóváhagyással): ujjal próbáld ki a Playt: Osc Select, ROUTE, a 40/56 px érintési felületek, HZ|BPM|KEY, SMOOTH, SOURCE csonkolás, Q-keret/jelölő; kész, ha minden vezérlő az első érintésre reagál, és semmi más nem mozdul.
  - megjegyzés: 
- [ ] T-163 Key 61 + XL: Play ENV és LFO/RND választók: forgasd a Q10-et (HZ/BPM/KEY), cserélj presetet nyitott listával, lépj egy OFF modulra; kész, ha mind működik, és nincs véletlen írás.
  - megjegyzés: 
- [ ] T-164 Key 61 + XL: forgasd a Play Q9-et, és fotózd le; kész, ha nincs odatévedt host-jelvény vagy keretátfedés.
  - megjegyzés: 

### Osc

- [ ] T-017 Key 61 + XL: forgasd a Q2 SOURCE-ot Sample, Granular, Spectral és Multisample típuson; kész, ha a fájlokon lépked (Wavetable és Sub változatlan marad).
  - megjegyzés: 
- [ ] T-317 Eszközön megnézni: a Mod SELECT TARGET (és minden ADD TARGET) lista csoportjai között minden oszcillátor egyszer szerepel, Osc A..D néven (Key 61 és XL).
- [ ] T-026 Key 61: állíts egy oszcillátort fájl nélküli Sample forrástípusra, és nézd meg a LOAD SAMPLE / LOAD INSTRUMENT szöveget (22), a granuláris középre igazítást és a négyzetes panelt; kész, ha tiszta.
  - megjegyzés: 
- [ ] T-134 Key 61 + XL: állíts egy oszcillátort fájl nélküli Sample forrástípusra és koppints a LOAD-ra; kész, ha a választó megnyílik, a betöltött fájl látszik a kijelzőn, és a mégse nem ír semmit.
  - megjegyzés: 
- [ ] T-128 [DEVICE] XL (később Key 61): hallgasd meg és vizsgáld meg azokat a gyári wavetable-öket, amelyeket a wavetable-lab ugrálónak pontozott; kész, ha mindegyik javítottnak, újrapontozottnak vagy a jelentésben felsoroltnak minősül.
  - megjegyzés: 

### Filter

- [ ] T-144 XL: PZ SVF szerkesztő: F2, pont törlése, APPLY, projekt újratöltés, OFF bezárás és PZ SVF -> BACK -> MODEL (egyszer üres listát nyitott; olvasd a fejlesztői naplót); kész, ha mind működik, és a MODEL listázza a sorait.
  - megjegyzés: 
- [ ] T-145 Key 61 + XL: a Filter fül kézzel: F1|F2|NOTE|VELO, Formant/Comb, OUT, Q-Linkek, projekt újratöltés, görbeszerkesztés füllel, LEGATO+GLIDE, TARGETS -> ADD TARGET, élő x jelölő; kész, ha mind helyesen viselkedik, és semmi nem mozdul véletlenül.
  - megjegyzés: 
- [ ] T-335 Key 61, Filter 1: a BLEND megérintésekor nincs Q-keret, mert az OUT csoport (BLEND, ROUTING, MODEL, STYLE) szándékosan keret nélküli (`shell-mpc/overlay/filter_ui.h` 1824. sor: a tagjai két helyen állnak), így nem látszik, hogy a BLEND is Q-Linkről megy; az OUT ráadásul elválik a többi csoporttól (kép: `.hw-local/mpc-perf/manual-test/k61-filter1-ems.png`). A tulajdonos szavaival: "lehet az kéne hogy q8 a blend és bekeretezzük". A tulajdonos jóváhagyta: a BLEND a TRACK csoport negyedik helyére (Q8) kerül, a kereten belülre; a Comb modell COMB tekerőjének helyét a kódból kell kiolvasni (ha a VAR ott nem használt, a harmadik hely). Kész, ha a Key 61-en minden Q-Linkre kötött tekerő megérintve keretet kap, és a BLEND a tulajdonos által elfogadott Q-helyen van.

### Env / LFO

- [ ] T-139 XL: LFO Editor: nézd meg a megtisztított szerkesztőt, a TARGETS-et és a Q-Linket, és hallgasd együtt a CYCLE/LOOP LINK-et; kész, ha nincs átfedés vagy átszivárgás, és a kapcsolatok hallhatók.
  - megjegyzés: 
- [ ] T-140 Key 61 + XL: LFO fül: a Q-Linkek követik a kijelölést, Play szinkron, állapot projekt újratöltés után, az EDIT csak DRAWN esetén aktív; kész, ha mind a négy igaz.
  - megjegyzés: 

### Mod / Macros

- [ ] T-154 Key 61 + XL: forgasd a fizikai Q-Linkeket a Macros 1-4 és 5-8 bankján; kész, ha minden bank a saját négy makróját vezérli.
  - megjegyzés: 
- [ ] T-156 XL: hosszú nyomás a TARGETS-en egy vezérlőn: 6+ soros lapozás, ADD, X, Q-Link; kész, ha mind működik, és nincs elavult írás.
  - megjegyzés: 
- [ ] T-052 Key 61: játssz hangokat egy Mod slottal, nézd az élő moduláció pontjait, és mérd meg a 7 többlet jelentett kezelőt a `measurements.csv`-be; kész, ha a pontok mozognak, és a költség fel van jegyezve.
  - megjegyzés: 

### FX

- [ ] T-127 Eszközön megnézni: az FX panel fejlécében minden effektnév (a Hyper/Dimension is) teljesen látszik, és az első legördülő a cím után kezdődik (Key 61 és XL).
  - megjegyzés: 

### Master / Voice / presetek

- [ ] T-036 [DEVICE] Key 61 + XL: Voice kézzel: 6x8 rács húzása, ActiveText, Q-bank/fókusz, presetek, LFO/Noise-detune; kész, ha mind helyes (a STEP lista és a Percent/Rate lista a Key 61-en bevált).
  - megjegyzés: 
- [ ] T-148 Key 61 + XL: Master KEY mód: elnémított indulás és az élő/szekvenszer szétválás lejátszás közben; kész, ha mindkettő igaz a hardveren.
  - megjegyzés: 
- [ ] T-150 [Key 61: a Metal Gong Strike orgonára hasonlít, nem gongra (a tulajdonos füle); a hangszínt át kell építeni vagy a nevet a hanghoz igazítani.] Hallgasd végig a maradék 147 gyári presetet a hardveren (14 már jóváhagyva), sürgősség szerint: (1) három oktávjavítás: Punchy Pluck Bass (két oktávval lejjebb), Cosmic Teleport (most kicsit túl mély: füllel döntsd el az oktávot), Sub Drop Boom (egy oktávval mélyebbre); (2) szintjegyzetek: Dirty Distortion Bass +2 dB, EMS Squelch Bass +2 dB, és az újraszintezett Gritty Square Bass, Harmonic Sine Bass, Scream Filter Bass, Solid Sub, Sub Duo Octave, Sync Growl Bass, Alien Communication, Sonar Ping; (3) a Fast Arp Bass valódi arpeggióként újraépítve (egy hang tartva, a host lejátszása fut); (4) a 24 második körös preset és a többi, még nem hallott preset, a legnagyobb szintváltozással kezdve; kész, ha minden presetnél van "jó" vagy javítás az eszközön.
  - megjegyzés: 
- [ ] T-337 A host felső PRESET listája a 184 presetet csoportfejléc nélkül, egyben mutatja (a sorrend csoportonkénti, de a csoport neve nem látszik; a pluginnak nincs saját presetlistája). A tulajdonos szavaival: "A presetek itt ömlesztve vannak, nem groupolva!" Kész, ha a presetek csoportonként böngészhetők az eszközön, olyan megoldással, amelynek a forrása meg van nevezve (SDK / gyári pluginok / Open MPC).

### Host, gombok, Q-Linkek, szövegbevitel

- [ ] T-030 [DEVICE] XL: bekapcsolt fejlesztői naplóval tegyél le görbepontot ujjal és nyomj UNDO-t, majd PZ SVF -> BACK -> MODEL, és olvasd a `/tmp/synthyboy-dev.log`-ot; kész, ha a görbe UNDO/REDO működik, és a nyitott LFO / görbeszerkesztő újratölti a modelljét a Parameter 4082 után, különben javítani kell (a tartalom-undo változás arm32/aarch64 fordítása és `accept.sh`-ja pusholás előtt még hátravan).
  - megjegyzés: 
- [ ] T-173 Key 61 + XL: natív billentyűzet: MACROS átnevezés, rétegek, kívüli érintés elnyelése, 40 karakteres farok; kész, ha mind helyes, utána frissítsd az mpc-expertet.
  - megjegyzés: 
- [ ] T-178 XL: ments projektet OFF modulokkal, és töltsd újra; kész, ha szürke a kép, megáll az animáció, nincs írás Q-Link vagy érintés alatt, a chunk bájtra azonos, és nincs piszkos csillag.
  - megjegyzés: 
- [ ] T-179 XL: futtasd a két példányos Macros -> Osc -> Play átmenetet; kész, ha 0 elavult képkocka van.
  - megjegyzés: 
- [ ] T-184 XL: forgasd meg mind a 16 Q-Link gombot; kész, ha az OLED nevek, a célok és az LFO SMOOTH Q4/Q5 helyesek, és nincsenek odatévedt számok.
  - megjegyzés: 
- [ ] T-188 Key 61 + XL: forgasd a fizikai VOLUME Q-Linket; kész, ha a master hangerőt ugrás nélkül mozgatja.
  - megjegyzés: 
- [ ] T-192 Key 61: futtass 2-4 SynthyBoy sávot együtt; kész, ha nincs Spectral indítási tüske, a 4. sáv belefér a RAM-ba, és a pluginlista görgetése nem omlik össze.
  - megjegyzés: 
- [ ] T-189 XL: nyiss meg és tölts be megosztott .xpl csempéből; XL + Key 61: USB-egér hotspot, z-sorrend, kattintás és görgetés; kész, ha mind működik.
  - megjegyzés: 
- [ ] T-190 XL padek (Full Level be és ki) és Key 61 MIDI 72..98 billentyű és pad: üss meg több erősséggel; kész, ha a mért velocityk a `measurements.csv`-ben vannak.
  - megjegyzés: 
- [ ] T-168 Key 61: ellenőrizd a Voice fejléc fókuszláncát ujjal és adatkerékkel, és jegyezd fel a fül y 24 -> 1 fejlécmozgását a `skin-host-behaviour.md`-ben; kész, ha a fókusz működik, és a tény le van írva (a Tuning gombszövegek bevált).
  - megjegyzés: 
- [ ] T-078 Key 61: ujjal próbáld ki az érintés elnyelését a 104 nem fejléc definíción (macroCard, oscNativeTune, ...); kész, ha egyik sem nyeli el az alatta lévő vezérlőnek szánt érintést, majd általánosítsd a HEADER_FORMS ellenőrzést vagy írd le a kivételt a `docs/dsp-knowledge/`-ban.
  - megjegyzés: 
- [ ] T-194 Készítsd el a kiadás hősképernyőképeit a Key 61-en és az XL-en, és válaszd ki őket; kész, ha a kiválasztott fájlok be vannak commitolva.
  - megjegyzés: 
- [ ] T-301 [DEVICE] Key 61: tarts egy hangot, és válts hideg 256 képkockás wavetable-ű presetre; kész, ha a régi hang tisztán szól a cseréig, az új pedig egyszerre jelenik meg (effSetProgram néhány ms, az építés 300..1200 ms a fejlesztői naplóban).
  - megjegyzés: 

### Fülre: motorváltozások

- [ ] T-213 [EAR] XL (tier high): hallgasd a torzított oszcillátorokat (Dist / Sync warpok, tartott hangok és akkordok) a kétlépcsős 4x decimátorral az előző buildhez képest; 1,6 mintával később szólnak; kész, ha az owner elfogadja, vagy a változás vissza van csinálva.
  - megjegyzés: 
- [ ] T-214 [EAR] XL (tier high): hallgasd a 15 Dist / Quantize warpot 2,0-ás sávkorláttal (átlagosan kevesebb aliasing, az egyes Quantize, Linear Fold, Sine Fold, Sine Shaper hangokon legfeljebb +6,2 dB); kész, ha az owner elfogadja, vagy a változás vissza van csinálva.
  - megjegyzés: 
- [ ] T-319 [EAR] Fülre: hallgasd a Flip / Mirror / Pulse warpot a 2,0-ás sávkorláttal (4x, tier medium / high / XL; kevesebb alias, a Sync / Sync Var marad 3,2-n); kész, ha az owner elfogadja, vagy a változás vissza van csinálva (`warpReadsAt2` a `warp.h`-ban).
  - megjegyzés: 
- [ ] T-215 [EAR] Key 61: hallgasd a 38, tier low-ra újraszintezett presetet bekapcsolt effektekkel (Cosmic Drift Lead, Infinite Horizon, Hyper Dimension Pad, Metal Gong Strike, Glass Organ Tones, Bode Shifter Drone, EMS Squelch Bass); kész, ha egyik sem ugrik ki, az ugrást név és irány szerint jegyezd fel.
  - megjegyzés: 
- [ ] T-216 [EAR] XL (a Key 61-en rendben: EMS Squelch Bass, cutoff ujjal és Q-Linkkel): játssz gyors felfelé menő szűrőburkolókat, és söpörd a cutoff gombot; kész, ha nincs zipzár és nincs lassú csúszás, vagy nevezd meg a presetet.
  - megjegyzés: 
- [ ] T-217 [EAR] XL (a Key 61-en rendben: Infinite Horizon lecsengése és Metal Gong Strike első hangja 20 s csend után): játssz hosszú reverb / delay lecsengést és egy első hangot 20 s csend után; kész, ha egy lecsengés sincs levágva, és az effektek az első hangnál már be vannak kapcsolva, vagy nevezd meg a presetet.
  - megjegyzés: 

## Eszközmérések (eszköz és mérőeszköz kell; nem szemrevételezés)

- [ ] T-130 Key 61, 256 képkockás wavetable: a kattanásmentes élő tábla-váltás ellenőrzése hallgatással; kész, ha tábla-váltáskor nincs kattanás.
- [ ] T-136 Key 61: hallgasd össze a 16 hangos Spectral akkord lecsengő hangjait `900` és `1700 us` indítási kerettel (`docs/dsp-knowledge/spectral-start.md`), és jegyezd fel a választott értéket; kész, ha az érték le van írva.
- [ ] T-191 Rögzítsd a Key 61 0 dBFS feletti (`+7,11 dB`) loopback hangját, hogy eldőljön, hardveres konverterklippelés vagy OS-limiter okozza, és dokumentáld; kész, ha az ok le van írva.
- [ ] T-198 Mérd Key 61-en az `effSetProgram` hívás saját idejét sorozatos preset-betöltésnél; a plugin a régi hangot 8 ms alatt kivezeti és utána vált (`kPresetFadeSeconds`), csak a host hívási késleltetése nyitott. Kész, ha a szám a `docs/measurements/measurements.csv`-ben van.
- [ ] T-042 A presetek hangcsúcsra vannak szintezve (−10 dBFS, `scripts/level-presets.py --check`), a hangosságuk (a `synthyboy_level_probe` `note_v127.mom` értéke, Key 61) viszont −29.7 .. −8.5 LUFS között szór (medián −17.6): a tulajdonosnak a fülével kell eldöntenie, kell-e hangossági cél (LUFS) a csúcsszabály mellé.

## Kód, dokumentáció, döntések (eszköz nélkül)

- [ ] T-329 A skinben 63 `NonZero/` handle van (pl. `skin/TUI.json` 22867. sor, `defs_osc.json`), pedig a saját szabályunk és az Open MPC `SDK-PORTING.md` szerint a `NonZero` semmit nem rejt el; kész, ha mind `IndexedEnabling/1/2/` alakra van írva, vagy ki van mutatva, hogy nem láthatóságra szolgál.
- [ ] T-330 A `defs_common.json` `NumericOverlay` típusa (LFO alakszerkesztő törtérték-bevitele) nincs igazolva; az Open MPC `NOTES.md` "KnobOverlay" része szerint a `knob overlay` a működő érték-overlay (dupla koppintás, `Show Overlay`), nálunk 0 találat; kész, ha az értékbevitel az Open MPC leírása szerint van megírva.
- [ ] T-331 Filmcsík-méret: az Open MPC `NOTES.md` ("Knob filmstrips over 16384 px") szerint a 16384 px-nél hosszabb csík elcsúszik; a skin validátorban nincs rá szabály; kész, ha a `validate_synthyboy_skin.py` elutasítja a hosszabb csíkot.
- [ ] T-332 `mpc-screen.py open` közvetlenül telepítés vagy host-újraindítás után egyszer elbukik ("neither a plugin page, the project selector nor the host's main screen"), mert a host még tölt; kész, ha az `open` megvárja a projektválasztót (időkorláttal), és elsőre sikerül.
- [ ] T-333 `docs/ui-components/screens/fx.md`: a lánccsempék node-számai még PLAN célként (UNSURE) szerepelnek; kész, ha a tényleges számok állnak ott a skinből kiolvasva.
- [ ] T-334 A panel konténer listanyitói Enterre a `ListOpen` Button fogantyúján `Toggle Switch`-et írnak (`components/style.py` `list_open_actions (button=...)`, a skinbe generálva); eszközön nem látott, és nem tudjuk, hogy a `ResetOnGestureEnd/Parameter <slot>` leképezésen át a `Toggle Switch` újra élesít-e (a nyitó írás > 0.5 nyitási kérés, soha nem tárolt). Kész, ha a Key 61-en és az XL-en a fókuszált listanyitó Enterre megnyílik és a következő Enter újra nyit; ha nem, a plugin oldali újraélesítés kell (`shell-mpc/choice_list_slots.h`).
- [ ] T-336 Popup konténer (`list.container` = `popup`, `scripts/build-xl.sh -- --list-container popup`) eszközön nem látott a panel-merge óta: a Key 61-en és az XL-en ellenőrizni kell, hogy a lista megnyílik (tap és Enter), a levélsor a host popupot bezárja (injektált koppintás, `shell-mpc/host_popup_close.h`), a lapjelölők visszatérnek, és a 3 lépéses kapu neve `Select`. Kész, ha mindkét eszközön látott és `docs/dsp-knowledge/skin-host-behaviour.md` "Host list" szakasza a mért tényeket tartalmazza.
- [ ] T-327 Rajzolt elemek natív kiváltása (agent recommendation, felmérés forrásból, eszközön nem próbálva; SDK `ui-reference.md`, Open MPC `SDK-PORTING.md`): az Osc 2D/STACK rádiócsoport, a Master glide görbe és az FX CPU-jelzők kész (eszközön nem ellenőrizve). Hátra: 1 kiváltható (Voice lépéspontok 8 jelzőlámpával), 3 részben (burkológörbe és Multisample ENVELOPE natív `Envelope` DAHDSR-rel: elvész a futó pont, vonalzó, szellemgörbe, zoom; Osc REGION vonalak Sliderrel), 3-at egy eszközpróba dönt el (`XYPad` a formáns padhoz és a hangjelölőkhöz, `HaloDisplay` a Play modulációs ívhez, `qlinkBoundsData` a Q-keretekhez), 8 nem (hullámkép, LFO alak és szerkesztő, szűrőgörbe, PZ és NOTE/VELO görbeszerkesztő, FX kijelzők, makró-grafikon: a `Plotter` nem rajzol). Kész, ha az owner eldöntött, melyik próba induljon, és a Voice, a Mod oldal egy-egy elem kiváltásával rajzolt kép nélkül maradna.
- [ ] T-093 Kiadás utáni feladatok az owner jelére: katalóguslista a kiadási képpel és címkével, Open MPC PR, közösségi poszt (ellenőrzőlista C3–C8).
- [ ] T-019 Nyitott: az owner füle egy 4x warp presettel a kétlépcsős decimátor előtte/utána (a commit önállóan elhagyható), és az owner döntése, hogy a Math economy 4x alakja (`dot128`, 128 tap, csak a `low,warp=4x` bench lépésben) is a két lépcsőre költözik-e (ha igen, a `kDecimator4` / `dot128` törlődik); a pitch-ratio és az előtöltés törlése a T-218-ban; az XL A/B/A és az AArch64 tárgykód ellenőrzése kész (m-148, m-149).
- [ ] T-020 Nyitott: az owner füle egy Dist warp presetnél előtte/utána (`--no-aa 16` adja a régi olvasást); a polinomformák nem kerülnek be, az XL-en a könyvtár gyorsabb ([m-152](docs/measurements/README.md#m-152)).
- [ ] T-022 [EZKÖZÖN] Füllel ellenőrizni a gyors felfelé menő szűrőburkolókat (minden mozgó cutoffos render megváltozott minden tieren) és az XL szintkeverését (költsége [m-155](docs/measurements/README.md#m-155)); a simító sorozat eszközköltségére nincs kapcsoló, amivel szemben mérhető volna. Kész, ha meghallgatva van.
- [ ] T-047 Alvó rack jelzés: a motoroldal kész (`LiveValues::fxAsleep`), az üresjárati CPU mérve ([m-156](docs/measurements/README.md#m-156)). Nyitott, eszköz kell: az FX lánc csatlakozói szürkék, amíg a mutatott rack alszik (`components/native/fx_chain_tile/fx_chain_tile.py`, a megjelenítő szál által az `fxAsleep`-ből közzétett 0/1 natív kezelő, a szürke `Image` az `IndexedEnabling/1/2/`-vel kapuzva a `skin/defs_fx.json`-ban); ellenőrizd XL-en és Key 61-en, hogy a váltás nem villan. Kész, ha a szürkülés működik.
- [ ] T-076 Adatkerék nyitott listapanelen: a Key 61-en a kerék nem éri el a sorokat (forgatás nincs hatással, a megnyomása a host TRACK SETTINGS-ét nyitja; `m-167`); az XL nincs mérve; forrásból (SDK `ui-reference.md` 5, 6.1; Open MPC `NOTES.md` "Input probe", `SDK-PORTING.md` 15) a kerék a hardverfókuszos komponensre hat, de nincs forrás arról, hogyan vesz át fókuszt egy sor, amikor a nyitó megtartja azt. Következő lépés: T-334 után az m-167 forgatás+nyomás mérés ismétlése mindkét eszközön, hogy a nyitó megtartja-e a fókuszt. Kész, ha mindkét eszközön ismert, hogyan lép a kerék a panel soraiban (vagy el van döntve, hogy nem lép). A popup konténerben a kerék a host popupban halott (Key 61, `skin-host-behaviour.md`).
- [ ] T-086 [OWNER] Döntés és hozzászólás Andy vlogkommentjének tényhelyesbítéseiről.
- [ ] T-087 Az 1.0 utáni teendők (`param lock`, `MIDI learn`, nagy felbontású wavetable, RR hangprioritás, burkolónkénti kezdőpont, wavetable-zajra): a kiadás után válogasd szét; kész, ha mindegyikből tétel vagy törlés lett.
- [ ] T-221 Key 61: a host Q-Link áttekintő nézete preset-váltás után az új Q értékekkel és nevekkel (a host újraolvasása után, plugin-frissítés nélkül) rögzítendő, az eredmény `measurements.csv` sor.
- [ ] T-312 [OWNER] A host listán nem szereplő motorparaméterek elvesztették a host-automatizálást: 2446 motorkulcs (`mod01..64`, `fxi*`, `osc*`, `lfo`, `env`, effektmodulok); a Play proxyk és a Q proxyk a host útja a fontosakhoz. Kész, ha az owner egy Key 61 munkamenet után megerősíti, hogy nem hiányzik szükséges automatizálási sáv, vagy megnevezi a `shell-mpc/host_list.inc`-hez fűzendő kulcsokat.

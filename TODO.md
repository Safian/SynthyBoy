# SynthyBoy — nyitott teendők

Szabály: a kész tétel törlődik (a történet a commit-üzenetekben van). Egy tétel egy sor: mi a hiba vagy a teendő, hol, és mikor kész. Minden tétel kap egy `T-NNN` számot; a számok állandók, törölt szám nem kerül újra kiosztásra. `[OWNER]` = a tulajdonos döntése kell, mielőtt valaki nekiáll. `[DEVICE]` = csak az eszközön (Key 61 / XL) ellenőrizhető. `[EAR]` = füllel kell megítélni. Az eszközön megnézendő tételek egy szakaszban állnak, képernyőnként; mindegyik alatt egy `megjegyzés:` sor van, oda írja az owner, mi történt a teszten (a megjegyzésből lesz javítás vagy törlés).

## Kiadás-kritikus (első 10)

1. **A `shell-mpc/accept.sh` legyen zöld minden kiadásjelölt előtt**: végigfut hiba nélkül (`ACCEPT OK`), a `stub_host`, a TSan, az ASan, a `views_host`, a `mixer_binding_host` és a paraméterellenőrzések is.
2. **Hátralévő `armv7` (Key 61) futásellenőrzések**: az újratervezett `Osc` képernyő utómunkái (`T-026`) és a `PRESET` dupla koppintás lefagyásának ellenőrzése. Kész, ha mindkettő tiszta a Key 61-en.
3. **Egy közös checkoutban véletlenül bekerült commitok és az XL betöltési SEGV kérdése**: az owner döntse el, marad-e vagy visszacsinálódik a `program_list.h` / `state.cpp` változás (`335abd47b`, `37d41f579`), erősítse meg, hogy az XL `effSetChunk` SEGV megszűnt, és hogy a `mixerDestination56LabelStyle` (`e8a6d1219`) fagyás nélkül betölt a Key 61-en és az XL-en.
4. **A rálátó görbék hiányoznak, amikor a plane nem látszik (készenlét, a host képnézői)**: a `T-125` csak az ébredést igazolta (`m-093`, `m-095`); készenlétben a plane ki van kapcsolva, ezért a görbék eltűnnek. A javítás a `T-302`. Kész, ha készenlétben is látszanak a görbék.
5. **List UI v2 és a host-popup ellenőrzése minden képernyőn**: hátravan a 0. elem kiválasztása, a címek és a görgetőkerék (`T-076`, `T-200`, `T-206`). Kész, ha mindhárom működik az eszközökön.
6. **Hivatalos kiadásjelölt zipek (`armv7` + `aarch64`), SHA-256 összegek, tiszta zip-telepítés**: a legutóbbi UI- és skinjavításokkal kell újraépíteni a `--release` zipeket; hátravan a host-UI hibajelzés arra az esetre, ha az overlay nem indul. Kész, ha a zipek újraépültek, az összegek és a `tested.json` megvannak, és a telepítés tiszta mindkét eszközön.
7. **Key 61 preset- és CPU-kilógók**: a Key 61 és az offline preset-szintek közti hibák zárása, a maradék 147 preset meghallgatása (`T-150`) és egy több sávos Key 61 CPU/RAM-próba. Kész, ha mindhárom lezárult.
8. **Key 61 `audioMasterUpdateDisplay` akadások, elavult oldalak és a `37 > 32` build-hibakimenet**: a többmásodperces host-fagyások csökkentése (`7.4–11.2 s`), a 32 és 37 fülös kezelés eldöntése (`scripts/build-mpc.sh`), a `Mod` `suspendNative` és az LFO/Filter csomópontok csökkentésének befejezése. Kész, ha a Key 61 fülváltásai nem lassúak és nem villantanak rossz fület.
9. **Az újratervezett éles képernyők egyben ellenőrzése és a maradék skinhibák javítása**: nézd meg a `FX`, `Env 1–6`, `Filter 1/2`, `Master/Voice`, `Mixer` sztereó mérők, `Macros`, `Mod` és `Play` 2. fázis képernyőket mindkét eszközön; tisztítsd a `LFO SMOOTH` feliratot és a `Macros` felső tartalmát. Kész, ha mindegyik tiszta mindkét eszközön.
10. **Nyilvános dokumentáció, jogi és névhigiénia, képernyőképek**: fejezd be a `T-092`-t (tiszta nyilvános repó-export, `main` ágvédelem); frissítsd a `docs/screens/*.jpg` képeket az XL-ről. Kész, ha az export és a védelem megvan, és a képek az aktuális kinézetet mutatják.

## Eszközön megnézendők (az owner végigjárja; a megjegyzés a tétel alá kerül)

### Listák (minden képernyő)

- [ ] T-206 [DEVICE] XL: az egy-popupos skinnel nyisd meg a Mod SELECT SOURCE, a Filter 1 MODEL és a Play OSCILLATOR listát; kész, ha mind SELECT című fiókot nyit kitöltött sorokkal, és választásra bezár (a Key 61-en már bevált).
  - megjegyzés: 
- [ ] T-200 Key 61 + XL: nyitott listán forgasd az adatkereket, nyomj Entert, és válaszd ki egyszer az első sort; XL-en nyisd meg az LFO, RND, FX, Mixer, Master, Tuning és Voice listát is; kész, ha mind működik kitöltött sorokkal (a Key 61 listái bevált).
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
- [ ] T-025 Nézd meg az LFO D listát az eszközön (a SELECT TARGET 2. oldala a Key 61-en bevált); kész, ha sorokkal nyílik.
  - megjegyzés: 
- [ ] T-317 A Mod SELECT TARGET csoportnevek következetlenek a Key 61-en: az 1. oldal "Osc 1, Osc 2, Osc 3"-at, a 3. oldal "Oscillator 1..3"-at és "Osc 4"-et listáz, miközben az oldalak neve Osc A..D (képek: `.hw-local/mpc-perf/device-pass-2026-12-05/T-200-mod-target.png` és `T-025-target-page3.png`); kész, ha minden oszcillátornak egy neve van, ugyanaz, mint az oldalfüleké, és nincs ismétlődő csoport.
- [ ] T-026 Key 61: ellenőrizd a LOAD SAMPLE / LOAD INSTRUMENT szöveget (22), a granuláris középre igazítást és a négyzetes panel kinézetét olyan oszcillátoron, amelynek van forrástípusa, de nincs fájlja; kész, ha tiszta (a kompakt Sub és letiltott vezérlői bevált).
  - megjegyzés: 
- [ ] T-134 Key 61 + XL: koppints a LOAD-ra egy üres oszcillátoron; kész, ha a választó megnyílik, a betöltött fájl látszik a kijelzőn, és a mégse nem ír semmit.
  - megjegyzés: 
- [ ] T-128 [DEVICE] XL (később Key 61): hallgasd meg és vizsgáld meg azokat a gyári wavetable-öket, amelyeket a wavetable-lab ugrálónak pontozott; kész, ha mindegyik javítottnak, újrapontozottnak vagy a jelentésben felsoroltnak minősül.
  - megjegyzés: 
- [ ] T-132 Key 61 + XL: váltogass többször Osc B és Osc C között; kész, ha a lábléc mindig OSC C-t mutat, amint az oldal megjelenik (a Key 61 egy váltásra OSC C-t mutat).
  - megjegyzés: 

### Filter

- [ ] T-144 XL: PZ SVF szerkesztő: F2, pont törlése, APPLY, projekt újratöltés, OFF bezárás és PZ SVF -> BACK -> MODEL (egyszer üres listát nyitott; olvasd a fejlesztői naplót); kész, ha mind működik, és a MODEL listázza a sorait.
  - megjegyzés: 
- [ ] T-145 Key 61 + XL: a Filter fül kézzel: F1|F2|NOTE|VELO, Formant/Comb, OUT, Q-Linkek, projekt újratöltés, görbeszerkesztés füllel, LEGATO+GLIDE, TARGETS -> ADD TARGET, élő x jelölő; kész, ha mind helyesen viselkedik, és semmi nem mozdul véletlenül.
  - megjegyzés: 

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

- [ ] T-127 Az FX Hyper/Dimension fejlécben a címet az első legördülő levágja "Hyper/Dimens"-re (kép: `.hw-local/mpc-perf/device-pass-2026-12-05/T-127-hyperdim.png`); kész, ha a teljes cím látszik vagy a legördülő jobbra tolódik, a Key 61-en ellenőrizve (a Flanger, Phaser, Reverb, Utility, Bode és Convolve kijelzők tiszták).
  - megjegyzés: 

### Master / Voice / presetek

- [ ] T-036 [DEVICE] Key 61 + XL: Voice kézzel: 6x8 rács húzása, ActiveText, Q-bank/fókusz, presetek, LFO/Noise-detune; kész, ha mind helyes (a STEP lista és a Percent/Rate lista a Key 61-en bevált).
  - megjegyzés: 
- [ ] T-148 Key 61 + XL: Master KEY mód: elnémított indulás és az élő/szekvenszer szétválás lejátszás közben; kész, ha mindkettő igaz a hardveren.
  - megjegyzés: 
- [ ] T-150 Hallgasd végig a maradék 147 gyári presetet a hardveren (14 már jóváhagyva), sürgősség szerint: (1) három oktávjavítás: Punchy Pluck Bass (két oktávval lejjebb), Cosmic Teleport (most kicsit túl mély: füllel döntsd el az oktávot), Sub Drop Boom (egy oktávval mélyebbre); (2) szintjegyzetek: Dirty Distortion Bass +2 dB, EMS Squelch Bass +2 dB, és az újraszintezett Gritty Square Bass, Harmonic Sine Bass, Scream Filter Bass, Solid Sub, Sub Duo Octave, Sync Growl Bass, Alien Communication, Sonar Ping; (3) a Fast Arp Bass valódi arpeggióként újraépítve (egy hang tartva, a host lejátszása fut); (4) a 24 második körös preset és a többi, még nem hallott preset, a legnagyobb szintváltozással kezdve; kész, ha minden presetnél van "jó" vagy javítás az eszközön.
  - megjegyzés: 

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

### Fülre: a 2026-12-04-i motorváltozások

- [ ] T-213 [EAR] XL (tier high): hallgasd a torzított oszcillátorokat (Dist / Sync warpok, tartott hangok és akkordok) a kétlépcsős 4x decimátorral az előző buildhez képest; 1,6 mintával később szólnak; kész, ha az owner elfogadja, vagy a változás vissza van csinálva.
  - megjegyzés: 
- [ ] T-214 [EAR] XL (tier high): hallgasd a 15 Dist / Quantize warpot 2,0-ás sávkorláttal (átlagosan kevesebb aliasing, az egyes Quantize, Linear Fold, Sine Fold, Sine Shaper hangokon legfeljebb +6,2 dB); kész, ha az owner elfogadja, vagy a változás vissza van csinálva (Sync / Flip / Mirror / Pulse: T-212).
  - megjegyzés: 
- [ ] T-215 [EAR] Key 61: hallgasd a 38, tier low-ra újraszintezett presetet bekapcsolt effektekkel (Cosmic Drift Lead, Infinite Horizon, Hyper Dimension Pad, Metal Gong Strike, Glass Organ Tones, Bode Shifter Drone, EMS Squelch Bass); kész, ha egyik sem ugrik ki, az ugrást név és irány szerint jegyezd fel.
  - megjegyzés: 
- [ ] T-216 [EAR] Key 61 + XL: játssz gyors felfelé menő szűrőburkolókat, és söpörd a cutoff gombot; kész, ha nincs zipzár és nincs lassú csúszás, vagy nevezd meg a presetet.
  - megjegyzés: 
- [ ] T-217 [EAR] Key 61 + XL: játssz hosszú reverb / delay lecsengést és egy első hangot 20 s csend után; kész, ha egy lecsengés sincs levágva, és az effektek az első hangnál már be vannak kapcsolva, vagy nevezd meg a presetet.
  - megjegyzés: 

## Eszközmérések (eszköz és mérőeszköz kell; nem szemrevételezés)

- [ ] T-218 A 2026-12-04-i motorcsomagok eszközköltsége (Key 61 és XL, A/B/A `tier_bench`): T-019 (decimátor-futások, kétlépcsős decimátor, Spectral prefetch `SpectralVoice::setPrefetch`, hangmagasság-arányok `WtOsc::setPitchRatios`), T-020 (a libm időjelentés az XL-en), T-021 (megosztott decimálás), T-022 (simító sorozat, szintkeverés), T-047 (üresjárati CPU alvó racknél), T-051 (mod-érték memo, Spectral külső spektrumok). Kész, ha tételenként van egy `measurements.csv` sor, és a semmit sem nyerő kapcsolók ki vannak törölve.
- [ ] T-219 [m-129] A Key 61-en a fejlesztői naplós `develop-dadcbca8-armv7` build fut: telepíts release buildet a developból, ha az owner vissza akarja vinni az eszközt release csomagra. A preset-név késés mérőeszköze: `.hw-local/mpc-tools/preset-name-latency/measure.sh [--install PACKAGE_DIR]`, élőben futtatva. Kész, ha a Key 61-en release build van.
- [ ] T-126 Key 61 FX CPU-keret újramérése: a hátralévő rész a `kCompressor` limiter utáni szakasza (`fx_budget.cpp`) és a szintetikus V1–V3 halmok a 35%-os kerettel szemben (`docs/dsp-knowledge/fx-budget.md`); kész, ha mindkettő mért és `measurements.csv` sorban van.
- [ ] T-129 Mérd meg az `int16` és a `float` wavetable hang CPU-ját A/B-ben az XL-en (és a Key 61-en), és jegyezd fel a különbséget a `docs/dsp-knowledge/`-ban; kész, ha a szám egy `measurements.csv` sorra hivatkozik.
- [ ] T-130 Key 61 256 képkockás wavetable RAM/teljesítmény: mérd (1) az `int16` hangonkénti A/B/A CPU-t, (2) a hideg építés és a `.sbwt` gyorsítótár betöltési idejét (és válaszd ki a `cacheMaxBytes`-t), (3) a host RSS-t megosztott és 3x 256 képkockás táblákkal, (4) a kattanásmentes élő tábla-váltást füllel; kész, ha mind a négy mért és feljegyzett.
- [ ] T-136 Key 61: hallgasd össze a 16 hangos Spectral akkord lecsengő hangjait `900` és `1700 us` indítási kerettel (`docs/dsp-knowledge/spectral-start.md`), és jegyezd fel a választott értéket; kész, ha az érték le van írva.
- [ ] T-152 Mérd meg az Output stage egyszeri olvasású erősítéscélját (`b8fb6a12`) a korábbi költséghez képest a Key 61-en; kész, ha van `measurements.csv` sor.
- [ ] T-055 Mérd meg az audio-rate mod-mátrix költségét a Key 61-en (`tier_bench`), utána valósítsd meg az audio-rate hangmagasság/cutoff modulációt az XL-en; kész, ha a mérés sorban van, és a moduláció működik.
- [ ] T-113 Próbáld ki a `numPrograms = 1` beállítást a Key 61-en (`shell-mpc/synthyboy_mpc.cpp`), hogy a host kétszintű csoportos `PRESET` listát épít-e az `.xpl` fájlnevekből (`docs/dsp-knowledge/skin-host-behaviour.md`); kész, ha az eredmény a `skin-host-behaviour.md`-ben van.
- [ ] T-169 Vizsgáld meg a Mouse Down kézbesítést csak átlátszó találati felületű (`native_button_hit.png`) definíciókon a Key 61-en, hogy a Header definíciók szerepenként egyre összeessenek (`skin-host-behaviour.md`); kész, ha az eredmény le van írva.
- [ ] T-172 Reprodukáld a SynthyBoy ~1 perc 50 másodperces betöltési idejét a Sounds `INSTRUMENTS` rácsból a Key 61-en (`skin-host-behaviour.md`), és jegyezd fel az okot vagy a korlátot; kész, ha az ok le van írva.
- [ ] T-181 Bontsd részekre az XL flip utáni overlay-késést (`53,1 ms`, cél `<= 40 ms`), és gyűjts Key 61 `guard-trace` késéseket; kész, ha a részek mérve vannak, és a cél teljesül vagy indokolt.
- [ ] T-182 Ellenőrizd a Key 61 `overlay-status.txt` `markers_read_*` mezőit a Track nézetben (a plugin nézeten fel van jegyezve; a Track nézethez kézzel kell kilépni a plugin szerkesztőből); kész, ha a Track nézet értéke is fel van jegyezve.
- [ ] T-183 Mérd meg, hogy a host Q-Link érintési popupja elhomályosítja-e az alatta lévő oldalt (`HID`/`MIDI` vagy owner-munkamenet); kész, ha az eredmény le van írva.
- [ ] T-302 Nyugvó kép a host elsődleges framebufferében: az overlay plane csak animáció közben van bekapcsolva; megálláskor az utolsó kép a host elsődleges bufferébe íródik, és a plane kikapcsol; egy őrszem újraírja, ha a host újrafest (popup, flip, készenléti halványítás, ott a host fényerejével elmosva). Hol: `shell-mpc/overlay/` (új `rest_bake.h`, `standby.h`, `page_detector.h`, `drm_linux.h`, `controller.h`). Kész, ha az XL-en és a Key 61-en nyugalomban a plane `fb=0`, és a görbék látszanak a panelen nyers elsődleges-plane képen és készenlét alatt is, a host popup eltakarja őket, a mozgás villanás nélkül visszahozza a plane-t; az eszközszámok a `measurements.csv`-ben vannak; és megmérve jelentve, hogy a webes nézegető mutatja-e őket. (running: t302-rest-bake)
- [ ] T-191 Rögzítsd a Key 61 0 dBFS feletti (`+7,11 dB`) loopback hangját, hogy eldőljön, hardveres konverterklippelés vagy OS-limiter okozza, és dokumentáld; kész, ha az ok le van írva.
- [ ] T-193 Mérd meg a `page_faults` számot a Key 61 `startbudget` futásokon, hogy eldőljön, kell-e `mlock`; kész, ha a döntés le van írva.
- [ ] T-198 Futtass Key 61-en sorozatos preset-betöltési hangfolytonosság és koppintás-első-hang késés ellenőrzést (a spinlock már ki van véve, `shell-mpc/event_inbox.h`); kész, ha az eredmények sorban vannak.
- [ ] T-040 Vizsgáld és javítsd a 6 preset-kilógót a Key 61 szintsöprésben (Dyno EP, Lo-Fi Rhodes, Utility Width, Vintage Tine, Vocaloid, Lorenz). A `Chorus::reset()` determinisztikus LFO-fázis tesztje megvan (`core/tests/test_own_fx.cpp`); nyitott: mérd újra legalább 5 felvétellel a Key 61-en az aktuális állapoton, és döntsd el az owner-rel (chorus fázis/szinkron vagy mérés). Kész, ha a hat preset szintje stabil.
- [ ] T-041 Oldd meg a felvételről felvételre ingadozó presetek problémáját (Lo-Fi Rhodes 5,2 dB, Spectral Vowel Freeze 3,2 stb.) a szintezőben vagy a motorban, miközben megmarad a korlátozatlan `-0,55 dBFS` akkordtartalék. Az offline ok megvan (szabadon futó Chorus LFO és a rlfo/Spectral/Granular hangonkénti véletlenszáma, `fx_effects.h`, `voice.cpp`); nyitott: mérd újra legalább 5 felvétellel a Key 61-en az aktuális állapoton, és döntsd el az owner-rel. Kész, ha az ingadozás a döntött határ alatt van.
- [ ] T-042 Azonosítsd és szüntesd meg az állandó Key 61 szintsodródást az offline táblához képest (`Vowel Table Lead +2,0`, `Frozen Aurora +1,7`, `Vocaloid Lead -2,5 dB`) `0,5 dB`-en belülre. Az offline rész kész (a Vocaloid Lead a host BPM-től függ a delay.sync miatt, a többinél lásd T-013 szintváltozásait); nyitott: Key 61 mérés rögzített 120 BPM-mel. Kész, ha mindhárom `0,5 dB`-en belül van.
- [ ] T-043 Azonosítsd, miért `4,25 dB` a `Pitch Drop 808` első v64 ütése, és miért `6,09 dB` a későbbiek betöltés után (`master.volume` ramp vagy első ütés inicializálás). Az offline rész kész (a Vocaloid Lead a host BPM-től függ a delay.sync miatt, a többinél lásd T-013 szintváltozásait); nyitott: Key 61 mérés rögzített 120 BPM-mel. Kész, ha az ok ismert, és a két érték egyezik.

## Kód, dokumentáció, döntések (eszköz nélkül)

- [ ] T-318 A `docs/dsp-knowledge/mpc-display.md` még 108 KB: a kibukott tervek szakaszai kikerültek, de a dátumozott képernyő-áttekintések és mérési elbeszélések (a "Key 61 ..." és "XL ..." alfejezetek 2026-11-23-tól 2026-11-29-ig, a "Helper pace ...", "XL preset-curve checks", "XL Q-Link strip" szakaszok) még elbeszélő formában vannak. Kész, ha a fájl csak a mai tényeket, szabályokat és `m-NNN` hivatkozásokat tartalmazza dátumozott elbeszélés nélkül, és a `.hw-local/...` bizonyítékmappák relatív névvel megmaradnak.
- [ ] T-314 A 40 LFO pick host paraméter neve "FX Band 4 Select n" (`shell-mpc/synthyboy_mpc.cpp` `effGetParamName`: az `isFxBandsOffset` a `native_ui_params.h`-ban a `kNativeText`-ig tart, ezért a sáv ág eltakarja az `isLfoPickOffset` ágat). Kész, ha az `isFxBandsOffset` a `kLfoPick`-nél véget ér, a nevek a `nativeui::lfopick::kNames`-ből jönnek, a `doc/host-parameters.md` újragenerálva, és az LFO pick írás- és props-útja is ellenőrizve van ugyanerre az eltakarásra.
- [ ] T-240 Építsd újra a teszteket és ellenőrzéseket a mai elvárt viselkedés köré. Hátravan a 3b fázis: a 16 referenciamásolat-teszt és a 12 célzatlan teszt egyenként, és minden megtartott határ megnevezi a forrását (m-NNN, commit, specifikáció); a T-272 (egy teljes natív futás és `accept.sh` az owner jelére). Kész, ha minden elvárt viselkedésre van egy célzott teszt, egy teszt sincs megjelölve, és a pusholás előtti teljes futás a push lépés része.
- [ ] T-092 Zárd le a nyilvános pillanatkép előtti kiadási auditot: hátravan a `scripts/export-public-repo.py` futtatása egy friss, tiszta nyilvános repóba, és a `main` ágvédelem beállítása. Kész, ha az export lefutott, és a védelem be van állítva.
- [ ] T-093 Kiadás utáni feladatok az owner jelére: katalóguslista a kiadási képpel és címkével, Open MPC PR, közösségi poszt (ellenőrzőlista C3–C8).
- [ ] T-019 Oszcillátor-megtakarítások 2. kör (`antialiasing.md`): minden pont megvalósult, nyitott a Key 61/XL A/B/A `tier_bench` és hogy mit döntenek el: (1) a unison lépésköz egy `exp2`-ből frissítésenként (`WtOsc::voiceInc`): Key 61 / XL A/B/A egy 16 hangos unison presetre vibrátóval a `WtOsc::setPitchRatios (false)`-szal szemben; ha egyik eszköz sem nyer, töröld a `voiceInc` szorzatos ágát és a kapcsolót; (2) a Spectral következő képkockájának előtöltése (`spectral-frames.md`): Key 61 / XL A/B/A egy Spectral presetre a `SpectralVoice::setPrefetch (false)`-szal szemben; ha egyik eszköz sem nyer, töröld az előtöltést és a kapcsolóját; (3) a pontos 4x decimátor két lépcsőben (félsáv 19 + 64 tap, **megváltoztatja a medium / high / XL tier kimenetét**, a tier low megtartja a biteit; m-112, m-113, m-114), AArch64-en mindkét lépcső transzponálva (`WtOsc::pre19Run` / `post64Run`). Ehhez nyitott: az owner füle egy 4x warp presettel előtte/utána (a commit önállóan elhagyható), az XL A/B/A (`tier_bench`, 4x warp preset, az előző committal és a `WtOsc::setDecimatorRuns (false)`-szal szemben), az AArch64 Linux tárgykód fused multiply-add ellenőrzése (`vector-paths.md`), és az owner döntése, hogy a Math economy csoport 4x alakja (`dot128`, 128 tap, csak a `low,warp=4x` bench lépésben) is a két lépcsőre költözik-e (ha igen, a `kDecimator4` / `dot128` törlődik). A hangonkénti hangmagasság-arány állapot 512 bájt hangonként (`sizeof (Voice)` 31448): a kapcsolóval együtt törölve visszaadja. (running: fable worker, own worktree)
- [ ] T-020 `O5` sávszélesség-korlát és warp aliasing (`wt_osc.h`, `warp.h`): a 4x táblaolvasás mintatartományú warp alatt `2,0 * sampleRate`-re sávkorlátozott (`warpBandLimitFactor`, megváltoztatja a medium / high / XL tier hangját a 15 Dist / Quantize warp alatt, m-118). Nyitott: (1) az owner füle egy Dist warp presetnél előtte/utána (`--no-aa 16` adja a régi olvasást); (2) a pontos tierek hangonkénti `libm` hívásaira polinomformák NINCSENEK bent: a Mac hoston a polinom `exp2` / `log2` 18%-kal lassabb, mint az `exp` / `log1p` a tanh ADAA-ban, és egy fázistérkép szinusza a blokk 1%-a alatt van (m-119, `antialiasing.md`). Kész, ha a `synthyboy_test_own_alias_warp_tanh own_alias_warp_libm_against_the_polynomial_forms_timing_report` lefutott az XL-en (az egyetlen eszköz pontos matekkal): ha ott is a könyvtár a gyorsabb, ez a rész lezárul; ha nem, a tanh család (`warp_adaa_tanh.h`), a misc család (`warp_adaa_misc.h`: `log1p`, `atan`, `sin`, `cos`), a fázistérképek és az FM Exp (`warp.h`) lebegőpontos kerekítésű hibájú formákat kapnak (nem a tier low formákat), családonként egy commit, az aliasszinttel, a felharmonikusok szintjével és a könyvtártól való eltéréssel rögzítve; (3) a könyvtári oszcillátorok (`lib_osc.cpp`) megtartják a saját olvasásukat és a könyvtári ADAA-t minden tieren, ehhez itt nem nyúlunk.
- [ ] T-212 [OWNER] 2,0-ás sávkorlát a ugrásos fázis-warpoknak 4x-nél (Sync, Sync Var, Flip, Mirror, Pulse; a `core/engine-own/osc/warp.h` `warpBandLimitFactor` ezekre 3,2-t tart): a mért átlagos aliasszint 7,5–11,8 dB-lel alacsonyabb 2,0-nál (m-117), de egy 90%-os Sync a 108-as hangnál akár 10,7 dB harmonikus szintet veszít, a többi harmonikusai 0,45 dB-en belül maradnak. Döntés: a magas Sync hangok hangja vagy az aliasingjük. Kész, ha eldőlt; ha igen, a függvény 2,0-t ad rájuk (mind az öt vagy a két Sync nélkül), a `test_own_alias_warp_band` rögzíti, a `kGoldenTwo` újra fel van véve, és az `output_stage_presets` újra lefutott.
- [ ] T-211 [OWNER] Spectral sima fázisburkolás: a `kernels::wrapPhaseFloat` / `advancePhases` (`core/spectral/src/kernels.cpp`) bitre azonosan reprodukálja a régi `fmodf`-et háromrészes kompenzált redukcióval (33 us 1025 binenként az A17-en); a kétrészes `x - n 2 pi` olcsóbb, de kerekítési szinten megváltoztatja a fázisokat. Kész, ha eldőlt; ha igen, megvalósítva a renderek mért különbségével és az A17 idejével, ha nem, ez a sor törölve.
- [ ] T-210 A `own_osc_options_defaults_keep_the_render_bit_identical` teszt x86-64 ellenőrzőösszegei (`core/tests/test_own_osc_options.cpp`, az `__x86_64__` ág) a tier-high szintkeverés és a kétlépcsős decimátor előttiek; az arm64-esek újra fel vannak véve. Kész, ha a teszt lefutott x86-64 Linuxon FMA-összevonás nélkül, és az öt kiírt érték ("checksums now") ott fel van jegyezve.
- [ ] T-021 [OWNER] A unison hangok megosztott decimálása (`wt_osc.h`): a rámpázó erősítésű hangok a medium / high tiereken osztoznak (6 rámpázó hangtól, vagy 3-tól 3 állandó mellett; `m-107`, `m-108`). Nyitott: (1) a tier low ma megtartja a biteit; ott az osztás legfeljebb 3,6e-7-tel változtatná a kimenetet (`m-109`), és a 4x Math forma nagyjából annyit nyerne, mint a pontos forma a hoston: engedélyezzük-e; (2) futtasd az `own_wt_osc_shared_decimation_timing_report`-ot a Key 61-en és az XL-en a rámpaküszöb beállításához (a host már 3 hangtól nyer). Kész, ha (1) eldőlt és (2) lefutott.
- [ ] T-022 [OWNER] A szűrő / zaj / mip csiszolás folytatása: (1) a Granular nem kapott keverést: az aliasmentes keverés tompítja a pontos oktávarányokat az egységet is beleértve, a padlóalapú pedig aliasol (`granular_mip_selection_blocks_fractional_octave_aliasing`); válassz egy rövid zónát a határ fölött, félokatávos mipeket, vagy hagyd; (2) eszközön: a simító sorozat költsége a Key 61-en / XL-en és a gyors felfelé menő szűrőburkolók füllel (minden mozgó cutoffos render megváltozott minden tieren), az XL költsége a szintkeverésnek (a host 2,03x az érintett olvasáson, `m-098`). Kész, ha (1) eldőlt és (2) mérve és meghallgatva van.
- [ ] T-035 Találj és valósíts meg host-olvasási utat a Master `KEY` mód aktív Pad Perform kiosztásához (`XPJ` `padPerformSettings`, `docs/dsp-knowledge/mpc-host-scripting.md`) a billentyű leütése előtt; kész, ha a plugin a leütés előtt tudja a kiosztást.
- [ ] T-047 Alvó rack jelzés: a motoroldal kész (`LiveValues::fxAsleep` 0. bit Main / 1 Bus 1 / 2 Bus 2 az `IEngine::copyReadout`-on át). Nyitott, eszköz kell a bizonyításhoz: az FX lánc csatlakozói szürkék, amíg a mutatott rack alszik (szürke csatlakozókép a `components/native/fx_chain_tile/fx_chain_tile.py`-ból, a megjelenítő szál által az `fxAsleep`-ből közzétett 0/1 natív kezelő, a szürke `Image` az `IndexedEnabling/1/2/`-vel kapuzva a `skin/defs_fx.json`-ban); ellenőrizd XL-en és Key 61-en, hogy a váltás nem villan; XL / Key 61: egy néma példány üresjárati CPU-ja FX-szel, A/B/A a `--no-fx-silent-skip` bench kapcsolóval. Kész, ha a szürkülés működik, és az üresjárati CPU mérve van.
- [ ] T-051 Motor-teendők, ami maradt: a mod-érték memo és a Spectral külső spektrumok eszközköltsége az A17 / A76-on; kész, ha mindkettő mérve van `measurements.csv` sorban.
- [ ] T-076 Vizsgáld tovább, vagy valósítsd meg a Fabric-mintájú adatkerék + nyomás navigációt nyitott listasorokon (Key 61 `hwctl` próba, `docs/dsp-knowledge/skin-host-behaviour.md`: MPC OS 3.10.1.12 `MenuOverlay` 0 `setParameter` hívást adott `b0 64 01`/`7f` vagy a 111-es hang esetén, akár `acceptsHWFocus` `"Yes"`, akár `"No"`, és `Parameter 3871 = 0.5` mellett); mélyebb host/szétszerelési vizsgálat vagy nem-`MenuOverlay` lista kell. Kész, ha az adatkerék és a nyomás nyitott listán működik, vagy le van írva, hogy nem lehetséges.
- [ ] T-086 [OWNER] Döntés és hozzászólás Andy vlogkommentjének tényhelyesbítéseiről.
- [ ] T-087 Az 1.0 utáni teendők (`param lock`, `MIDI learn`, nagy felbontású wavetable, RR hangprioritás, burkolónkénti kezdőpont, wavetable-zajra): a kiadás után válogasd szét; kész, ha mindegyikből tétel vagy törlés lett.
- [ ] T-221 Nyitott: a host Q-Link áttekintő nézete preset-váltás után nincs rögzítve (offline a skin és a `Q-Links.json` hivatkozások név szerint bizonyítottak, 0 eltérés, és a validátor minden Q-Link értéket a host számával vet össze; a host-rajzolt vezérlők a host saját újraolvasásával kapják az új értéket, `audioMasterAutomate` jelentés nem kell, m-122). Kész, ha a Key 61-en rögzítve van (új Q értékek és nevek a host újraolvasása után, plugin-frissítés nélkül), és az eredmény a `measurements.csv`-ben van.
- [ ] T-223 A megjelenítő szál rögzített 100 ms-os rácson jelent ébresztés nélkül (`shell-mpc/kit/display_thread.h`; az aktív és az üresjárati periódus is 100 ms, `synthyboy_mpc.cpp`), ezért amit egy oldalváltás közzétesz, 0..100 ms-ot vár (becslés: 50 ms átlag a 250..890 ms-os fülváltási késésből, `m-081`). Kész, ha közzététel után egy másodpercig rövid periódus (vagy ébresztés) van, a Key 61-en mérve.
- [ ] T-224 [OWNER] Az állapot- és presetszöveg mind a 2784 kulcsot kiírja, miközben egy gyári preset átlagosan 60-ban tér el az alapértékektől (legfeljebb 132): 54 kB presetenként és projektchunkonként, 9,9 MB preset, 1,8 ms feldolgozás (`core/src/state.cpp`; az olvasó már az alapértékekből indul). Egy ritka formátum nagyjából 20-szor kisebb, de a kiadáskor befagyasztja az alapértékeket (egy megváltozott alapértékhez utána verziólépés kell). Kész, ha a döntés fel van jegyezve, és ritka formátum esetén megvan az író, az újragenerált presetek és az arany tesztek.
- [ ] T-225 Duplikált indítási munka példányonként: minden elrendezésnézet kétszer épül (`publishReadoutTargets` a `synthyboy_mpc.cpp`-ban és az overlay `buildViews`-ja a `overlay/controller.h`-ban); a `preparePlayPresentation` öt UI-modellt épít a host szálon a konstruktorban, az `effSetProgram`-ban és az `effSetChunk`-ban; a konstruktor 2784 `setParam` hívást ismétel olyan alapértékekre, amelyeket a motor már tart; a preset-index ellenőrzés fájlonként `std::filesystem::relative`-ot hív, és kétszer hash-eli a listát (`program_list.h`), példányonként egyszer. Kész, ha mindegyik folyamatonként egyszer vagy a host szálon kívül történik, és a Key 61 `open_ms_detail_*` értékei előtte és utána a `measurements.csv`-ben vannak (a státuszfájlban megvannak, sor még nem rögzíti őket).
- [ ] T-226 Régi tervek maradványai (az első kiadásnak semmi sem kell kompatibilitásra), amelyek törlése most azért áll, mert használja őket a `core/vital-import/`, a `core/serum-import/` vagy a `docs/engine-spec/` (ezekhez nem nyúlunk): a `host_param_map.h` belső azonosítóelrendezése (motorfej, a kilenc újrahasznált `sub.*` hely, motorfarok; a host-lista tömörítés után a host nem látja, így a plugin csak motorindexszel is címezhetné a motorparamétereket); 14 működés nélküli `sub.*` kulcs (9 újrahasznosítva `osc4.*` host helyként) és 4 `oscN.sample.loop_link` (a `serum_map.cpp` használja); a több motorhoz való képességmaszkok (`core/src/engine_caps.cpp`, az importerek használják); a modulációs célok "legacy table order" menete (`core/src/modulation.cpp`, a gyári presetek és az importerek ezeket a számokat tárolják); a "hogy a számok maradjanak" miatt megtartott kivezetett helyek és sorszámok (`shell-mpc/native_choice_list.h`, `native_text.h`, `native_osc_controls.h`, `native_ui_params.h`; a skin definíciók nevei és a `scripts/tests/test_osc_abc_layout.py` számozzák őket). Kész, ha mindegyik törölve van a tesztjeivel együtt (az importerek és a spec közös átírásával), vagy írásos indoka van, hogy marad.
- [ ] T-312 [OWNER] A host listán nem szereplő motorparaméterek elvesztették a host-automatizálást: 2446 motorkulcs (`mod01..64`, `fxi*`, `osc*`, `lfo`, `env`, effektmodulok); a Play proxyk és a Q proxyk a host útja a fontosakhoz. Kész, ha az owner egy Key 61 munkamenet után megerősíti, hogy nem hiányzik szükséges automatizálási sáv, vagy megnevezi a `shell-mpc/host_list.inc`-hez fűzendő kulcsokat.
- [ ] T-315 A TSan (`scripts/test-sanitizers.sh tsan`, Mac arm64) 20 adatversenyt jelez a `synthyboy_test_threads`-ben: a `WtOsc::ensureMorphBuf` (`wt_osc.h`, az `OwnEngine::ensureVoiceResourcesSync`-ből, `own_engine.cpp`) a `morphBuf.empty()`-t olvassa, miközben a `WtOsc::clearState` (`wt_osc.h`, a `Voice::start`-ból, `voice.cpp`) move-assign-olja. Kész, ha a tulajdonlás rendezett (egy szál birtokolja a vektort) vagy bizonyítottan ártalmatlan, és a `scripts/test-sanitizers.sh tsan` átmegy.
- [ ] T-227 Apró hívásonkénti költségek (mikroszekundumok, a fentiek után): az indítási rögzítés release-ben minden dispatcher hívást időz (`synthyboy_mpc.cpp`); a `setParam` azonosító szerint bináris keresést végez ott, ahol az index ismert, és szöveges kulcskeresések vannak lekérdezett utakon (`nativeLfoInfo`, a `filterN.style` minden motor `effGetParamDisplay`-ben, `isPassiveFilterDial`); a `buildStateChunk` ötször másolja az 54 kB szöveget, egy preset-betöltés háromszor átpásztázza. Kész, ha van `setParamAt (index)` és statikus indexek, a rögzítés az első audioblokknál leáll, és a chunkon egy menet fut át.
- [ ] T-249 A `tools/param-audit` ítélete kész (kilépési kód, ctest `synthyboy_param_audit_scan`, címke `slow;audit`), de a `contexts.cpp` `exemptionReason` listája még ismeretlen okú "open question" kivételeket takar: `osc1..4.remap.fall`, `ratio_src`, `lowest_only`, `multi.vel_override`, `sample.slice`, `spec.flt_frame`, `spec.transients`, `osc4.map.key_warp`, `fx.order.16`, `voicectl.osc.sub`. Kész, ha mindegyikhez van olyan környezet, amelyben a hang változik, vagy a kulcs törölve van minden használatával együtt, és a kivétellista nem tartalmaz "open question" sort.
- [ ] T-271 A plugin más rögzített `/tmp/synthyboy-*` diagnosztikai fájlokat is ír (overlay státusz, váltófájlok, `synthyboy-mpc-status.txt`, a rétegblokk alapértelmezett útvonala), amelyeket két egyidejű pluginbetöltés oszt meg (a tesztek számára csak írás, azonos tartalom); és az `accept.sh` vagy a `build-mpc.sh --arch X` két futása egy checkoutban osztozik a fákon. Kész, ha minden útvonal folyamatonként felülírható, mint az `MPCKIT_LOG_FILE`, vagy a futások zárat vesznek.

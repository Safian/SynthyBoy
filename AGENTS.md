# AGENTS.md — SynthyBoy

Standalone Akai MPC (Key 61 `armv7`, XL `aarch64`) natív editor fejlesztés; Mac offline build/teszt. Nincs visszamenőleges kompatibilitás (owner, 2026-11-29): régi projektek, mentett állapotok és felhasználói patchek nem léteznek, ezért kompatibilitás sosem érv egy tervben. MPC Desktop, desktop projektcsere, Kick és más plugin-hostok kívül esnek a kiadáson (owner, 2026-11-23); a munkamenet az [Open MPC kiadási folyamatot](https://open-mpc.github.io/workflow.html) követi.

- **Rétegek:** plugin-drawn UI (`shell-mpc/ui/`) csak grafikonok/méterek/görbék/animáció/indikátorok/binding sorok/Q-táblák (`shell-mpc/ui/AGENTS.md`, `docs/ui-components/README.md`); natív komponensek (`components/AGENTS.md`). UI-átírás közben ne fussanak tesztek/buildek.
- **Skin és UI-részletek:** lásd a `synthyboy-skin-lists-ui` skillt (`skin/TUI.json`, `defs_*.json`, `nativeListOverlay`, natív billentyűzet, `skin-format.py`, `validate_synthyboy_skin.py`, 10 pontos page-load minta).
- **MPC build, preset, szakértő, git és képernyők:** lásd a `synthyboy-mpc-ops-build` skillt (`mpc-expert`, `docs/dsp-knowledge/`, `scripts/build-k61.sh` / `build-xl.sh`, `.hw-local/mpc-builds/`, `scripts/build-mpc.sh`, `mpc-screen.py`, `docs/screens/`, `TODO.md`).
- **Tömeges mechanikus csere:** `git grep -l` + `perl`/`sed`/`python` egy lépésben, utána fordítás/teszt; a csere-szkript kerüljön a commit üzenetbe vagy riportba.

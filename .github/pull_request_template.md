<!-- Rules: docs/Contributing.md. Delete the lines that do not apply. -->

**What and why:**

**Changes game results?** no / yes: what changes

All changes
- [ ] `build.cmd` passes (no warnings, unit tests pass)
- [ ] `python docs/tools/scripts/check_repo.py` passes
- [ ] C++ I touched is formatted with `.clang-format`
- [ ] No game files, decompiled functions, secrets or local settings

Changes to code that runs in the game
- [ ] Tested in game; `the_grand_loader.log` attached
- [ ] `check_patch_sites.sh "<game dir>/v2game.exe"` passes, with a `patch_sites.csv` row for each new site
- [ ] Simulation changes tested in multiplayer, or stated here that they were not

New features
- [ ] `Config` field and ini key, each with a one-line comment
- [ ] Source in the plugin's `CMakeLists.txt`, `install_` call in `main.cpp`
- [ ] Symbols, `systems/` page and `log.md` entry in `docs/re/`
- [ ] `docs/<ini-key>.md` (Source / Why / How) and a row in `docs/README.md`
      (`script_extender/README.md` for the Script Extender)

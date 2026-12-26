# Technical debt and non-issues

Points raised in the reviews of 2026-12-25 that were left as they are, and why. Read this before reporting or "fixing"
one of them again. **Debt** is worth doing, with what it needs first; a **non-issue** was checked and should stay as
it is. When an entry is resolved, delete it; if the answer changes, correct it here.

The rules these refer to are in [CODING.md](CODING.md).

## Technical debt

### The loader loads plugins inside `DllMain`

`launcher/src/dllmain.cpp` calls `loader_init()`, which calls `LoadLibraryW` for each plugin with the loader lock held.
Microsoft forbids it: it can deadlock with overlays, antivirus DLLs or plugins that bring DLLs of their own.

- **Why it works today:** our plugins are `/MT` and import only system DLLs. The loader's own calls to `shell32` and
  `psapi` are gone.
- **Fix:** hook the exe's entry point from `DllMain` and load the plugins there, still before any game code.
- **Needs:** its own round of tests in game, since it changes when everything is installed. `PLUGINS.md`,
  `plugin_api.h` and `CODING.md` describe the current contract and change with it.

### Two address conventions

`patch/` stores RVAs (`hooks::exe_addr`), `script_extender/` listing VAs (`hooks::exe_va`). Listing VAs everywhere would
match `docs/re/symbols/*.csv` without arithmetic.

- **Why not now:** no behaviour to gain, and a wrong constant is a crash or a refused site.
- **Fix:** convert by script, one commit with nothing else in it, then compare every address with the CSVs.
- **Until then:** never mix the two in one file.

### Two `game/` layers

`GameString` is shared (`tgl/support/game_string.h`). The readers (`read32` and `read<T>`), the allocation wrappers and
several offsets of `CWorld`, `CCountry` and `CProvince` still exist in both `patch/src/game/` and
`script_extender/src/game/`.

- **Fix:** move the shared offsets to `common/`. It depends on the address conventions above.

### No tests of the treaty score

`script_extender/src/features/treaty/score.cpp` reads game memory while it computes, so it cannot run in `tests/`.

- **Fix:** split the arithmetic from the reading, as `features/immigration/rules.h` does, and test that part.

### The tree does not follow `.clang-format`

183 of 247 C++ files differ from it. CI checks only the lines a pull request changes (`.github/workflows/checks.yml`).

- **Fix:** format everything in one commit with nothing else in it, then make that
  check cover whole files. Not while other work is uncommitted: it would hide the real changes.

### Direct Immigration

- **Possible slowness in large countries:** `changed_score` runs for every province and every group of migrants, and
  goes through the country's choices each time. Not measured. A result kept per group would avoid it; a redesign
  that only changes the weights is also under consideration.
- **A country that passes to the AI** keeps its choices and keeps paying for them. The AI never makes or removes one.

## Non-issues

### Static destructors at `DLL_PROCESS_DETACH`

**Raised:** `patch/` has file-scope `std::vector` and `std::wstring` objects, whose destructors could run while the
sampler or a worker thread uses them.

**Checked:** at process exit Windows ends every other thread before `DLL_PROCESS_DETACH`, so none can be using them. The
plugins are never unloaded earlier. A `NoDestroy<T>` wrapper would add code without fixing a real case. New code
still keeps such state behind a function-local static, for a different reason: construction under the loader lock.

### No lock of our own in the loader's log

**Raised:** `log::line` calls `fprintf` and `fflush` without a lock around both.

**Checked:** each line is a single `fprintf`, and the CRT locks the `FILE*` for the whole call, so lines never mix. Two
lines written at the same instant may be out of order by their timestamps, which harms nothing. **Do not add an
`SRWLOCK`:** it is not recursive, and `crash_log` logs from an exception handler on the faulting thread, so a
fault inside the write would deadlock instead of being reported. The CRT's lock is recursive.

### `noexcept` on hooks

**Raised:** hooks that use `std::string`, `std::vector` or `std::map` can throw `std::bad_alloc` through the game's
frames.

**Checked:** true, but `noexcept` on every hook is worse. The game throws and catches exceptions of its own, and they
pass through any hook that calls the original function; `noexcept` would turn a fault the game survives into a
crash. It suits only entry points that call nothing of the game. `crash_log` logs the first C++ throws of a run
with their type and stack. A `try`/`catch` around a hook's own allocations, not around the original call, is
fine where one is known to fail.

### No `DllMain` in `script_extender`

**Raised:** it should call `DisableThreadLibraryCalls`, as `patch/` did.

**Checked:** the other way round. Microsoft says not to call it from a DLL that links the static CRT, as all of ours do.
The calls in `patch/` and `launcher/` were removed.

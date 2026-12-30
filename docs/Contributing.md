# Contributing

How to get a change into this repository. The rules here are requirements: a pull request that breaks one is
sent back. This page is the short path; the full rules and their reasons are in [CODING.md](CODING.md).

Questions and ideas: [Discord](https://discord.gg/xuDjNrmpFR). Ask there before starting something large.

## Reporting a bug

Include:

- what happened, what you expected, and how to reproduce it (a save helps);
- `the_grand_loader.log`, next to `v2game.exe`, from the run that failed;
- the mods you had ticked and any ini option you changed;
- for an out-of-sync, the log of **every** player, host included.

If you can, set the option you suspect to `0` and say whether the problem stays.

## Setup

You need Windows, Visual Studio Build Tools (x86 C++), CMake ≥ 3.25, Ninja, and your own copy of
Victoria II 3.04 (Steam). The patches support that exact exe only; its SHA-256 is in [re/README.md](re/README.md).

```
build.cmd     build into build/ (the game layout), run the unit tests, write the two release zips into out/release/
deploy.cmd    build and copy into the game folder
package.cmd   build, plus one zip per plugin and the SDK
```

All three take a version, e.g. `build.cmd 3.2.0`; without one the build calls itself `dev`.

`deploy.cmd` reads the game folder from `deploy.local.cmd`, which you create in the repository root (git-ignored):

```
set "V2_GAME_DIR=C:\Program Files (x86)\Steam\steamapps\common\Victoria 2"
```

## Further reading

- Coding rules and why: [CODING.md](CODING.md)
- How each optimisation works, with timings: [README.md](README.md)
- Writing another plugin: [PLUGINS.md](../launcher/PLUGINS.md)
- Reverse engineering of `v2game.exe`: [re/README.md](re/README.md)

## Where a change goes

| change | place |
|---|---|
| speed, multiplayer sync, crash guards, interface | `patch/` |
| script keywords, treaties, map modes | `script_extender/` |
| plugin loading and the plugin ABI | `launcher/` |
| code both plugins need | `common/` |
| addresses, offsets, how the engine works | `docs/re/` |
| your own separate plugin | your own repository, see [PLUGINS.md](../launcher/PLUGINS.md) |

## Workflow

1. Branch from `main`. One feature or fix per pull request.
2. Make the change, following the rules below.
3. Run `build.cmd` and `python docs/tools/scripts/check_repo.py` (Python 3), and `check_patch_sites.sh` if you
   touched a patch site.
4. Run the game with the change and keep `the_grand_loader.log`.
5. Open the pull request with the [checklist](#pull-request-checklist).

Commit subjects are short, in English, and say what changed: `Guard AI scan against ownerless provinces`, not
`updates` or `a`. Changes to the symbol CSVs that stand alone go in their own commit (`RE symbols: ...`).

## Releases

For maintainers. Push a version tag; the `release` workflow does the rest:

```
git tag 3.2.0
git push origin 3.2.0
```

It builds the tagged commit, runs the tests, and **publishes** the release with two zips and notes listing the merged
pull requests. If the build or a test fails, nothing is published. A version with letters, such as `3.2.0b`, is marked as a
pre-release.

| on the release page | file | contents |
|---|---|---|
| TGL + Performance Patch and Script Extender | `the-grand-loader-<version>.zip` | `dinput8.dll` and both plugins |
| Other Mods | `the-grand-loader-other-mods-<version>.zip` | the submods of `script_extender/submods/` |

TGC's release workflow downloads the first by its file name: change that name there too.

Two other ways to start it, same result:

- **Actions → release → Run workflow**, and type the version: the tag is created with the release.
- Write the release on GitHub with a new tag: the workflow adds the zips to it.

The workflow does not run the game: test the commit in game before tagging it.

### Checking a release against the source

The workflow has GitHub sign both zips and the three DLLs in the first: the record says which commit and which workflow
made each file. The release page shows the commit and the SHA-256 of each. With the [GitHub CLI](https://cli.github.com),
signed in (`gh auth login`), anyone can check a download or an installed DLL:

```
gh attestation verify the-grand-loader-3.2.0.zip --repo The-Grand-Combination/The-Grand-Loader
gh attestation verify dinput8.dll --repo The-Grand-Combination/The-Grand-Loader
```

It fails for a file that was changed or built elsewhere, and for releases up to 3.1.1, made before this. Add
`--source-digest <full commit>` to also require one commit. TGC's release workflow does this check before it packs our
plugins. The record says where a file came from, not that the code is safe.

The log names the commit too (`The Grand Loader 3.2.0 (4b85e83)`; `modified` after it means uncommitted changes). That
is for bug reports: unlike the signature, it proves nothing.

A build of the same commit on your machine has other hashes: the compiler writes the time into the files.

`build.cmd 3.2.0` makes the same layout on your machine; `package.cmd 3.2.0` also makes a zip per plugin and the SDK.

## License

The project is under the [MIT license](../LICENSE). By opening a pull request you agree that your change is released
under it too. Only send work you have the right to license this way.

## Rules

### Every change

- **No warnings.** The build uses `/W4 /WX`. Fix the cause; do not silence the warning.
- **Format C++ with the repository's `.clang-format`**, and only the lines you touched: older code does not
  all follow it.
- **Never commit** the game's exe or assets, decompiled functions (`docs/re/decomp/`), passwords, or
  `*.local.cmd` files. A few quoted lines of decompilation in a `docs/re/systems/` page are fine.
- **Add a unit test** in `tests/` when the code can run without the game.

### Patches and hooks

- **Check the original bytes before writing.** Use `expect_bytes`, `jump_hook` or `redirect_call`. If they
  differ, write nothing, log it, and leave the game playable.
- **Never use a listing address directly**: the exe is relocated at runtime. Use `hooks::exe_addr(rva)` in
  `patch/` and `hooks::exe_va(va)` in `script_extender/`.
- **Naked thunks save everything** with `CP_SAVE_ALL` / `CP_RESTORE_ALL`. Read the call site in the listing;
  the decompiler's signature is only a starting point.
- **Explain the patch at the top of the file**: the function, each address touched, what the registers hold,
  and why the change is safe. Follow
  [supply_guard.cpp](../patch/src/features/stability/supply_guard.cpp).
- **Memory the game frees comes from the game's heap** (`game::allocate`). Never pass it our `std::string` or
  `std::vector`, and let no exception of ours reach game code.
- **Do the minimum in `TGL_PluginInit`**: it runs under the loader lock. Start threads from a later hook.

### Features

- **One feature = one ini key = one `install_<x>(const Config&)`.** The `Config` default is off, so a missing
  key disables it.
- **The shipped ini turns on only** what keeps the game's results or is a pure fix. Profilers and diagnostic
  logs ship at `0`.
- **Log one line at install**: active, disabled, or why it cannot run.
- **`main.cpp` install order matters.** Read the comments there before adding or moving a line.

### Interface

- **New interface uses the game's own system**: windows, buttons, icons and texts declared in `.gui` files, sprites
  in `.gfx` files, created and driven through the game's functions. No Win32 windows or controls, no drawing of our
  own over the game, no other UI library. This way it looks like the game, works in full screen, and a mod can change
  its layout and art without touching code.
- **If the game's system cannot do what you need, improve it.** Find out how the engine does it, document it in
  `docs/re/`, and add a reusable helper next to the others in
  [gui.h](../script_extender/src/game/gui.h), rather than working around it in one feature.
- **Keep layout in the `.gui`**: positions, sizes and fonts belong there, not in C++. Where the code must know one
  too, say so in a comment in both files.
- **Our files stay in the plugin's folder** (`mod/<plugin>/interface/` and `gfx/interface/`), with names starting
  with `se_`, so that they never replace a mod's. The minor event notice is an example:
  [se_minor_event.gui](../script_extender/mod/script_extender/interface/se_minor_event.gui) and
  [event_minor.cpp](../script_extender/src/features/event_minor.cpp).

### Multiplayer

All machines must compute the same thing, bit for bit. In code that affects the simulation:

- do not iterate `std::unordered_*` containers or order anything by pointer value;
- do not add random draws that depend on local state (open windows, the local player, the language);
- do not trade floating-point precision for speed.

If a feature changes the game's results, say so in its doc page **and** its ini comment.

### Reverse engineering

- **Every address in a page is also in `docs/re/symbols/*.csv`**, with a confidence (`C`, `I`, `?`) and a source.
- **Every patch site has a row in `patch_sites.csv`** with its original bytes.
- **Record failures and corrections** in [log.md](re/log.md), dated.
- **Engine facts only**: no tags, events or decisions of a particular mod.
- **Rewrite facts from other projects in your own words** and credit the source.

Naming and page layout: [re/README.md](re/README.md).

## Pull request checklist

GitHub fills the description of a new pull request with
[the template](../.github/pull_request_template.md). Complete it and delete the lines that do not apply.

## What is checked, and by whom

| check | run by |
|---|---|
| builds without warnings, unit tests pass | CI, on every push and pull request |
| ini keys match the code and have a table row, symbol CSVs are well formed, no forbidden files (`check_repo.py`) | CI, on every push and pull request |
| changed C++ lines follow `.clang-format` | CI, on pull requests |
| original bytes of patch sites | you, locally: it needs the game's exe, which CI does not have |
| behaviour in game | you, with the log as evidence |
| everything else on this page, and the decision to merge | the reviewer |

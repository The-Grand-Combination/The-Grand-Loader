# The Grand Loader & Victoria II Performance and Stability Patch

Runtime patches for Victoria II 3.04.

- **The Grand Loader**: a plugin loader (`dinput8.dll`).
- **Victoria II Performance Patch**: a plugin that makes the game faster without changing its results.
- **Script Extender**: a plugin with new script keywords, map modes and two submods, Direct Immigration and the
  Treaty System.

Don't forget to join our [discord server](https://discord.gg/xuDjNrmpFR).

## Install

1. Download the release zip, `the-grand-loader-<version>.zip`.
2. Extract it into the game folder, next to `v2game.exe`. It already has the right layout (`dinput8.dll` and `mod/`).
   To check that it was built from this repository's code: [docs/Contributing.md](docs/Contributing.md#checking-a-release-against-the-source).
3. In the launcher, tick what you want, next to any mod:

| in the launcher | what it does |
|---|---|
| Performance Patch | speed, multiplayer sync, crash guards |
| Script Extender | the new script keywords and map modes |
| Script Extender - Direct Immigration | the Direct Immigration window in the province view |
| Script Extender - Treaty System | peacetime treaties in the diplomacy view |

**Playing TGC?** You do not need to tick Performance Patch, Script Extender or Treaty System: TGC loads both plugins and
turns the Treaty System on by itself. Those entries are for other mods.

The two submods load the Script Extender themselves.
To put any of this inside your own mod, see [script_extender/README.md](script_extender/README.md#in-your-own-mod).

To uninstall, delete `dinput8.dll` and, in `mod/`, `performance_patch*`, `script_extender*`, `se_direct_immigration*`
and `se_treaty*`.

Settings are in `mod/performance_patch/performance_patch.ini`, with one line explaining each option. Each launch writes
`the_grand_loader.log` next to `v2game.exe` (a second instance running from the same folder writes `the_grand_loader.<pid>.log`).

## Development

```
build.cmd     build into build/ (the game layout), run the tests, zip it all into out/release/the-grand-loader-<version>.zip
deploy.cmd    build and copy into the game folder (set V2_GAME_DIR in deploy.local.cmd)
package.cmd   build, plus one zip per plugin and the SDK
```

All three take a version, e.g. `build.cmd 3.2.0`; without one the build calls itself `dev`. How to publish a release:
[docs/Contributing.md](docs/Contributing.md#releases).

Requires Visual Studio Build Tools (x86 C++), CMake ≥ 3.25 and Ninja.

- Contributing (setup, rules, pull request checklist): [docs/Contributing.md](docs/Contributing.md)
- Writing another plugin: [launcher/PLUGINS.md](launcher/PLUGINS.md)
- Coding rules and why: [docs/CODING.md](docs/CODING.md)
- How each optimisation works, with timings: [docs/README.md](docs/README.md)
- Reverse engineering of `v2game.exe`: [docs/re/README.md](docs/re/README.md)

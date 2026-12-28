# The Grand Loader & Victoria II Performance and Stability Patch

Runtime patches for Victoria II 3.04.

- **The Grand Loader**: a plugin loader (`dinput8.dll`).
- **Victoria II Performance Patch**: a plugin that makes the game faster without changing its results.
- **Script Extender**: a plugin with new script keywords and map modes.
- **Other Mods**: Direct Immigration and the Treaty System, two mods that use the Script Extender.

Don't forget to join our [discord server](https://discord.gg/xuDjNrmpFR).

## Install

1. From the release, download **TGL + Performance Patch and Script Extender** (`the-grand-loader-<version>.zip`) and, if
   you want them, the **Other Mods** (`the-grand-loader-other-mods-<version>.zip`). The second needs the first.
2. Extract them into the game folder, next to `v2game.exe`. They already have the right layout (`dinput8.dll` and `mod/`).
   To check that they were built from this repository's code: [docs/Contributing.md](docs/Contributing.md#checking-a-release-against-the-source).
3. In the launcher, tick what you want, next to any mod:

| in the launcher | zip | what it does |
|---|---|---|
| Performance Patch | TGL | speed, multiplayer sync, crash guards |
| Script Extender | TGL | the new script keywords and map modes |
| Script Extender - Direct Immigration | Other Mods | the Direct Immigration window in the province view |
| Script Extender - Treaty System | Other Mods | peacetime treaties in the diplomacy view |

**Playing TGC?** You do not need the Other Mods, nor to tick any of these: TGC loads both plugins, turns the
Treaty System on by itself and comes with its own Direct Immigration entry. Those above are for other mods.

The two in Other Mods load the Script Extender themselves.
To put any of this inside your own mod, see [script_extender/README.md](script_extender/README.md#in-your-own-mod).

To uninstall, delete `dinput8.dll` and, in `mod/`, `performance_patch*`, `script_extender*`, `se_direct_immigration*`
and `se_treaty*`.

Settings are in `mod/performance_patch/performance_patch.ini`, with one line explaining each option. Each launch writes
`the_grand_loader.log` next to `v2game.exe` (a second instance running from the same folder writes `the_grand_loader.<pid>.log`).

## Development

```
build.cmd     build into build/ (the game layout), run the tests, write the two release zips into out/release/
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

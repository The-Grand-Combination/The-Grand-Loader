| [colonisation.md](systems/colonisation.md) | colonial levels (protectorate, colony, state: storage, costs, maintenance, every place that tells them apart); colonial range: Country_HasColonialRangeTo (naval bases, 100 + level x colonial_range), Province_Distance and the province source's distance table, Country_CanColonizeProvince; used by the Script Extender's AI dismantler |
# Reverse engineering of `v2game.exe` 3.04

Everything known about the game binary that the patches rely on, in one place.

## Target

Every address in this folder is a virtual address (VA) of this exact file:

| | |
|---|---|
| file | `v2game.exe` 3.04 (Steam), 12 294 656 bytes |
| SHA-256 | `62D48C204364DD706584777C2E2B3C7AB3C5F1DD0170872554943575D53D6648` |
| image base | `0x00400000` in the listing, **but the exe has a relocation table and is loaded elsewhere at runtime (ASLR; `0x00080000` was seen on 2026-10-11)**. Code must use RVA = VA − `0x00400000` through `hooks::exe_addr`; addresses read at runtime must be converted back (VA = runtime − base + `0x00400000`) before comparing with this folder |

File offsets differ per section. Use them only for byte checks and static patching:

| section | VA range | file offset |
|---|---|---|
| `.text` | `0x00401000`–`0x00C8911A` | VA − `0x00400C00` |
| `.rdata` | `0x00C8A000`–`0x00EF13D9` | VA − `0x00401A00` |
| `.data` | `0x00EF2000`–`0x00F1FA00` (file-backed part; the rest is zero-filled at load) | VA − `0x00402600` |

`.text` padding `0x00C8911A`–`0x00C891FF` is free for code caves. Give each patch its own cave.

## Layout

```
docs/re/
├── README.md        this page
├── symbols/         the source of truth for names and addresses
│   ├── functions.csv     va, name, conf, area, src, note
│   ├── globals.csv       globals, constants, strings, vtables
│   ├── structs.csv       struct, offset, field, type, conf, src, note
│   └── patch_sites.csv   every known byte patch / hook site with its original bytes
├── systems/         one page per subsystem (below)
├── next-steps.md    where the performance work goes next, in recommended order
├── log.md           dated research log: questions, measurements, dead ends, corrections
├── ghidra.md        headless Ghidra setup and the query/sync scripts
├── raw/             unedited material: decompilations, call lists, keyword maps, profiler logs
└── decomp/          full decompilation + index.tsv, generated locally (git-ignored, see ghidra.md)
```

## Systems

| page | covers |
|---|---|
| [tick.md](systems/tick.md) | frame, hourly/daily tick, `Country_DailyUpdate`, calendar, RNG, where the day's ms go |
| [game-speed.md](systems/game-speed.md) | speed index and its two tables |
| [economy.md](systems/economy.md) | world market, prices (fixed-point clamp), stockpiles, loans |
| [threads.md](systems/threads.md) | TBB, the worker-thread class, why the economy is serial |
| [triggers.md](systems/triggers.md) | trigger containers, scopes, values, effects, keywords |
| [casus-belli.md](systems/casus-belli.md) | `cb_types.txt`, `can_use`, the AI's daily CB scans; peace options, war-goal execution and cost, lexer tokens, `po_demand_province` |
| [decisions.md](systems/decisions.md) | where decisions are evaluated and how often |
| [events.md](systems/events.md) | loading, body keywords, daily MTTH scan, firing, the event window (picture, background, GUI sprite swap), delayed events |
| [ai-diplomacy.md](systems/ai-diplomacy.md) | opinion score, acceptance chance |
| [diplomacy.md](systems/diplomacy.md) | diplomatic actions (classes, slots, ids), the command flow and the pending list, peace offers and `AI_EvaluatePeaceOffer`, peace options outside a war, defines, commands and their factory, province transfer helpers, the diplomacy dialogs and widgets, `.gui` / `.gfx` loading |
| [treaties.md](systems/treaties.md) | the Script Extender's treaties (built, in testing): `is_treaty_cb`, `CTreatyAction`, hooks, the "Propose Treaty" button and the editor, validation, execution, AI formula and ini keys, answer messages, loading the treaty CBs, modder guide, CB scopes, the `dismantle` effect (forced treaties) |
| [effects.md](systems/effects.md) | script effects: the child factory `0x00876B30`, the effect object and its 14 slots (parse, tooltip, Execute), `CEventScope`, the recipe for new effects (template + vtable swap) |
| [wars.md](systems/wars.md) | declaring and joining wars (`War_CanDeclare`, `War_AddAttacker` / `War_AddDefender`, the `war` effect, call ally), country modifier lists, crises (manager, `CCrisis` layout, creation, `Crisis_CanJoinInterest` / `Crisis_CanBackSide`, offers) |
| [ai-military.md](systems/ai-military.md) | the AI's army objects, how an army is sent overseas, brigades against the supply limit, the hard-coded 3000 men per brigade |
| [ai-national-focus.md](systems/ai-national-focus.md) | national focus scoring |
| [technology.md](systems/technology.md) | research availability and the civilization gates |
| [factories.md](systems/factories.md) | factory construction gates |
| [buildings.md](systems/buildings.md) | building database, province buildings, the expand check, `CConstructBuildingCommand`, AI builders, bulk upgrade |
| [province-adjacency.md](systems/province-adjacency.md) | the neighbour lists of the provinces: entry layout, kinds of border (strait, river, canal, impassable), sea provinces and the land flag, the cache file and `adjacencies.csv` |
| [map-modes.md](systems/map-modes.md) | the 22 map modes, buttons and their observer glue, per-province colours, political colours and Country_GetMapColor, overlord / substate / puppet / sphere fields, GPU upload, redraw, infrastructure mode, stripes texture, menubar tooltip, the Script Extender's building map mode and vassal colours |
| [loading.md](systems/loading.md) | what runs once after a game is loaded |
| [checksum.md](systems/checksum.md) | file and runtime checksums, the resign/menu bug |
| [ui-console.md](systems/ui-console.md) | console, fog of war, buttons, version label, localisation storage and `Localize`, chat, text input, join dialog and settings |
| [performance.md](systems/performance.md) | measured budget, lessons, ranked performance candidates |
| [parallel-triggers.md](systems/parallel-triggers.md) | feasibility of evaluating triggers on worker threads |
| [network.md](systems/network.md) | ENet session, the per-frame network wait, ports 1638/1633, connection requests, tunnels |
| [multiplayer.md](systems/multiplayer.md) | command flow, what the OOS check compares, the built-in RNG realign, join in progress, RNG instances |
| [flags.md](systems/flags.md) | flag atlases, the uncompressed managed textures, `compress_flag_cache` |
| [migration.md](systems/migration.md) | how pops leave and settle, administrative efficiency, number of national focuses, `direct_immigration` |
| [country-names.md](systems/country-names.md) | where country names and adjectives come from, `change_country_name` |
| [crashes.md](systems/crashes.md) | crashes of the unpatched game and of the patch, their causes and guards |

## Conventions

- **Confidence:** `C` confirmed in the listing, `I` inferred from context, `?` guess. Every row of
  the CSVs and every claim in a page carries one.
- **Source** (`src` column): `cp` = found or re-checked in this repo's sessions; `re` = taken from
  [maxioten/Victoria2-Reverse-Engineering](https://github.com/maxioten/Victoria2-Reverse-Engineering)
  and not yet re-checked beyond what the page says. That repo is someone else's work, with no
  license: we keep facts (addresses, offsets, behaviour), rewritten in our own words, and credit it
  on every page that uses it.
- **Names:** `Class_Method` for methods (`CCasusBelliType_CanUse`), `Subsystem_Verb` otherwise
  (`Country_DailyUpdate`), `g_` for globals, `k` for constants, `str_` for strings. English only.
- **One fact, one place:** an address is defined in `symbols/`; pages refer to it by name and may
  repeat the VA for readability, but never introduce one that is not in the CSVs.

## Compiler and calling conventions

- The exe is 32-bit MSVC 2010 built with link-time code generation **[C]**. Callers may keep values
  in XMM registers, and in `ECX`/`EDX`, across calls to functions that the optimiser knows leave
  them alone (`0x0084D866` converts an XMM0 computed before a `Rng_Next` call). Every patch thunk
  that calls C++ code therefore saves all general registers, the flags and XMM0-7
  (`CP_SAVE_ALL` / `CP_RESTORE_ALL` in `patch/src/hooks/thunk.h`, from `common/include/tgl/support/thunk.h`). Thunks that reach x87 code also save
  the x87 state.
- Many internal functions take arguments in registers (`EDI`, `ESI`, `ECX` + `EDX` + stack). Ghidra's
  signature is a starting point. Read the call site before writing a thunk.
- `std::string` is the MSVC 2010 layout, 0x1C bytes (`std::string` rows in `symbols/structs.csv`;
  `game::GameString` in the patch).

## Adding knowledge

1. Explore in Ghidra (GUI or `V2Dump.java`). Name what you understand.
2. `V2Symbols.java export` lists the new names. Add the ones you trust to the CSVs, with
   confidence and a note.
3. Write or extend the page in `systems/`, using this shape: summary (what a patch author needs),
   entry points, flow, data, measured numbers, patch sites, open questions.
4. If you tried something, measured something, or found that something was wrong, add a dated entry
   to `log.md`. Corrections go there **and** in the page.
5. Run the checks before committing:

```sh
docs/tools/scripts/check_patch_sites.sh "<game dir>/v2game.exe"     # original bytes of every patch site
analyzeHeadless ... -readOnly -postScript V2Symbols.java <repo>/re/symbols <out> check   # names vs Ghidra
```

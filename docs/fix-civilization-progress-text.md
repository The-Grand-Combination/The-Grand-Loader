# `fix_civilization_progress_text`

## Source

`patch/src/features/interface/civ_progress_text.cpp`.

## Why

The tooltip of the condition `civilization_progress = 0.8` always asks for the same progress, 50% in many mods, whatever
number the script has. The condition itself was always evaluated with the right number.

- The game keeps the number as a fraction and writes it without decimals, so `$PERCENTAGE$` becomes 0 for anything below 1.
- Its own localisation has no text for the condition. Mods that added one could not use `$PERCENTAGE$`, and wrote "50%".

## How

- `$PERCENTAGE$` in `TRIGGER_CIV_PROGRESS_LESS` and `TRIGGER_CIV_PROGRESS_ATLEAST` is now the real percentage: 80 for `0.8`,
  12.5 for `0.125`.
- When the mod's text does not show that number (a fixed "50%", or no text), the tooltip is the mod's name for civilization
  progress (`MODIFIER_CIVILIZATION_PROGRESS`) and the percentage: "Civilization Progress: 80%". Inside a `NOT` it is
  "Civilization Progress: < 80%". No file of the mod has to change.
- A mod that wants its own wording writes `$PERCENTAGE$` in the two texts, with the percent sign after it. Despite the names,
  `_LESS` is the text of the plain condition and `_ATLEAST` the one inside a `NOT`.
- Display only: players of a multiplayer game may use different values.
- Engine side: [re/systems/triggers.md](re/systems/triggers.md), "Tooltip of `civilization_progress`".

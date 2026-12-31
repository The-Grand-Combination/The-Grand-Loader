# `fix_ai_brigade_size`

## Source

`patch/src/features/stability/brigade_size.cpp`. Research: [re/systems/ai-military.md](re/systems/ai-military.md).

## Why

The AI's army code takes every brigade for 3000 men. That is the `max_strength = 3` of the vanilla unit files,
but the number is written in the code: the AI never reads the unit type. In a mod with smaller brigades:

- **The AI never invades by sea.** Before it sends an army to a hostile region that does not border its own,
  it asks for more than 75 % of full strength, computed as `brigades x 3 x 0.75`: more than 2250 men per
  brigade. Brigades of 1000 or 2000 men never have that, however many there are.
- **It spreads its armies too thin.** It compares its brigades with the supply limit of a province to decide how
  many can stay there. The limit and attrition count men, so with brigades of 1000 men it expects three times
  the real use, and leaves provinces emptier than their supply allows.

## How

- The AI uses the `max_strength` of the brigades it is deciding about: those of the army, or the average of the
  armies involved when the decision is about a whole country.
- The rule for an invasion is what it was meant to be: more than 75 % of the men the army has when full. An
  army worn down by battles still waits until it has reinforced.
- With `max_strength = 3` (vanilla, and most mods) every result is the same as without the option.
- Brigades larger than 3000 men are counted right too.
- The size of rebel armies also assumes 3000 men per brigade. It is not an AI decision and is not changed.
- It changes what the AI does in a mod with other sizes. Multiplayer: every player needs the same value.

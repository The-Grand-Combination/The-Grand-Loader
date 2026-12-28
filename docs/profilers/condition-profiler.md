# `condition_profiler`

`condition_profiler = N`: one report per N game years. 0 = off.

## Source

`patch/src/features/profilers/condition_profiler.cpp` (finds the blocks), `condition_probes.cpp` (measures),
`condition_order.cpp` (the best order), `condition_report.cpp`.

## Why

A block of conditions stops at the first one that decides it: the first false one in an AND block, the first
true one inside `OR` or `NOT`. So the condition that decides most often, for the least time, belongs first. Which
one that is cannot be read from the script, and it changes from the early to the late game.

## What it covers

- **Decisions:** `potential`, `allow`, the modifiers of `ai_will_do`.
- **Events:** `trigger`, the modifiers of `mean_time_to_happen`. Not the `ai_chance` of the options.
- **Pops:** every chance of `pop_types.txt` (promotion, demotion, conversion, assimilation, the three migrations) and,
  in `poptypes/*.txt`, `promote_to`, `ideologies`, `issues`, `migration_target`, `country_migration_target`.
- **Casus belli:** `can_use`, `is_valid`, `prerequisites`, `allowed_states`, `allowed_states_in_crisis`,
  `allowed_substate_regions`, `allowed_countries`.
- Blocks nested in these, each on its own. Not covered: blocks of one condition (no order to choose), of more
  than 64, and region scopes with what is inside them.

## How to use it

1. Set `condition_profiler = 5` and play in single player at full speed. A long run gives one file per 5 years.
2. Open `performance_patch_conditions_<first year>.tsv`, next to `v2game.exe`, in a spreadsheet. It is written after
   30 days, every 180 days and at the end of the period. A second game from the same year overwrites it.
3. Compare the files of the early and the late years before reordering: an order that is best in one may be bad
   in the other.

One line per condition, the block with the most to gain first (at most 5000 blocks):

| column | meaning |
|---|---|
| `saving_ms_day` | what the suggested order would save in the whole block |
| `ms_day`, `calls_day` | cost of the block now, and how often it is evaluated |
| `kind`, `owner`, `block` | e.g. `event`, `country_event 123`, `trigger > OR` |
| `stops_at` | `first false`, or `first true` for `OR` and `NOT` |
| `passed_%` | how often the whole list is gone through without stopping (`first false`), or stops (`first true`) |
| `position`, `suggested` | place in the script, and in the best order |
| `condition` | as written in the script |
| `stops_here_%` | calls that end at this condition in the order of the script |
| `would_stop_%` | calls this condition would end if it came first |
| `ns` | time of the condition |
| `note` | `keep after the ones before`: it faults when they have failed. Do not move it up |
| `file`, `line` | where it is |

The log gets a summary per kind. The times are CPU time added over all threads: the pops run on the game's worker
threads, so the day gets shorter by less than their saving.

### Casus belli and `cull_cb_checks`

With `cull_cb_checks = 1` the AI asks the conditions of `can_use` that depend on the attacker alone once per attacker, and
skips the CB for every target when one fails. The report shows what is really asked, so such a CB has two entries:

- `can_use, asked once per attacker`: those conditions, in the order of the script. Reorder them among themselves by this one.
- `can_use`: the whole block, for the CBs that got past it. There the attacker's conditions nearly always hold, so they
  are suggested last. That is right for this option, but not without it: keep the cheap ones first.

## How

- The conditions of each block are moved into a probe, an AND or OR block of ours that becomes the block's only
  condition: `AND { a b }` turns into `AND { AND { a b } }`, and `NOT { a b }` into `NOT { OR { a b } }`. The results are the
  same. A hook on the evaluation function would not see the pops, whose loops are inlined in the game's code.
- One call in 64 on average, drawn at random, evaluates **all** the conditions and times each. The others only
  evaluate, as before. `calls_day` is estimated from the samples.
- The suggested order takes, step by step, the condition that decides the most of the samples not decided yet per
  unit of time. A condition that fails often, but always together with the first, is not moved up.
- A condition that faults because an earlier one protected it is caught, marked and not asked out of turn again.
- `parallel_decisions` and `parallel_events` are off while it runs. The day is a little slower, and the
  tooltips of decisions show one more level.
- Results do not change. It is meant for single player.

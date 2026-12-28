# Treaty System submod

Peacetime treaties: a "Propose Treaty" button in the diplomacy view, an AI that weighs the terms, and the script
effects `dismantle` and `dismantled_by`. Tick **Script Extender - Treaty System** in the launcher, next to any mod.

It needs the Script Extender: extract `the-grand-loader-<version>.zip` of the same release into the game folder too.

The submod only turns the feature on; its files are in `mod/script_extender/`.

## Putting it inside your mod

Add these lines to your mod's `.mod`:

```
load = "script_extender/script_extender.dll"
script_extender = "treaty"
```

A mod that has `common/se_partitions.txt` or `common/ai_interests.txt` turns it on without the second line.

Your mod can have its own `common/se_partitions.txt` (which countries a loser can be broken into) and
`common/ai_interests.txt` (the land an AI country wants). They replace the default ones in
`mod/script_extender/common/`, which show the format. A CB of `cb_types.txt` with `is_treaty_cb = yes` becomes a
treaty term.

Every player of a multiplayer game needs the same choice; the lobby checksum covers it. The settings are the
`treaty_*` keys of `mod/script_extender/script_extender.ini`. `treaty = 0` there turns it off for every mod.

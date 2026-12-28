# Direct Immigration submod

A "Direct Immigration" button in the province view: per province, attract cultures and pop types or encourage
their emigration. Tick **Script Extender - Direct Immigration** in the launcher, next to any mod.

It needs the Script Extender: extract `the-grand-loader-<version>.zip` of the same release into the game folder too.

It works on the mod's own province screen. When the game reads `interface/province_interface.gui`, the Script
Extender adds the button left of the national focus and the window after the national focus one. No file of the
mod is changed or replaced.

## Putting it inside your mod

Copy `interface/`, `gfx/` and `localisation/` into your mod's folder and add this line to its `.mod`:

```
load = "script_extender/script_extender.dll"
```

Players then have it without ticking the submod. To place the button and the window yourself, paste the two blocks
of `interface/direct_immigration.txt` into your `province_interface.gui`: the button in `province_view_header`, the
window in `province_view`. The Script Extender leaves a file that has the button as it is.

| file | what it is |
|---|---|
| `interface/direct_immigration.txt` | the button and the window |
| `interface/direct_immigration.gfx`, `direct_immigration_arrows.gfx` | the sprites, and the arrow on the map |
| `gfx/` | the textures |
| `localisation/00_direct-immigration.csv` | the texts |

The window needs `national_focus` and `national_focus_window` under their vanilla names. A mod with
`replace_path = "interface"` must have the files itself. When the window cannot be added,
`the_grand_loader.log` says why (`direct_immigration: window not added ...`).

Cost and logging: `direct_immigration_admin` and `direct_immigration_log` in
`mod/script_extender/script_extender.ini`.

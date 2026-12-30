# `notice_popup_corner`

## Source

`patch/src/features/interface/notice_popups/corner.cpp` (places) and `one_size.cpp` (height), run by
`notice_popups.cpp`, shared with [`notice_popup_seconds`](notice-popup-seconds.md).

## Why

The popups with the dark background that only inform (diplomacy between countries, events and decisions of other
countries, a battle that starts) open in the middle of the screen, each a little further right and down, and cover
the map.

## How

- They open in the lower left corner: two places, one above the other. More of them lie on top of these, the
  newest seen. (One place when the screen has no room for two.)
- Of those at a place only the newest is seen; closing it shows the one before. Each keeps its own time, and a place
  left empty takes the oldest one from under another.
- One size, if the mod asks for it (below). Otherwise each popup is as high as its text.
- A right click on a popup closes it, as its OK does (also with `notice_popup_seconds` alone).
- They are behind every other window. The province window uses the same corner: while it is open, it covers them.
- A popup is placed once, when it opens. It can still be dragged, which brings it to the front.
- The same popups as for `notice_popup_seconds`: windows that wait for an answer, and the result screens of battles
  and elections, stay where the game puts them.
- Display only: each player of a multiplayer game may choose. 0 leaves the game as it is.

## One size for all popups (for mods)

Two `positionType`s in the mod's `interface/eu3dialog.gui`, inside `guiTypes`; only their `y` is used:

```
positionType = {
	name = "cp_message_popup_size"
	position = { x = 0 y = 325 }
}
positionType = {
	name = "cp_message_popup_text"
	position = { x = 0 y = 83 }
}
```

- `cp_message_popup_size`: the height of every `DefaultPopup`, in pixels. The buttons go to its bottom, and a text
  that does not fit is cut with "...".
- `cp_message_popup_text`: the top of the first line under the banner. Without it the lines start where the game puts
  them.
- The width, the horizontal positions and the fonts are those of the mod's `DefaultPopup`. `CombatStartPopup` keeps
  its own size.
- Without the patch the game ignores both.

Engine side: [re/systems/ui-console.md](re/systems/ui-console.md), "Message popups".

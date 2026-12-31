# `notice_popup_size`

## Source

`patch/src/features/interface/notice_popups/one_size.cpp`, run by `notice_popups.cpp`, shared with
[`notice_popup_seconds`](notice-popup-seconds.md).

## Why

A message popup is as high as its text, so every one has another size. A mod may want them all alike.

## How

Off unless the mod asks for it, with two `positionType`s in its `interface/eu3dialog.gui`, inside `guiTypes`; only
their `y` is used:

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
  its own size. Where the popups open is up to the game.
- A right click on a popup closes it, as its OK does (also with `notice_popup_seconds` alone).
- Display only: each player of a multiplayer game may choose. 0 leaves the game as it is.
- Without the patch the game ignores both.

Engine side: [re/systems/ui-console.md](re/systems/ui-console.md), "Message popups".

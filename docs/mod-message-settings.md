# `mod_message_settings`

## Source

`patch/src/features/interface/mod_message_settings.cpp`; the version is read in `mod_message_settings/version.cpp`.

## Why

A mod can ship its own message settings, `interface/messagetypes.txt`: which messages open a popup, show an icon,
pause or go to the log. But the game saves the player's settings with every message in them
(`messagetypes_custom.txt`, in the mod's `user_dir`), and reads them over the mod's. A player who has that file never
sees what the mod ships or changes later.

## How

The mod marks its file with a comment and raises the number when it wants its settings to be taken again:

```
file_version=5
# cp_message_settings = 1
```

- At startup, a number other than the last one taken makes the mod's settings replace the player's, once. The
  player's file is kept as `messagetypes_custom.old.txt`; the number taken is written to `cp_message_settings.txt`.
  Both are in the mod's `user_dir`.
- What the player changes after that is theirs until the number changes.
- Without the comment nothing happens. Without the patch the game ignores the comment, and the mod's settings reach
  only players who have none saved (or press "Reset defaults").
- The file must have all the message types: it replaces the game's.
- Display only: each player of a multiplayer game may choose.

### Icon instead of popup

`popup = no` and `icon = yes` show a small envelope with a flag at the lower right, one row per category. The
text is its tooltip, a click opens the popup, a right click discards it. It goes after 7 days, and a row keeps 25.
`interesting` is for messages about the player's country and the countries they marked, `default` for the others.

Engine side: [re/systems/ui-console.md](re/systems/ui-console.md), "Message and diplomacy icons".

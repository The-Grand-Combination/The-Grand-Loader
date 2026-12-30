# `notice_popup_seconds`

## Source

`patch/src/features/interface/notice_popups.cpp`.

## Why

The popups with the dark background that only inform (diplomacy between countries, events and decisions of other
countries, a battle that starts) stay until someone clicks them. At high speed, and in multiplayer where nobody
pauses, they pile up over the map.

## How

- Every such popup closes by itself after the configured number of seconds (default 30), counted for each one from
  when it appears. 0 leaves the game as it is.
- The seconds left are shown after the popup's title, as in "The Foreign Ministry reports (23)". No `.gui` file
  changes, so it works with any mod.
- A right click on the popup closes it at once.
- The time only runs while the game is not paused. A popup read during a pause stays.
- It gets the mark its OK button sets, and the game removes it. The camera does not move. No command is sent and
  nothing of the simulation changes: each player of a multiplayer game may use a different value.
- Never closed: anything that waits for an answer (the player's own events, offers from other countries, peace
  offers), and the result screens of battles and elections.
- Which messages open a popup at all is still chosen in the game's message settings.
- Engine side: [re/systems/ui-console.md](re/systems/ui-console.md), "Message popups".

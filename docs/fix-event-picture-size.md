# `fix_event_picture_size`

## Source

`patch/src/features/interface/event_picture.cpp`, `common/src/picture_sprite.cpp`.

## Why

An event's picture (`gfx/pictures/events/`) must be 521 x 203 in the base game. A smaller file comes out cut and
stretched, because the game draws every picture with the frame of its standard one (`GFX_event_no_image`). The window of
province events is narrower than that, so mods that show a picture there had to pad it with transparent pixels.

## How

- A picture that is not wider nor higher than the standard one is drawn at its own size, with its upper left corner where
  the `.gui` puts `event_images`. This holds for every kind of event window.
- A larger picture is drawn as before.
- For province events: save the picture at the size it should have on screen, for example 318 x 138, with no padding. The base
  game's `event_province_window.gui` keeps `event_images` off the screen; a mod must move it into the window.
- Without the patch such a picture is cut and stretched: a mod that ships them needs it.
- Display only: players of a multiplayer game may use different values.
- Engine side: [re/systems/events.md](re/systems/events.md), "Picture".

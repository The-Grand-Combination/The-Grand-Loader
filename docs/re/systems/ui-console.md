# UI, console and rendering odds and ends

Sources: `Engine/engine-structure.md`, `Engine/buttons.md`, `Engine/conclusions.md` in
[maxioten/Victoria2-Reverse-Engineering](https://github.com/maxioten/Victoria2-Reverse-Engineering);
version label from this repo.

## Console

**Commands are a static table.** `g_consoleCommands` holds 60 `CConsoleCommand` entries of 0x4C bytes:
enabled flag, name, up to three aliases, description, handler, argument names (`structs.csv`). **[C]**

- `CConsole_ctor` builds a `vector<CConsoleCommand*>` at console `+0x48`. It fills it through
  `Console_CollectCommands` (EAX = the vector), called at `0x00613845`. **[C]**
- `Console_Dispatch` gets the line as words, looks `words[0]` up with
  `Console_FindCommand` (name or alias, exact case) and calls the handler, cdecl
  `(result*, const vector<std::string>* args)`, with the words after the name. **[C]**
- The result is `{u8 ok; std::string text at +4}`. The dispatcher copies the text and frees the
  handler's, so the handler builds it on the game's heap. **[C]**
- An entry with `enabled = 0` answers "Command available only for developers."; a null handler
  "Console Error - command has missing action.". **[C]**
- `Console_Execute` (`0x00420EB0`) is not the dispatcher but the handler of `debug`, itself a cascade of
  string compares: `debug cb_use <type> <TAG> <TAG>` (prints `can_use.Describe`), `cb_countries`,
  `cb_state`. **[C]**

**Adding a command.** Appending an entry pointer to the vector after `Console_CollectCommands` is all it
takes: lookup, usage line (`Console_CommandUsage`) and the command list read only the vector. The Script
Extender does this (`se_console_commands`, `script_extender/src/game/console.cpp`). Console commands run
on the local machine only; a command that changes the game desyncs multiplayer, as the game's own
cheats do. **[C]** layout, **[I]** multiplayer.

## Fog of war

`fow` toggles `g_fogOfWar` (`0x013F080C`) and mirrors it into `g_renderDevice+0x6BC44`. Setting the flag
alone does not keep fog off. NOP-ing branches in `Render_InitRestore` (`0x0099DA20`) or
`Render_MapFrame` (`0x006592F0`) breaks text/UI or terrain rendering respectively. The condition before
`0x006594B4` is the next thing to understand. No safe patch yet.

## Buttons

| function | |
|---|---|
| `Westernize_OnClick` `0x006DFE80` | C |
| `Westernize_CanClick` `0x00541B90` | C |
| `Play_OnClick` `0x00772300` (SP vs MP not distinguished) | I |

## Version label

`App_ctor` (`0x00633800`) builds `std::string("V2 v3.04", 8)` at `0x00633826`
(`PUSH 8; MOV EDI,0xF; PUSH 0x00E0764C`). The launcher patches the length and the pointer to append its
own text (`launcher/src/version_label.cpp`). The external "Master EXE Mod" instead overwrites the `4`
of the string with `5`, which is why it calls itself v3.05 while targeting this same exe.

## Localisation (2026-10-23)

Found in this repo while building the Script Extender's building map mode. Names and addresses are in
`symbols/` (`Localize`, `Localisation_*`, `StringHashMap_Find`, `RichText_*`, `g_localisation`; struct rows
`CLocalisation`, `LocalisationPair`, `LocalisationVariant`).

- **Storage.** `g_localisation` (a 0x54-byte object) holds a hash table at `+0x48`.
  `StringHashMap_Find` (EAX = table, stack `const std::string* key`, `RET 4`) hashes the key as
  `h = (h + c) * 0x3D` over its bytes, takes bucket `h % [table+4]` from the array at `[table+8]` and walks
  nodes `{pair*, next}`. It returns the pair or 0. **[C]**
- **Pair.** The key `std::string` is at `+0`; the value starts at `+0x1C`: `{owner, vector<variant*>}`
  (vector at value `+4/+8/+0xC`). **[C]**
- **Variant** (0x34 bytes). Four selector ints at `+0..+0xC`, matched by `Localisation_SelectVariant` when a
  value has several **[I]**, then at `+0x10` a parsed rich-text object built by `RichText_Parse`: vectors
  of polymorphic segment objects, cloned through `vt+4` by `RichText_Copy`. **[C]** layout, **[I]**
  segment semantics.
- **There is no plain `std::string` of the text in memory.** Reading variant `+0x10` as a `std::string`
  crashed the game (access violation in a `memcpy` with a garbage size). Code that needs the plain text
  must read the CSV files itself. **[C]**
- **`Localize`** (stdcall `(out, const std::string* key)`, `RET 8`) returns `out = {pair+0x1C, 0, 0, 0}`
  through `Localisation_GetRef` / `Localisation_GetOrInsert` (ESI = key, EDI = localisation; an empty key
  returns localisation `+0x24`). **[C]**
- **Missing key.** `Localisation_GetOrInsert` inserts a new pair (`Localisation_InsertPair`), and `Localize`
  adds a variant parsed from the key text itself (`Localisation_AddVariant`, also used by the CSV loader).
  A missing key is therefore displayed verbatim, and passing any text as the "key" shows that text. **[C]**

Where the plain text comes from, as the Script Extender models it (`script_extender/src/game/localisation.cpp`;
**[I]**, not checked against the game's loader):

1. Each `-mod=<file>.mod` on the command line is read for `path = "mod/X"` and
   `replace_path = "localisation"`.
2. The `localisation/*.csv` files of the mod folders come first, then vanilla's `localisation/` unless a mod
   replaces it (TGC does). Within a folder the files are taken in name order.
3. A mod file with the same file name as a vanilla one replaces it.
4. The first definition of a key wins. Column 2 (after the key) is English.

How the game parses them **[C]** (listing), the order in which mods are searched **[I]**:

- **One buffer.** `WinMain` lists `localisation/*.csv` with `PhysFS_ListFiles`, appends every file to one buffer
  and hands it to `Localisation_Load` (`0x009AD5B0`) once. The files are not parsed separately.
- **Two lists, paired by position.** `Localisation_SplitCsv` (`0x00A5F8C0`) goes line by line: it always adds
  a key (up to the next `;`, wherever that is), but adds a text only when that `;` comes before the line's end.
  `Localisation_ctor` (`0x009ACE40`) then takes key *n* with text *n*.
- **So one line without a `;`, a blank one included, shifts every text after it by one**, in that file and in
  all the files after it, the other mods' too. No error is shown.
- A key that already has a text keeps it: the first definition wins. A `\n` in the text becomes a newline.
- **Mounting.** `Mods_Mount` (`0x009D17B0`) sorts the ticked mods so that one comes after the mods its
  `dependencies` name, mounts each in front of the ones before, and records their `replace_path`s with
  `ReplacePath_Add` (`0x00991EA0`). For a replaced folder `PhysFS_ListFiles` returns only the files of the
  highest mod that replaces it and of the mods above that one.

## Chat (2026-10-17) **[C]**

- **Lines:** the in-game chat list is `chat_list` (`interface/menubar.gui`), lines `chat_entry` (with the
  sender's flag) and `chat_entry_other`. `Chat_OnMessage` (`0x00676E80`, listener of the chat channel)
  builds them; with message+0x24 = 0 it first checks the recipients list (+0x44) against the local
  player (private messages). It indexes the country list with message+0x54 unchecked, so a message
  needs a valid country there.
- **Expiry:** `Chat_ExpireLines` (`0x006784B0`, every frame from `CInGameIdler_Update`) drops the oldest
  line when the list is over its size, or when more than 60 s passed since the last removal
  (`CMP [EBP-4],0x3C` at `0x006784FD`; interface clock at this+0x1978 `vt[0x14]`, last removal at
  this+0xE0, also reset on every frame with an empty list). Lines have no time of their own: one line
  leaves per period, so lines that arrive together stay one, two, three periods. Called once, at
  `0x00655477` with EDI = chat window. Patched by `chat_line_seconds` (per-line timing). **[C]**
- **Line text:** the message's `vt[0x20]` (`ChatMessage` `0x009F3550`, base `0x009F2FF0`) builds the
  shown text from the sender (+0x28), the text (+0x08), the key (+0x58) and the flag at +0x24 (the
  ctor's last argument): no sender gives the text alone, sender with flag 1 gives `sender*> text`,
  flag 0 gives `sender> text`; a key adds ` (key)`. The lag warning passes the host player as sender. **[C]**
- **Messages:** `ChatMessage_ctor` (`0x009F3290`): ECX parts list, EDX sender name, stack (message,
  flag country, key text, text, 1), `RET 0x14`; base constructor `0x009F2A50` (stdcall 5). The chat
  command: `ChatMessageCommand_ctor` (`0x009F4240`, stdcall (command, message, channel, name), vtable
  `0x00E3D100`, execute slot `0x009F4530`). The sender comes from `UI_GetState` (`0x0068B610`, the local
  player, name first), copied by `FUN_0064A460`.

## Message popups (2026-12-25) **[C]**

- Messages are the types of `interface/messagetypes.txt` (`CMessageType`). One with `popup = yes` opens a
  `CMessageDialog<T>` (a `CEU3Dialog`), one class per sender: `CCountry`, `CInGameIdler`, `CMessageHandler`,
  `CEU3Idler`, `CProvince`, `CCancelMissionCommand`, `CExecuteDecisionCommand`, `CSelectEventOptionCommand`,
  `CWar`. Vtables in `globals.csv`.
- **Events of other countries are messages** (`EVENTHAPPENOTHER`, `MAJOREVENTHAPPENOTHER`). `Event_Fire` opens
  an event window for the target country's player only.
- The dialog keeps a copy of the `CMessage` at `+0x6C`; the message's type is at message `+0x20`, dialog `+0x8C`.
  Type `+0x30` selects the window (`interface/eu3dialog.gui`): 0 `DefaultPopup`, 1 `EndOfLandCombatPopup`,
  2 `EndOfNavalCombatPopup`, 3 `ElectionResultPopup`, 4 `CombatStartPopup`. 0 and 4 use the dark
  `SandboxFloaterBackground`.
- Its buttons call the sender's handler (`+0x144`, this at `+0x148`) with the message; when that returns false
  the dialog is marked closed (`+0x64` = 1). The handlers read are the "go to": they move the camera (idler
  vt[0xB4]) or select a unit. `GuiOwner_UpdateDialogs` then deletes it on the next frame.
- The text box `Header` ("The Foreign Ministry reports") is written once, when the dialog is shown (slot 13), so
  the patch can add the seconds left to it.
- With `icon = yes` the dialog belongs to a `CMessageIcon` and joins the list when the icon is clicked (below).
- **Place:** slot 13 (`0x0054B1B0`) ends in `MessagePopup_Show` (`0x0054CC30`; windows 1 and 2 have their own). It
  sizes the background to the text, then moves the window from the `.gui`'s position by a counter that goes from 0
  to 10 (`0x0054F12D`): 10 pixels right and 10 down each. Then window slot `0xB0` puts it behind every window,
  slot `0x2C` in front of them for a `CombatStartPopup`.
- **Order of the windows:** a window's element (`+0x494`) is in the child list of the GUI's root (`gui+0x6B9E0`: head
  `+0xDC`, tail `+0xE0`; element `+0xD4` previous, `+0xD8` next, `+0xE4` parent). The tail is in front. Element slot
  `0x74` adds at the tail, `0x78` at the head, `0x80` takes out.
- **Hiding a window:** it is drawn while its element's `+0x124` is set (window slots `0x20` / `0x24`), which leaves its
  elements as they are. Its buttons must be hidden too, or ENTER presses them.
- **One height:** the patch sets the size of the background (window `+0x248`, its sprite `+0x94`, slot `0x100`) and the
  positions of buttons and lines as `MessagePopup_Show` does, after it. The height comes from a `positionType` of the
  `.gui` files (`docs/notice-popup-size.md`).
- **Right click:** a button tells its observers (list at `+0x54`, slot 4 adds one) through `ObserverList_NotifyRightClick`
  (`0x009EE5D0`), which calls observer slot 9; in a `CButtonObserverGlue` that is the handler at `+0x24`. The patch
  adds one to each popup's background button and marks the dialog closed.
- **Layout of `DefaultPopup`:** widths and x come from the `.gui`; the y of `Line1`..`Line6` is set from the heights of
  the lines before (`popup_textline_dist`, `_two` before `Line2`, + 6), the buttons are put `popup_bottom_button_pos`
  above the end.
- **Patch** `notice_popup_seconds`: the per-frame CALL of `GuiOwner_UpdateDialogs` (`0x006550F6`, ECX = idler, one
  stack argument, RET 4) is redirected, to mark popups of windows 0 and 4 closed after their time.

## Message and diplomacy icons (2026-12-30) **[C]**

Two lists of small icons, each holding a dialog that is already built but hidden:

| | diplomacy icon | message icon |
|---|---|---|
| class | `CDiploIcon` (0x9C bytes) | `CMessageIcon` |
| comes from | offers of other countries that wait for an answer | messages with `icon = yes` |
| place (`interface/menubar.gui`) | `diplomessageicon_start`, `_offset`: a row under the top bar | window `message_icons`: lower right, one row per category |
| picture | `GFX_diplo_message_icons`, 6 frames, by the action's name | `GFX_mailbox_strip`, 2 frames |
| blinks / ends after | 28 / 30 days | 5 / 7 days |
| added by | idler vt[0x64] | idler vt[0x5C] |

- A click shows the dialog and gives it to `GuiOwner_AddDialog`; a right click, or the end of its time, declines it.
- A `CMessageType` has a flag per action: popup `+0x0E`, pause `+0x10`, icon `+0x11`. They do not exclude each other
  in the files; only the settings screen turns the others off. A row keeps 25 icons and drops the oldest.
- `interface/messagetypes.txt` is read first (`0x0063C4AA`), then `messagetypes_custom.txt` of the user folder
  (`0x0063C644`), which wins for every type it has. "Reset defaults" (`0x00674A70`) deletes the second and reads the
  first again.
- **Patch** `mod_message_settings`: the CALL `PHYSFS_exists` before the second read (`0x0063C543`) first deletes the
  player's file when the mod's has a new version (`docs/mod-message-settings.md`).
- `CDiploIcon_ctor` reads the dialog's `+0x68` as a diplomatic action. A `CMessageDialog` has something else there, so
  it cannot be given to idler vt[0x64].

## Text input **[C]**

The window procedure `App_WndProc` (`0x009DFC70`, through the stub `0x009E07F0`; class registered by
`FUN_009DFA30`) passes `WM_CHAR` to the focused widget (window+0x80: `vt[0x34]` takes text, `vt[0x28]`
inserts a character above 13) unless the input manager (`DAT_00F20C38+0xE8`, `vt[0x30]`) refuses it.
Ctrl+V arrives as `WM_CHAR` 0x16 and is dropped; characters sent while Ctrl was held did not reach the
field in a test, so the refusal most likely covers Ctrl **[I]**. The pump calls `DispatchMessageA`
through the import slot `0x00C8A310` (`0x009DF308`, `0x009DF6A9`). `clipboard_paste` posts the clipboard
text as `WM_CHAR` once Ctrl is up.

**In a game window:** `CGui_ProcessEvents` (`0x009A3B40`) gives a key to the focused element (`gui+0xA0`)
first, while it is visible, and to the windows and their shortcuts only when that one does not take it. So
typing in an edit box does not fire shortcuts, and a hidden one does not hold the keyboard. A click gives an
edit box the focus (`EditBox_Focus` `0x009B66A0`, `EditBox_Unfocus` `0x009B66C0`).

## Join dialog and settings **[C]**

- `JoinIpDialog_Open` (`0x00766B80`, title `JOIN_IP_TITLE`) fills the `edit` box with the `lasthost`
  setting; `JoinIpDialog_OnJoin` (`0x00767140`) reads it back, stores it in `lasthost` (`0x00767328`) and
  builds the connection request with port 1638 ([network.md](network.md)).
- `CSettings` (singleton `g_settings` `0x0125B5E0`, `Settings_Get` `0x00475500`): `lastplayer` +0x108,
  `lasthost` +0x124, `serveradress` +0x140, file name +0xC0; tokens 0x27E-0x280 parsed by slot 4
  (`0x00475750`), written by slot 2 (`0x00475AF0`). One `settings.txt` per mod, under
  `Documents\Paradox Interactive\Victoria II\<mod>\`.
- `Settings_Save` (`0x009D7FA0`, settings in ESI) writes the file; callers are four menus, the
  destructor (not reached by a normal exit) and `Lobby_SaveSettings` (`0x0076BA60`), which on entering
  the lobby as a client copies the session's host into `lasthost` and saves. `save_last_ip` saves right
  after Join as well; `join_port` keeps the port in the copied value.

## Views patched by V2DLL

V2DLL (an external DLL mod for the same exe) swaps vtable slots of `CTechnologyView` (`0x00E17FA4`,
slot 11 Update), `CBudgetView` (`0x00E059F0`, slot 10 tooltip), `CProductionView` (`0x00E0FECC`, slot
10), `CPoliticsView` (`0x00E0E458`, slot 10) and `CDecision` (`0x00E29B54`, slot 6). Useful as a list
of extension points; not reproduced here.

## Window, focus and mouse (2026-10-18)

- **Window:** `App_CreateWindow` (`0x009DFA30`, fastcall ECX = app, called once at `0x009DEEBF`) reads
  the graphics settings at app+0xEC (+0x40/+0x44 resolution, +0x4C fullScreen, +0x4D borderless):
  fullScreen gives a WS_POPUP window for an exclusive device; borderless gives a WS_POPUP window at (0,0)
  of the resolution's size with a windowed device; otherwise WS_OVERLAPPEDWINDOW at (30,30). The app
  pointer is `DAT_00F20C38`, the HWND at app+0xD8, the active flag at app+0xF2. **[C]**
- **Focus:** the window procedure (`0x009DFC70`) sets app+0xF2 from WM_ACTIVATE comparing the whole
  wParam (0 / 1 / 2), so an activation with the minimised bit in the high word leaves it unchanged.
  WM_ACTIVATEAPP and WM_SETCURSOR only set the cursor. **[C]**
- **Mouse:** Win32 only (the DirectInput mouse at `0x00A79F20` is never built). Each frame `GetCursorPos`;
  the client position consumers use (mouse vt[0x4C], `0x00A7A970`) is GetCursorPos minus GetWindowRect,
  plus a hard-coded frame in bordered windowed mode (4 px left, SM_CYDLGFRAME + SM_CYCAPTION top: thinner
  than the Windows 10/11 frame, so the top and left 6 px edge bands lie outside the client area). No
  SetCapture, ClipCursor or raw input. **[C]**
- **Edge scroll:** `Camera_Update` (`0x0063F870`; ESI map view, EDI mouse, fifth stack argument = edge
  scroll on) scrolls within 6 px of the view's edges, never checking that the cursor is in the window.
  `CInGameIdler_Update` calls it at `0x00656275` (flag 1, active window) or `0x00656321` (flag 0). **[C]**
- **Device lost (exclusive fullscreen):** `FUN_0099C370`: TestCooperativeLevel, `Sleep(1000)` at
  `0x0099C3D5` on the first failure, then on DEVICENOTRESET releases the tracked resource lists, Resets
  and restores them; a failed Reset retries every frame. **[C]**
- Patched by `borderless_fullscreen` (settings forced before the window is created) and
  `fix_edge_scroll` (the flag cleared at `0x00656275` when the cursor is outside the foreground window;
  vt[0x4C] at `0x00E4397C` replaced by a client-area position; `edge_scroll_lock` clips the cursor).

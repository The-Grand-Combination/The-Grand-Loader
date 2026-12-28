# Checksums

Sources: `Engine/checksum.md` in
[maxioten/Victoria2-Reverse-Engineering](https://github.com/maxioten/Victoria2-Reverse-Engineering).
Patch bytes re-checked on 3.04 here; the file offset in the source was wrong (see below).

## Summary

There are two unrelated checksums.

1. **File checksum** (the one in the main menu, "Checksum is ..."): `HistoryDb_Init` (`0x006377A0`) ->
   `HistoryDb_LoadDirRecursive` (`0x009DA4B0`) -> `File_Checksum` (`0x009DA400`) ->
   `FileStream_ChecksumFletcher` (`0x009939A0`). Fletcher-style over every byte read through PhysFS:
   `s1 = (s1 + b) % 0xFFFF; s2 = (s2 + s1) % 0xFFFF; result = s1 << 16 | s2` (assembled at
   `0x00993A64`, `OR EAX,EBX`). **[C]**
2. **Runtime state checksum**: compared inside `Update_World_and_Advance_Time` ("Checksum: ",
   `0x00E0AA1C`; vector compare `Vector_Equals` `0x0068F340`, mismatch branch at `0x006831A0`).

## The letters and the lobby (2026-11-08)

- `HistoryDb_Init` (`stdcall (context)`, `RET 4`) is called once, from `EU3App_LoadResources`:
  `PUSH EDI; CALL HistoryDb_Init` at `0x0063740D` (`E8 8E 03 00 00`). EDI is the checksum context. **[C]**
- Each file adds its checksum to the int at `context+0x30`: `[ctx+0x30] += File_Checksum(...)`. **[C]**
- `Checksum_ToString` (`0x009DA9A0`, `(context+0x20, std::string* out)`) makes the four letters from
  `v = [ctx+0x2C] + [ctx+0x30]`: `'A' + |v % 26|`, then the same of `v >> 4`, `v >> 8` and `v >> 12`.
  Only the low 16 bits matter, in overlapping groups. **[C]**
- The letters are made when needed, never stored: at the end of `HistoryDb_Init` ("Checksum is "), by
  the menu and save screens (`FUN_007599E0`, `FUN_0076B4B0`, `FUN_00778D40`), and by
  `NetSession_JoinCheckVersion` (`0x00A64130`) for its "Other Version" log line. The refusal itself compares
  the sums, not the letters (next section). **[C]**
- The `CBackEndIdler` counter above increments the same `context+0x30`.
- Patch `build_checksum`: after the `CALL HistoryDb_Init`, it adds a fingerprint of the plugin DLLs and
  their settings to `context+0x30`. Plugin files then count like game files.

## The version message (2026-12-27)

The joining client refuses itself; the host only states its version. **[C]**

1. `MultiplayerMenu_Join` (`0x00765870`) creates the session manager, copies the app's `CVersion` to
   `+0x1C0` and calls `NetSession_JoinCheckVersion` with a limit of 5 seconds, on the same thread.
2. The client connects and sends message `0xD`. `NetSession_Service` answers on the host with message `0x15`
   (case `0xD`; packet made at `0x00A61C90`), then `0x11`.
3. Message `0x15` is the type as a 64-bit number, then the host's `CVersion` as script text (exe sum, file sum,
   version string). The text ends where the packet ends (`length - 8` bytes, `0x00A6441E`).
4. The client parses it and compares all three fields. A difference sets the session state to `0xE`, and the
   menu appends the text `BAD_VERSION` to its log list.

The script lexer skips `#` comments, so a line after the `CVersion` is harmless to a client that does not know
it. **[I]** `build_checksum` uses that: the host's packet carries one comment line, `#TGL1`, with its plugin files
and settings; the client cuts it off the packet, and the menu names the differences.

## Resign -> results -> EXIT changes the checksum

The constructor of `CBackEndIdler` / `CReloadDispatcher` (loads `interface/backend.gui`) increments a
counter in the checksum context on every load:

```asm
005F8262  MOV ECX,[EBP+0x14]
005F8265  MOV EAX,[ECX+0x30]
005F8268  INC EAX              ; 40
005F8269  MOV [ECX+0x30],EAX
```

The constructor is `CBackEndIdler_Ctor` (`0x005F8110`), called by `CInGameIdler_Update` when a game is left; the
context is the application object whose version the join menu compares. **[C]**

Every transition that reloads that screen (resign, results, back to the menu) bumps the value, so a player who
left a game is refused as "Other Version" until the game is restarted. This may be on purpose (what a game leaves
in memory could desynchronise the next one **[?]**), so the patch keeps it and `build_checksum` tells the players
who must restart. The byte that would remove it is `40 -> 90` at `0x005F8268` (patch site `checksum_backend_counter`, original byte
verified). Its **file offset is `0x1F7668`** (`.text` is VA − `0x400C00` in this exe); the source gave
`0x1F8268` (VA − `0x400000`), which would patch the wrong byte.

Forcing the file checksum to 0 (`checksum_file_zero`) and skipping the mismatch branch
(`checksum_mismatch_branch`) did not stop the change: they act on the other system or after the
fact.

## Open questions

1. Whether the checksum is fully stable with the patch, or other fields also change on transitions.
2. The concrete target of the `RESIGN` command (`ResignCommand_Handle` `0x00676500` calls
   `[this+8]->vt[0x114/4]`).
3. Whether the bump is there to force a restart, and what state survives leaving a game.

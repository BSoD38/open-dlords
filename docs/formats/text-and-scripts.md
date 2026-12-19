# Text and script containers

## String table

`D6STRING.DAT`, `iname.dat` (items), `mname.dat` (monsters), `pname.dat` (props), and their
language variants.

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Entry count `n` |
| 4 | `n` × { u32 id, u32 offset } | Index, sorted by ascending id |
| 4 + 8`n` | bytes | NUL-terminated strings |

Offsets are from the start of the file and ascend with the index. Ids are sparse.

## Text pak

`TEXTPAK.000` (books, letters, signs) and, in the Steam release, `QUESTTEXT.PAK`.

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Entry count `n` |
| 4 | `n` × { u32 id, u32 offset, u32 size } | Index |
| 4 + 12`n` | bytes | Texts, back to back |

`size` includes the terminating NUL. The texts use in-band markup that is observed but not
yet confirmed against the original code:

- `%TITLE%` at the start gives the title.
- `@` starts a new paragraph.
- `]` breaks a line.

## NPC pak

`NPCDATA.PAK` and its language variants hold every NPC conversation script: bytecode,
the script's message strings and its conversation keywords.

The Steam release carries two sets: `NPCDATA.PAK` with `npccode/`, revised for that
release, and `DLCEV15_NPCDATA.PAK` with `DLCEV15_npccode/`, which is the DVD set with small
fixes (78 bytes of the pak and two listings differ).

The file starts with a table of { u32 offset, u32 size } slots. There is no count; the first
slot's offset equals the size of the table, so the slot count is that offset divided by 8.
Unused slots have offset 0 and size 0.

With `B = (slot count − 1) / 3` (160 in most files, 150 in the `j`, `m`, `r` variants):

| Slot | Contents |
|---|---|
| 0 | Global keyword list |
| `n` + 1 | Bytecode of script `n` |
| `B` + `n` + 1 | Message list of script `n` |
| 2`B` + `n` + 1 | Keyword list of script `n` |

Scripts are numbered from 1 and match `npccode/CODEFILE.NNN`.

A message or keyword list is:

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | String count `n` |
| 4 | `n` × u32 | Offsets from the start of the slot |
| … | bytes | NUL-terminated strings |

The global keyword list in slot 0 has 5-byte index records instead: { u32 offset, u8 kind }.
`kind` is 3 for every entry of every pak in both releases.

The bytecode itself is not decoded yet. A script's last source line normally compiles to
5 bytes, so the bytecode is 5 bytes longer than the last offset in the matching code file.

## Code file

`npccode/CODEFILE.NNN` is the source listing of script `NNN`, kept as a line table. A
listing only matches the pak it was built with.

The file is a sequence of records until end of file:

| Type | Meaning |
|---|---|
| u32 | Offset into the script's bytecode where this line's code begins |
| u32 | Length `len` of the text, including the NUL |
| `len` bytes | The source line, NUL-terminated, with its original tabs |

Offsets never decrease. Lines that produce no code (labels, `endif`) share the offset of the
next line.

Because every line maps to a bytecode range, these files are the main key to decoding the
script VM: compare each statement with the bytes it compiled to.

The language is line-oriented, for example:

```
if flag(%FLAG_INIT) = (1)
    goto $GREETING.
endif
onact act-talk $TALK.
blurbmsg "Are you just going to stand there, or what?".
setflag(%FLAG_DELAYRETURN)(0).
```

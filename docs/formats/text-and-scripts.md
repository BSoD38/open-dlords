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

A text pak holds longer texts. The Collector's Edition has `TEXTPAK.000` (books, letters, signs, quests). Steam has
`QUESTTEXT.PAK`, which has the texts of books and letters too. The English Steam install has no `TEXTPAK.000`.

| Offset | Type | Meaning |
|---|---|---|
| 0 | u32 | Entry count `n` |
| 4 | `n` × { u32 id, u32 offset, u32 size } | Index |
| 4 + 12`n` | bytes | Texts, back to back |

`size` includes the terminating NUL. The texts contain markup, which [the quest log and the page of an
item](../systems/ui/quests.md#the-markers) read:

- `%TITLE%` at the start of a text gives the title. At the start of a later line, the line is centred.
- `@` starts a new paragraph.
- `]` breaks a line.

## NPC pak

`NPCDATA.PAK` and its language variants hold every NPC conversation script: its bytecode, its message strings and its
conversation keywords.

Steam has two sets of scripts:

- `NPCDATA.PAK` with `npccode/`, which is revised for Steam;
- `DLCEV15_NPCDATA.PAK` with `DLCEV15_npccode/`, which is the Collector's Edition set with small fixes (78 bytes of the
  pak and two listings differ).

The file starts with a table of { u32 offset, u32 size } slots. The file does not store the number of slots. The offset
of the first slot equals the size of the table, so the number of slots is that offset divided by 8. Unused slots have
offset 0 and size 0.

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

The global keyword list in slot 0 has 5-byte index records instead: { u32 offset, u8 kind }. `kind` is 3 for every entry
of every pak in both versions.

The bytecode is described in [npc-script.md](npc-script.md).

## Code file

`npccode/CODEFILE.NNN` is the source listing of script `NNN`, stored as a table of lines. A listing only matches the pak
it was built with.

The file is a sequence of records until end of file:

| Type | Meaning |
|---|---|
| u32 | Offset into the script's bytecode where this line's code begins |
| u32 | Length `len` of the text, including the NUL |
| `len` bytes | The source line, NUL-terminated, with its original tabs |

Offsets never decrease. `endif` produces no code and shares the offset of the next line.

Every line maps to a range of the [bytecode](npc-script.md), so these files show which bytecode each source line becomes.
Label definitions are not listed.

The language is line-oriented, for example:

```
if flag(%FLAG_INIT) = (1)
    goto $GREETING.
endif
onact act-talk $TALK.
blurbmsg "Are you just going to stand there, or what?".
setflag(%FLAG_DELAYRETURN)(0).
```

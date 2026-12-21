# Granny GR2 models and animations

Not decoded yet. This records what a survey of every `.gr2` file shows.

## Survey

- About 4,970 files, 540 MiB on disk, 685 MiB once sections are decompressed.
- 4,964 files are byte-identical between the Collector's Edition and the Steam release and none
  differ. The Collector's Edition has 1 file of its own and the Steam release 10 (sky domes, a test dungeon).
- Meshes, skeletons and textures live in `grn_model/` and `grn_texture/`. Animations are
  separate files named `<Model>_<group>_<action>.gr2`.
- The Collector's Edition ships `granny2.dll` 2.4.0.11; the Steam release ships 2.7.0.6.

## Container

Every file uses the 32-bit little-endian Granny magic and file format revision 6.

| Magic (first 4 bytes) | Header size | Sections | Tag | Files |
|---|---|---|---|---|
| `B8 67 B0 CA` | 440 | 8 | `0x80000010` | 3,765 |
| `B8 67 B0 CA` | 440 | 8 | `0x8000000F` | 680 |
| `B8 67 B0 CA` | 352 | 6 | `0x8000000F` | 520 |
| `29 DE 6C C0` | 440 | 8 | `0x8000001C` | 9 (Steam only) |

Section compression, counted over non-empty sections of the Collector's Edition install:

| Type | Meaning | Sections |
|---|---|---|
| 0 | Stored | 1,963 |
| 1 | Oodle0 | 9,548 |
| 2 | Oodle1 | 4,880 |

No file uses the later BitKnit compressors.

## Plan

The container is self-describing: after decompression and pointer fix-up, a type tree in the
file describes every structure, so one generic walker can read all tag revisions.

1. Parse the header, section table, relocations and marshalling data.
2. Implement Oodle0 and Oodle1 decompression. Both predate the commercial Oodle product and
   are small arithmetic-coder schemes; open implementations of at least Oodle1 exist and
   should be checked for licence compatibility before deciding whether to port or rewrite.
3. Walk the type tree into meshes, skeletons, materials, textures and animation curves.
4. Decode the animation curve formats actually used by these files.

Until step 2 works, a throwaway converter that calls the user's own `granny2.dll` under Wine
can produce decompressed files to test steps 1 and 3 against. The DLL is never redistributed.

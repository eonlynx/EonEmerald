# Time Capsule tooling

Scripts used to generate the committed Time Capsule data. A normal build does
not run these; they are kept for reproducibility.

## `generate_tables.py`

Regenerates `src/data/time_capsule/tables.h` and `src/time_capsule/gb_tables.c`
from the binary tables in `Pokemon-Gen3-to-Gen-X/data` (MIT licensed) and the
species/move availability lists in `pokecrystal` and `pokered`. The generated
files include source checksums and are committed, so builds do not need the
reference repositories.

```sh
python tools/time_capsule/generate_tables.py
python tools/time_capsule/generate_item_map.py
```

`generate_item_map.py` similarly cross-checks `item_gen3_to_12.bin` against the
pokecrystal and pokered item-name lists, producing the Gen I/II conversion maps
and the Crystal item allow list (`gTimeCapsuleGen2ItemValid`).  Gen I trades
reject any held item entirely (Gen I has no held-item slot).
The reference repositories must be next to the repository or inside
`../pokeemerald-expansion/` when the scripts are run.

## `add_npc_to_maps.py`

Adds the Time Capsule attendant object event to every Hoenn
`*_PokemonCenter_2F` map. It is idempotent; it skips maps that already have the
NPC.

```sh
python tools/time_capsule/add_npc_to_maps.py
```

The NPC is placed at `(11, 2)`, elevation 0, immediately to the right of the
existing Direct Corner attendant (`(10, 2)`). It uses
`OBJ_EVENT_GFX_TEALA`, like the other Cable Club attendants, and the shared
script `Common_EventScript_TimeCapsuleAttendant`.

## Debug helpers

`dump_rom.py`, `find_placeholder.py` and `find_text.py` are small read-only
helpers used while debugging compiled map scripts and strings:

```sh
python tools/time_capsule/dump_rom.py <offset_hex> <length>
python tools/time_capsule/find_placeholder.py [stringvar_index]
python tools/time_capsule/find_text.py "text to find"
```

They read `pokeemerald.gba` and `charmap.txt` from the repository root and do
not modify the ROM.

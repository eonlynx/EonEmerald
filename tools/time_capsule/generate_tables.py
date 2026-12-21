#!/usr/bin/env python3
"""
Generate the Time Capsule data tables used by pokeemerald-expansion.

The binary source tables come from Pokemon-Gen3-to-Gen-X (MIT licensed):
  https://github.com/Lorenzooone/Pokemon-Gen3-to-Gen-X

Usage (from the repository root):
    python tools/time_capsule/generate_tables.py

The generated header is committed to the repository, so a normal build does
not need this script or the reference project. Re-run it only when the source
tables or the generator change.
"""

import hashlib
import os
import re
import sys

# Repository root: this file lives in <root>/tools/time_capsule/.
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))


def find_reference_dir(name):
    candidates = [
        os.path.join(ROOT, name),
        os.path.join(ROOT, "..", "pokeemerald-expansion", name),
        os.path.join(ROOT, "..", name),
    ]
    for path in candidates:
        if os.path.isdir(path):
            return os.path.abspath(path)
    sys.exit(
        "Missing reference directory: %s\n"
        "Expected it next to the repository or in ../pokeemerald-expansion/." % name
    )


REF_DIR = find_reference_dir("Pokemon-Gen3-to-Gen-X")
POKECRYSTAL = find_reference_dir("pokecrystal")
POKERED = find_reference_dir("pokered")
SOURCE_DIR = os.path.join(REF_DIR, "data")
OUTPUT_H = os.path.join(ROOT, "src", "data", "time_capsule", "tables.h")
OUTPUT_C = os.path.join(ROOT, "src", "time_capsule", "gb_tables.c")

# name -> source file
TABLES = {
    "gGen1ToNatSpecies": "gen1_to_3_conv_table.bin",
    "gGen3ToGen12TextInt": "text_gen3_to_gen12_int.bin",
    "gGen12ToGen3TextInt": "text_gen12_to_gen3_int.bin",
    "gGen1Types": "pokemon_types_gen1.bin",
    "gGen2GenderKinds": "pokemon_gender.bin",
    "gGen2BaseStats": "pokemon_stats.bin",
    "gGen1BaseStats": "pokemon_stats_gen1.bin",
    "gGen12MovePp": "pokemon_moves_pp.bin",
}


def read_table(filename):
    path = os.path.join(SOURCE_DIR, filename)
    if not os.path.exists(path):
        sys.exit(
            "Missing source table: %s\n"
            "This script expects the Pokemon-Gen3-to-Gen-X reference project "
            "next to the pokeemerald-expansion repository." % path
        )
    with open(path, "rb") as f:
        data = f.read()
    return data, hashlib.sha1(data).hexdigest()


def parse_consts_until(path, stop_prefix):
    """Parse const_def/const/const_skip up to the NUM_* marker in an rgbds file."""
    entries = []
    value = 0
    with open(path, encoding="utf-8") as f:
        for raw in f:
            line = raw.split(";", 1)[0].strip()
            if line.startswith(stop_prefix):
                break
            m = re.match(r"const_def(?:\s+(\d+))?$", line)
            if m:
                value = int(m.group(1)) if m.group(1) is not None else 0
                continue
            m = re.match(r"const\s+([A-Za-z_][A-Za-z0-9_]*)$", line)
            if m:
                entries.append((value, m.group(1)))
                value += 1
                continue
            if line.startswith("const_skip"):
                tokens = line.split()
                value += int(tokens[1], 0) if len(tokens) > 1 else 1
    return entries


def parse_li_names(path, stop_at=None):
    names = []
    with open(path, encoding="utf-8") as f:
        for raw in f:
            if stop_at and stop_at in raw:
                break
            m = re.match(r'^\s*li\s+"([^"]*)"', raw)
            if m:
                names.append(m.group(1))
    return names


def write_array(out, storage, name, data):
    out.write("%s u8 %s[%d] = {\n" % (storage, name, len(data)))
    for i in range(0, len(data), 16):
        chunk = data[i:i + 16]
        out.write("    " + ", ".join("0x%02X" % b for b in chunk) + ",\n")
    out.write("};\n\n")


def main():
    tables = {}
    hashes = {}
    for name, filename in TABLES.items():
        tables[name], hashes[name] = read_table(filename)

    # National (1..251) -> Gen1 internal index. 0 means "not a Gen1 species".
    gen1_to_nat = tables["gGen1ToNatSpecies"]
    nat_to_gen1 = bytearray(252)
    for internal in range(1, 256):
        national = gen1_to_nat[internal]
        if 1 <= national <= 251 and nat_to_gen1[national] == 0:
            nat_to_gen1[national] = internal
    tables["gNatToGen1Species"] = bytes(nat_to_gen1)

    # Availability lists taken from the actual target games.  Species and
    # moves use the same numeric ids as the expansion for Gen I/II; these
    # tables are the source of truth for validation instead of hard-coded
    # ranges/renamed constants.
    pc_species = parse_consts_until(
        os.path.join(POKECRYSTAL, "constants", "pokemon_constants.asm"),
        "DEF NUM_POKEMON")
    gen2_species = bytearray(256)
    for value, name in pc_species:
        if 1 <= value <= 251 and name not in ("EGG", "MISSINGNO"):
            gen2_species[value] = 1

    pr_species = parse_consts_until(
        os.path.join(POKERED, "constants", "pokemon_constants.asm"),
        "DEF NUM_POKEMON_INDEXES")
    gen1_species = bytearray(256)
    for value, name in pr_species:
        if name == "NO_MON" or name == "MON_GHOST" or name.startswith("FOSSIL_"):
            continue
        if "MISSINGNO" in name or not (1 <= value <= 255):
            continue
        gen1_species[value] = 1

    pc_moves = parse_consts_until(
        os.path.join(POKECRYSTAL, "constants", "move_constants.asm"),
        "DEF NUM_ATTACKS")
    gen2_moves = bytearray(256)
    for value, name in pc_moves:
        if 1 <= value <= 255 and name not in ("NO_MOVE", "STRUGGLE"):
            gen2_moves[value] = 1

    pr_moves = parse_consts_until(
        os.path.join(POKERED, "constants", "move_constants.asm"),
        "DEF NUM_ATTACKS")
    gen1_moves = bytearray(256)
    for value, name in pr_moves:
        if 1 <= value <= 255 and name not in ("NO_MOVE", "STRUGGLE"):
            gen1_moves[value] = 1

    for label, arr, expected in (
        ("Gen II species", gen2_species, 251),
        ("Gen I species", gen1_species, 151),
        ("Gen II moves", gen2_moves, 250),
        ("Gen I moves", gen1_moves, 164),
    ):
        if sum(arr) != expected:
            sys.exit("Unexpected %s count: %d (expected %d)" %
                     (label, sum(arr), expected))

    tables["gGen1SpeciesValid"] = bytes(gen1_species)
    tables["gGen2SpeciesValid"] = bytes(gen2_species)
    tables["gGen1MovesValid"] = bytes(gen1_moves)
    tables["gGen2MovesValid"] = bytes(gen2_moves)

    os.makedirs(os.path.dirname(OUTPUT_H), exist_ok=True)
    os.makedirs(os.path.dirname(OUTPUT_C), exist_ok=True)
    all_tables = list(TABLES) + [
        "gNatToGen1Species",
        "gGen1SpeciesValid",
        "gGen2SpeciesValid",
        "gGen1MovesValid",
        "gGen2MovesValid",
    ]

    with open(OUTPUT_H, "w", encoding="utf-8", newline="\n") as out:
        out.write("// AUTO-GENERATED FILE - DO NOT EDIT BY HAND.\n")
        out.write("//\n")
        out.write("// Generated by: tools/time_capsule/generate_tables.py\n")
        out.write("// Run from the repository root:\n")
        out.write("//     python tools/time_capsule/generate_tables.py\n")
        out.write("//\n")
        out.write("// Source: Pokemon-Gen3-to-Gen-X/data/*.bin (MIT license),\n")
        out.write("// https://github.com/Lorenzooone/Pokemon-Gen3-to-Gen-X\n")
        out.write("//\n")
        out.write("// Source file SHA-1 checksums:\n")
        for name, filename in TABLES.items():
            out.write("//   %-40s %s\n" % (filename, hashes[name]))
        out.write("//\n")
        out.write("// Species/move availability lists parsed from:\n")
        out.write("//   pokecrystal/constants/pokemon_constants.asm\n")
        out.write("//   pokecrystal/constants/move_constants.asm\n")
        out.write("//   pokered/constants/pokemon_constants.asm\n")
        out.write("//   pokered/constants/move_constants.asm\n")
        out.write("\n")
        out.write("#ifndef GUARD_TIME_CAPSULE_TABLES_H\n")
        out.write("#define GUARD_TIME_CAPSULE_TABLES_H\n\n")
        out.write('#include "global.h"\n\n')
        for name in all_tables:
            out.write("extern const u8 %s[%d];\n" % (name, len(tables[name])))
        out.write("\n#endif // GUARD_TIME_CAPSULE_TABLES_H\n")

    with open(OUTPUT_C, "w", encoding="utf-8", newline="\n") as out:
        out.write("// AUTO-GENERATED FILE - DO NOT EDIT BY HAND.\n")
        out.write("// Generated by tools/time_capsule/generate_tables.py.\n")
        out.write("// Definitions live here so the tables are emitted once, not in\n")
        out.write("// every translation unit that includes tables.h.\n\n")
        out.write('#include "global.h"\n')
        out.write('#include "../data/time_capsule/tables.h"\n\n')
        for name in all_tables:
            write_array(out, "const", name, tables[name])
        out.write("// End of generated tables.\n")

    print("Wrote %s and %s" % (OUTPUT_H, OUTPUT_C))


if __name__ == "__main__":
    main()

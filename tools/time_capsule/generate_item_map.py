#!/usr/bin/env python3
"""
Generate the Time Capsule Gen I/II <-> Gen III item mapping tables.

The Gen III -> Gen I/II and Gen I/II -> Gen III conversions are taken from
Pokemon-Gen3-to-Gen-X (MIT licensed), exactly like the other generated tables.
The expansion renumbers its items, so the reference tables (indexed by the
official Gen III item id) cannot be used directly.  This script matches the
expansion item names against the official Gen III item names and emits:

  gTimeCapsuleItemToGen2[ITEMS_COUNT]  expansion item -> Gen I/II item (0 = none)
  gTimeCapsuleItemFromGen2[256]        Gen I/II item   -> expansion item (0 = none)

Usage (from the repository root):
    python tools/time_capsule/generate_item_map.py
"""

import os
import re
import struct
import sys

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


REF = find_reference_dir("Pokemon-Gen3-to-Gen-X")
POKECRYSTAL = find_reference_dir("pokecrystal")
POKERED = find_reference_dir("pokered")
CONSTANTS = os.path.join(ROOT, "include", "constants", "items.h")
ITEM_DATA = os.path.join(ROOT, "src", "data", "items.h")
OUTPUT = os.path.join(ROOT, "src", "data", "time_capsule", "item_map.h")

# Names that differ between the reference games and the current expansion.
# reference name -> expansion name
_ALIAS_PAIRS = {
    "Parlyz Heal": "Paralyze Heal",
    "EnergyPowder": "Energy Powder",
    "X Defend": "X Defense",
    "X Special": "X Sp. Atk",
    "Thunderstone": "Thunder Stone",
    "TinyMushroom": "Tiny Mushroom",
    "BrightPowder": "Bright Powder",
    "SilverPowder": "Silver Powder",
    "BlackGlasses": "Black Glasses",
    "NeverMeltIce": "Never-Melt Ice",
    "TwistedSpoon": "Twisted Spoon",
    "Up-Grade": "Upgrade",
    "Stick": "Leek",
    "DeepSeaTooth": "Deep Sea Tooth",
    "DeepSeaScale": "Deep Sea Scale",
    "Max Elixer": "Max Elixir",
    "Elixer": "Elixir",
    # Abbreviated colour names in the Gen II ROM.
    "BLU Apricorn": "Blue Apricorn",
    "YLW Apricorn": "Yellow Apricorn",
    "GRN Apricorn": "Green Apricorn",
    "WHT Apricorn": "White Apricorn",
    "BLK Apricorn": "Black Apricorn",
    "PNK Apricorn": "Pink Apricorn",
    # Renamed key items in the expansion.
    "Itemfinder": "Dowsing Machine",
    "Bicycle": "Bike",
    "Oak's Parcel": "Parcel",
    # Gen II berries and bows were renamed in Gen III.
    "PSNCUREBERRY": "Pecha Berry",
    "PRZCUREBERRY": "Cheri Berry",
    "BURNT BERRY": "Rawst Berry",
    "ICE BERRY": "Aspear Berry",
    "BITTER BERRY": "Persim Berry",
    "MINT BERRY": "Chesto Berry",
    "BERRY": "Oran Berry",
    "GOLD BERRY": "Sitrus Berry",
    "MIRACLEBERRY": "Lum Berry",
    "MYSTERYBERRY": "Leppa Berry",
    "PINK BOW": "Silk Scarf",
    "POLKADOT BOW": "Silk Scarf",
}


def norm(name):
    # Text encoding uses '#' for the POKé glyph.  Ignore spaces, punctuation
    # and case so names such as "Exp.Share" and "Exp. Share" compare equal.
    name = name.replace("\u00e9", "e").replace("\u00c9", "E")
    name = name.replace("\u2019", "'").replace("\u2018", "'")
    name = name.replace("#", "poke")
    name = name.lower()
    name = re.sub(r"[^a-z0-9]", "", name)
    return name


ALIASES = {norm(k): norm(v) for k, v in _ALIAS_PAIRS.items()}


def parse_enum():
    src = open(CONSTANTS, encoding="utf-8").read()
    body = src.split("enum __attribute__((packed)) Item", 1)[1]
    body = body.split("{", 1)[1].split("};", 1)[0]
    body = re.sub(r"//[^\n]*", "", body)
    # Drop preprocessor lines; the TM/HM aliases are macro generated and are
    # handled by name below.
    body = "\n".join(l for l in body.splitlines() if not l.strip().startswith("#"))
    entries = [e.strip() for e in body.split(",") if e.strip()]

    values = {}
    next_value = 0
    for entry in entries:
        m = re.match(r"^([A-Za-z_][A-Za-z0-9_]*)\s*(?:=\s*(.+))?$", entry)
        if not m:
            continue
        name, expr = m.group(1), m.group(2)
        if expr is None:
            value = next_value
        else:
            expr = expr.strip()
            if re.fullmatch(r"0x[0-9A-Fa-f]+|\d+", expr):
                value = int(expr, 0)
            elif expr in values:
                value = values[expr]
            else:
                continue
        values[name] = value
        next_value = value + 1
    return values


def parse_names(values):
    src = open(ITEM_DATA, encoding="utf-8").read()
    names = {}
    for m in re.finditer(r"\[([A-Za-z_][A-Za-z0-9_]*)\]\s*=\s*\{(.*?)\n\s*\},", src, re.S):
        const, block = m.group(1), m.group(2)
        nm = re.search(r'\.name\s*=\s*ITEM_NAME\("((?:[^"\\]|\\.)*)"\)', block)
        if not nm:
            continue
        text = nm.group(1).replace('\\"', '"').replace("\\n", " ")
        if const in values:
            names[values[const]] = text
        else:
            # The TM/HM blocks use macro-generated aliases, but their display
            # name is TMxx / HMxx and the expansion numbers them in order.
            tm = re.fullmatch(r"TM(\d{2})", text)
            hm = re.fullmatch(r"HM(\d{2})", text)
            if tm:
                names[582 + int(tm.group(1)) - 1] = text
            elif hm:
                names[682 + int(hm.group(1)) - 1] = text
    return names


def decode_official_names():
    d = open(os.path.join(REF, "data", "item_names.bin"), "rb").read()
    size_initial = ((d[0] >> 0) & 1) + 1
    size_offsets = ((d[0] >> 1) & 1) + 1
    shift = (d[0] >> 2) & 7
    shift_init = d[0] >> 5
    if size_initial == 1:
        initial = d[1] << shift_init
        pos = 2
    else:
        initial = struct.unpack_from("<H", d, 1)[0] << shift_init
        pos = 4
    count = initial - pos
    if size_offsets == 2:
        count >>= 1

    def offset(i):
        if size_offsets == 1:
            return d[pos + i] << shift
        return struct.unpack_from("<H", d, pos + 2 * i)[0] << shift

    names = []
    for i in range(count):
        start = initial + offset(i)
        end = d.find(b"\0", start)
        names.append(d[start:end].decode("latin-1"))
    return names


def parse_li_names(filename):
    text = open(filename, encoding="utf-8").read()
    return [m.group(1) for m in re.finditer(r'^\s*li\s+"([^"]*)"', text, re.M)]


def main():
    values = parse_enum()
    exp_names = parse_names(values)
    official = decode_official_names()

    exp_by_norm = {}
    for item_id, name in exp_names.items():
        exp_by_norm.setdefault(norm(name), []).append(item_id)

    def find_exp(official_name):
        key = norm(official_name)
        key = ALIASES.get(key, key)
        candidates = exp_by_norm.get(key, [])
        return min(candidates) if candidates else 0

    fwd = open(os.path.join(REF, "data", "item_gen3_to_12.bin"), "rb").read()
    rev_raw = open(os.path.join(REF, "data", "item_gen12_to_3.bin"), "rb").read()
    invalid_held = open(os.path.join(REF, "data", "invalid_held_items.bin"), "rb").read()
    rev = [struct.unpack_from("<H", rev_raw, 2 * i)[0] for i in range(256)]

    def is_valid_held(official_id):
        # is_item_valid() in party_handler.c: official Gen III items above
        # LAST_VALID_GEN_3_ITEM (348) and the invalid_held_items bitmap are
        # not holdable, so convert_item_of_gen3() strips them.
        if official_id > 348:
            return False
        return not (invalid_held[official_id >> 3] & (1 << (official_id & 7)))

    item_count = values.get("ITEMS_COUNT", max(values.values()) + 1)
    to_gen2 = [0] * item_count
    misses = []
    for official_id in range(len(fwd)):
        gen2_item = fwd[official_id]
        if gen2_item in (0, 0xFE, 0xFF):
            continue
        if not is_valid_held(official_id):
            continue
        name = official[official_id]
        exp_id = find_exp(name)
        if not exp_id:
            misses.append((official_id, name))
            continue
        # A few names map to more than one expansion item (aliases); keep the
        # canonical one that is actually a holdable item.
        to_gen2[exp_id] = gen2_item

    from_gen2 = [0] * 256
    for gen2_item in range(256):
        official_id = rev[gen2_item]
        if official_id == 0xFFFF or official_id >= len(official):
            continue
        exp_id = find_exp(official[official_id])
        if exp_id:
            from_gen2[gen2_item] = exp_id
        else:
            misses.append((official_id, official[official_id]))

    # Sanity checks against well-known items (Gen II item ids).
    checks = [
        ("Poke Ball", 5), ("Great Ball", 4), ("Ultra Ball", 2),
        ("Master Ball", 1), ("Potion", 18), ("Antidote", 9),
        ("Full Restore", 14), ("Max Potion", 15), ("Revive", 39),
        ("Rare Candy", 32), ("PP Up", 62), ("Ether", 63),
    ]
    for name, want in checks:
        exp_id = find_exp(name)
        got = to_gen2[exp_id] if exp_id else None
        status = "OK" if got == want else "MISMATCH"
        print("%-14s exp=%-4s gen2=%-4s want=%-4s %s" %
              (name, exp_id, got, want, status))

    # The TM/HM names in the official table are "TM01"..; map them by name.
    # HMs are not holdable, so only apply the mapping when the reference's
    # invalid_held_items bitmap allows it.
    for n in range(1, 51):
        name = "TM%02d" % n
        exp_id = find_exp(name)
        official_id = 288 + n
        if exp_id and is_valid_held(official_id):
            to_gen2[exp_id] = fwd[official_id]
    for n in range(1, 9):
        name = "HM%02d" % n
        exp_id = find_exp(name)
        official_id = 338 + n
        if exp_id and is_valid_held(official_id):
            to_gen2[exp_id] = fwd[official_id]

    # Cross-check against the actual item lists shipped by pokecrystal and
    # pokered.  Besides fixing names that the official Gen III table does not
    # cover (for example the Apricorn Balls, which exist in Crystal but not in
    # Gen III), this produces the mappings and allow lists used by the Time
    # Capsule validation/conversion so only items that really exist in the
    # target generation are accepted.
    placeholders = {"", "?", "?????", "TERU-SAMA"}

    pc_item_names = parse_li_names(os.path.join(POKECRYSTAL, "data", "items", "names.asm"))
    gen2_valid = [0] * item_count
    for idx, ref_name in enumerate(pc_item_names):
        if ref_name in placeholders:
            continue
        exp_id = find_exp(ref_name)
        if not exp_id:
            continue
        gen2_id = idx + 1
        if gen2_id > 0xFF:
            continue
        if to_gen2[exp_id] == 0:
            to_gen2[exp_id] = gen2_id
        if from_gen2[gen2_id] == 0:
            from_gen2[gen2_id] = exp_id
        gen2_valid[exp_id] = 1
    # The official Gen III -> Gen II table is already a subset of pokecrystal:
    # any item it maps is a real Gen II item even if the display name needed an
    # expansion-specific alias.
    for exp_id, gen2_id in enumerate(to_gen2):
        if gen2_id:
            gen2_valid[exp_id] = 1
            if from_gen2[gen2_id] == 0:
                from_gen2[gen2_id] = exp_id

    # pokered item ids: 1..NUM_ITEMS come from the name list (the trailing
    # floor entries start after "assert_list_length NUM_ITEMS"); HMs are
    # $C4..$C8 and TMs $C9..$FA (constants/item_constants.asm).
    pr_names = []
    for line in open(os.path.join(POKERED, "data", "items", "names.asm"), encoding="utf-8"):
        if "assert_list_length NUM_ITEMS" in line:
            break
        m = re.match(r'^\s*li\s+"([^"]*)"', line)
        if m:
            pr_names.append(m.group(1))
    pr_items = [(idx + 1, name) for idx, name in enumerate(pr_names)]
    pr_items += [(0xC4 + n - 1, "HM%02d" % n) for n in range(1, 6)]
    pr_items += [(0xC9 + n - 1, "TM%02d" % n) for n in range(1, 51)]
    to_gen1 = [0] * item_count
    from_gen1 = [0] * 256
    gen1_valid = [0] * item_count
    for gen1_id, ref_name in pr_items:
        if ref_name in placeholders or re.fullmatch(r"\d+F", ref_name):
            continue
        exp_id = find_exp(ref_name)
        if not exp_id or gen1_id > 0xFF:
            continue
        if to_gen1[exp_id] == 0:
            to_gen1[exp_id] = gen1_id
        if from_gen1[gen1_id] == 0:
            from_gen1[gen1_id] = exp_id
        gen1_valid[exp_id] = 1

    print("item_count", item_count)
    print("unmatched official items", len(set(misses)))
    for official_id, name in sorted(set(misses))[:20]:
        print("  miss", official_id, repr(name))

    with open(OUTPUT, "w", encoding="utf-8", newline="\n") as out:
        out.write("// AUTO-GENERATED FILE - DO NOT EDIT BY HAND.\n")
        out.write("// Generated by: tools/time_capsule/generate_item_map.py\n")
        out.write("// Sources: Pokemon-Gen3-to-Gen-X data/item_gen3_to_12.bin,\n")
        out.write("//          data/item_gen12_to_3.bin and data/item_names.bin (MIT),\n")
        out.write("//          plus the expansion's item constants/names.\n\n")
        out.write("#ifndef GUARD_TIME_CAPSULE_ITEM_MAP_H\n")
        out.write("#define GUARD_TIME_CAPSULE_ITEM_MAP_H\n\n")
        out.write("// expansion item id -> Gen I/II item id (0 = cannot be held)\n")
        out.write("static const u8 gTimeCapsuleItemToGen2[ITEMS_COUNT] = {\n")
        for i in range(0, len(to_gen2), 16):
            out.write("    " + ", ".join("0x%02X" % b for b in to_gen2[i:i + 16]) + ",\n")
        out.write("};\n\n")
        out.write("// Gen I/II item id -> expansion item id (0 = no equivalent)\n")
        out.write("static const u16 gTimeCapsuleItemFromGen2[256] = {\n")
        for i in range(0, 256, 8):
            out.write("    " + ", ".join("0x%03X" % b for b in from_gen2[i:i + 8]) + ",\n")
        out.write("};\n\n")
        out.write("// expansion item id -> pokered item id (0 = does not exist in Gen I)\n")
        out.write("static const u8 gTimeCapsuleItemToGen1[ITEMS_COUNT] = {\n")
        for i in range(0, len(to_gen1), 16):
            out.write("    " + ", ".join("0x%02X" % b for b in to_gen1[i:i + 16]) + ",\n")
        out.write("};\n\n")
        out.write("// pokered item id -> expansion item id (0 = no equivalent)\n")
        out.write("static const u16 gTimeCapsuleItemFromGen1[256] = {\n")
        for i in range(0, 256, 8):
            out.write("    " + ", ".join("0x%03X" % b for b in from_gen1[i:i + 8]) + ",\n")
        out.write("};\n\n")
        out.write("// Expansion item ids that exist in pokered / pokecrystal.\n")
        out.write("static const u8 gTimeCapsuleGen1ItemValid[ITEMS_COUNT] = {\n")
        for i in range(0, len(gen1_valid), 16):
            out.write("    " + ", ".join("0x%02X" % b for b in gen1_valid[i:i + 16]) + ",\n")
        out.write("};\n\n")
        out.write("static const u8 gTimeCapsuleGen2ItemValid[ITEMS_COUNT] = {\n")
        for i in range(0, len(gen2_valid), 16):
            out.write("    " + ", ".join("0x%02X" % b for b in gen2_valid[i:i + 16]) + ",\n")
        out.write("};\n\n")
        out.write("#endif // GUARD_TIME_CAPSULE_ITEM_MAP_H\n")

    print("valid items: gen1=%d gen2=%d" %
          (sum(gen1_valid), sum(gen2_valid)))
    print("Wrote", OUTPUT)


if __name__ == "__main__":
    main()

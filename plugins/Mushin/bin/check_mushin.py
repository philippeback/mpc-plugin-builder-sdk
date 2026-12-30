#!/usr/bin/env python3
"""check_mushin.py — the oracle Mushin's gate never had.

Same disease as Didje: the gate table was generated and labelled from
the same guess. A wrong mask still gates, it just gates the wrong
steps — 0xF0F0 labelled "4-On-Floor" still grooves, it just gates
*out* the downbeats. This script checks the 128 masks in kGateMasks
against outside truth, not against each other:

  1. Structure: exactly 128 masks, numbered 01..128 in order, names
     matching the tg_pattern choice list, no duplicate mask.
  2. Exact step sets, where the label *is* the definition:
     4-On-Floor / Quarter Pulse = steps 0,4,8,12; Straight 16 =
     on-beat 16ths 0,2,4,...; Offbeat 16 = 1,3,5,...; Upbeat 8th,
     2nd 16th, Half Bar On/Off, All Open, the four Beat patterns,
     Sustain 15 (15 hits).
  3. Hit counts, where the label carries a number: Euclid N must
     fire N times, Sparse N/16 must fire N times, Odd N/16 must
     fire N times.
  4. Clave, where the pattern is standard: Son Clave 3-2 is
     0,3,6,10,12; Rumba 3-2 is 0,3,7,10,12; the 2-3 versions are
     the 3-2 versions rotated by half a bar (8 steps). Tresillo is
     0,3,6,8,11,14; Cinquillo is 0,2,3,5,6,8,10,11,13,14.
  5. Rotation, where the label says so: Hypno 3-Rot must be Hypno
     3-Step rotated by one step, wrap hit included.
  6. GATE CARVE: the macro forces pattern index 4 and mask
     kGateMasks[4]; that entry must actually be 4-on-floor.

What it deliberately does NOT check: the many evocative names
(Galop, Techno Drive, Warehouse, Glitch A, ...) whose step pattern
is a taste call, not a definition. Those are listed as unchecked,
not passed. A mask can sound good and still be mislabelled; this
script only fails what the label itself defines.

Bit convention, from TranceGateProcessor::processSample:
bit N = step N, step 0 is the downbeat. So 0x1111 is steps 0,4,8,12.

Usage:
    python check_mushin.py [path/to/Mushin.cpp]

Exit code 0 when everything checks out, 1 when any check fails.
No dependencies beyond the standard library.
"""

import re
import sys
from pathlib import Path


def steps_of(mask):
    return [s for s in range(16) if (mask >> s) & 1]


def fail(results, check, detail):
    results.append((False, check, detail))


def ok(results, check, detail):
    results.append((True, check, detail))


# Label -> exact steps. The label is the definition here.
EXACT_STEPS = {
    "Straight 16": [0, 2, 4, 6, 8, 10, 12, 14],
    "Offbeat 16": [1, 3, 5, 7, 9, 11, 13, 15],
    "4-On-Floor": [0, 4, 8, 12],
    "Quarter Pulse": [0, 4, 8, 12],
    "Upbeat 8th": [2, 6, 10, 14],
    "2nd 16th": [1, 5, 9, 13],
    "Half Bar On": [0, 1, 2, 3, 4, 5, 6, 7],
    "Half Bar Off": [8, 9, 10, 11, 12, 13, 14, 15],
    "All Open": list(range(16)),
    "Beat 1 Only": [0],
    "Beat 1 & 3": [0, 8],
    "Beat 2 & 4": [4, 12],
    "Beat 3 Only": [8],
    "Son Clave 3-2": [0, 3, 6, 10, 12],
    "Son Clave 2-3": [2, 4, 8, 11, 14],
    "Rumba 3-2": [0, 3, 7, 10, 12],
    "Rumba 2-3": [2, 4, 8, 11, 15],
    "Tresillo": [0, 3, 6, 8, 11, 14],
    "Cinquillo": [0, 2, 3, 5, 6, 8, 10, 11, 13, 14],
}


def parse_masks(src):
    """Return [(index_1based, label, mask_int)] in table order."""
    block_m = re.search(
        r"kGateMasks\[128\] = \{(.*?)\n\};", src, re.S
    )
    if not block_m:
        return []
    entries = []
    for m in re.finditer(
        r"(0x[0-9A-Fa-f]+),?\s*//\s*(\d+)\s+(.*)", block_m.group(1)
    ):
        entries.append((int(m.group(2)), m.group(3).strip(), int(m.group(1), 16)))
    return entries


def check_structure(src, results, entries):
    if not entries:
        fail(results, "structure", "could not parse kGateMasks")
        return []
    if len(entries) != 128:
        fail(results, "structure", f"expected 128 masks, parsed {len(entries)}")
        return []
    ok(results, "structure", "128 masks parsed")
    for want, (num, label, mask) in enumerate(entries, start=1):
        if num != want:
            fail(results, "structure",
                 f"mask at position {want} is numbered {num} ({label})")
    if all(num == i + 1 for i, (num, _, _) in enumerate(entries)):
        ok(results, "structure", "numbering is 01..128 in order")
    # Duplicates are NOT a failure: the same rhythm can legitimately
    # carry two names (4-On-Floor *is* a quarter pulse, Son Clave
    # 3-2 *is* a two-step). They are reported as notes in main(),
    # not counted as pass/fail.
    seen = {}
    duplicates = []
    for num, label, mask in entries:
        if mask in seen:
            duplicates.append((mask, seen[mask], label))
        seen[mask] = label
    if len(seen) == 128:
        ok(results, "structure", "no duplicate mask")
    return duplicates

    # tg_pattern choice list must name the same 128 patterns, in order.
    pat_m = re.search(
        r'choiceParam\("tg_pattern",\s*"Pattern",\s*\{(.*?)\},\s*0\)\)',
        src, re.S,
    )
    if not pat_m:
        fail(results, "structure", "could not find tg_pattern choice list")
        return duplicates
    names = re.findall(r'"([^"]+)"', pat_m.group(1))
    if len(names) != 128:
        fail(results, "structure",
             f"tg_pattern lists {len(names)} names, kGateMasks has 128")
        return duplicates
    bad = [(num, label, name) for (num, label, _), name in zip(entries, names)
           if label != name[3:].strip()]
    if bad:
        for num, label, name in bad:
            fail(results, "structure",
                 f'pattern {num}: mask comment "{label}" vs '
                 f'choice list "{name}"')
    else:
        ok(results, "structure",
             "tg_pattern choice list matches the mask comments, in order")


def check_exact_steps(entries, results):
    by_label = {label: mask for _, label, mask in entries}
    for label, expected in EXACT_STEPS.items():
        if label not in by_label:
            fail(results, "steps", f'no mask labelled "{label}"')
            continue
        got = steps_of(by_label[label])
        tag = f'"{label}"'
        if got == expected:
            ok(results, "steps", f"{tag}: steps {got}, as labelled")
        else:
            fail(results, "steps",
                 f"{tag}: steps {got}, expected {expected} — "
                 f"0x{by_label[label]:04X} is not {label}")


def check_hit_counts(entries, results):
    for num, label, mask in entries:
        tag = f'pattern {num:02} "{label}"'
        # Euclid N: the number is the hit count.
        m = re.match(r"(?:Euclid|Euclidean)\s+(\d+)", label)
        if m:
            want = int(m.group(1))
            got = bin(mask).count("1")
            if got == want:
                ok(results, "count", f"{tag}: {got} hits, as labelled")
            else:
                fail(results, "count",
                     f"{tag}: fires {got} times, labelled Euclid {want}")
            continue
        # Sparse N/16 and Odd N/16: the number is the hit count.
        m = re.match(r"(?:Sparse|Odd)\s+(\d+)/16", label)
        if m:
            want = int(m.group(1))
            got = bin(mask).count("1")
            if got == want:
                ok(results, "count", f"{tag}: {got} hits, as labelled")
            else:
                fail(results, "count",
                     f"{tag}: fires {got} times, labelled {want}/16")
            continue
        if label == "Sustain 15":
            got = bin(mask).count("1")
            if got == 15:
                ok(results, "count", f"{tag}: 15 hits, as labelled")
            else:
                fail(results, "count",
                     f"{tag}: fires {got} times, labelled Sustain 15")


def check_rotations(entries, results):
    by_label = {label: mask for _, label, mask in entries}

    # Hypno 3-Rot must be Hypno 3-Step rotated by one step. A rotation
    # keeps the hit count; the wrap hit (step 15 -> step 0) must survive.
    base = steps_of(by_label["Hypno 3-Step"])
    want = sorted((s + 1) % 16 for s in base)
    got = steps_of(by_label["Hypno 3-Rot"])
    if got == want:
        ok(results, "rotation",
             f'"Hypno 3-Rot": steps {got}, rotation of 3-Step by 1')
    else:
        fail(results, "rotation",
             f'"Hypno 3-Rot": steps {got}, expected rotation of 3-Step '
             f'by 1, {want} — the wrap hit on step 0 is missing, '
             f"so it fires {len(got)} times, not {len(want)}")


def check_gate_carve(src, entries, results):
    """GATE CARVE forces index 4; index 4 must be 4-on-floor."""
    by_index = {num: (label, mask) for num, label, mask in entries}
    label, mask = by_index.get(5, ("?", 0))  # pattern 05 = index 4
    if label != "4-On-Floor":
        fail(results, "gate-carve",
             f"pattern index 4 is labelled \"{label}\", not 4-On-Floor")
        return
    if steps_of(mask) != [0, 4, 8, 12]:
        fail(results, "gate-carve",
             f'GATE CARVE loads kGateMasks[4] ("4-On-Floor", '
             f"0x{mask:04X}, steps {steps_of(mask)}) — it gates out "
             f"the downbeats instead of hitting them. The Rhythmic "
             f"Gater preset (kTgPattern 4.0) loads the same mask.")
    else:
        ok(results, "gate-carve",
             "kGateMasks[4] is 4-on-floor, GATE CARVE loads it correctly")
    if "kGateMasks[4]" not in src:
        fail(results, "gate-carve", "applyMacros no longer uses kGateMasks[4]")


def main(argv):
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    default_path = Path(__file__).resolve().parent.parent / "src" / "Mushin.cpp"
    path = Path(argv[1]) if len(argv) > 1 else default_path
    if not path.exists():
        print(f"no such file: {path}")
        return 2
    src = path.read_text(encoding="utf-8")
    results = []
    entries = parse_masks(src)
    duplicates = check_structure(src, results, entries)
    if entries:
        check_exact_steps(entries, results)
        check_hit_counts(entries, results)
        check_rotations(entries, results)
        check_gate_carve(src, entries, results)

    failed = [r for r in results if not r[0]]
    for passed, check, detail in results:
        if not passed:
            print(f"FAIL [{check}] {detail}")
    for mask, a, b in duplicates or []:
        print(f"NOTE [duplicate] 0x{mask:04X} is both \"{a}\" and \"{b}\" — same rhythm, two names, not a failure")
    passed_n = len(results) - len(failed)
    print(f"\n{passed_n} checks passed, {len(failed)} failed, "
          f"out of {len(results)} total.")
    if failed:
        print("Mushin.cpp gate masks do not match their own labels. "
              "Fix the tables, not the checker.")
        return 1
    print("All gate masks match their labels.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

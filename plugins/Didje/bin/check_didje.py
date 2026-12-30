#!/usr/bin/env python3
"""check_didje.py — the oracle Didje never had.

Didje's bugs were silent because the tables were generated and labelled
from the same guess: a wrong ratio still toots, a wrong pattern still
grooves. This script checks the tables against outside truth instead:

  1. Toot ratios: every label ("10th", "11th", "12th", "2nd Hoot") must
     equal 2 ** (semitones / 12) for the interval it names.
  2. Phrase hit counts: every comment that claims "N-hit" must fire
     exactly N slaps. A slap fires when accent >= 7 (Didje.cpp:1090,
     stepAcc >= 0.65 with integer accents 0..10).
  3. Phrase shape: the accent/vowel arrays must provide at least as
     many steps as `length` claims, and sniff-mask bits must fall
     inside the cycle.

Usage:
    python check_didje.py [path/to/Didje.cpp]

Exit code 0 when everything checks out, 1 when any check fails.
No dependencies beyond the standard library.
"""

import math
import re
import sys
from pathlib import Path

# Interval label -> semitones. A 10th is an octave + a major 3rd (16),
# an 11th is an octave + a perfect 4th (17), a 12th is an octave + a
# perfect 5th (19), a 2nd is a major 2nd (2). Compound intervals keep
# counting: a "2nd" two octaves up would be a 9th (14) or a 16th (26),
# never 27.
INTERVAL_SEMITONES = {
    "10th": 16,
    "11th": 17,
    "12th": 19,
    "2nd Hoot": 2,
}

# A ratio within half a semitone of the true value passes. 3.000 for a
# 12th (true 2.996) passes; 2.828 for an 11th (true 2.674) does not.
SEMITONE_TOLERANCE = 0.5

SLAP_THRESHOLD = 7  # accent >= 7 <=> stepAcc >= 0.65, Didje.cpp:1090


def fail(results, check, detail):
    results.append((False, check, detail))


def ok(results, check, detail):
    results.append((True, check, detail))


def check_toot_ratios(src, results):
    """kTootRatios[i] must match the interval named in toot_mode."""
    labels_m = re.search(
        r'choiceParam\("toot_mode",\s*"Toot Harm",\s*\{([^}]*)\}',
        src,
    )
    ratios_m = re.search(
        r'kTootRatios\[4\]\s*=\s*\{([^}]*)\}',
        src,
    )
    if not labels_m or not ratios_m:
        fail(results, "toot", "could not find toot_mode labels or kTootRatios")
        return
    labels = re.findall(r'"([^"]+)"', labels_m.group(1))
    ratios = [float(x.strip().rstrip("fF")) for x in ratios_m.group(1).split(",")]
    if len(labels) != len(ratios):
        fail(results, "toot",
             f"{len(labels)} labels vs {len(ratios)} ratios")
        return
    for label, ratio in zip(labels, ratios):
        semis = INTERVAL_SEMITONES.get(label)
        if semis is None:
            fail(results, "toot", f'no semitone rule for label "{label}"')
            continue
        expected = 2.0 ** (semis / 12.0)
        got_semis = 12.0 * math.log2(ratio)
        if abs(got_semis - semis) <= SEMITONE_TOLERANCE:
            ok(results, "toot",
               f'"{label}": {ratio:.3f} = {got_semis:.1f} semitones, '
               f'expected {semis} ({expected:.3f})')
        else:
            fail(results, "toot",
                 f'"{label}": {ratio:.3f} = {got_semis:.1f} semitones, '
                 f'expected {semis} ({expected:.3f}) — '
                 f'that is a {round(got_semis)}-semitone interval, not a {label}')


def parse_phrases(src):
    """Yield (index, name, length, accents, vowels, sniff_mask, comment)."""
    block_m = re.search(
        r'static constexpr PhraseDef kPhrases\[kNumPhrases\] = \{(.*?)\n\};',
        src, re.S,
    )
    if not block_m:
        return []
    phrases = []
    for m in re.finditer(
        r'//\s*(\d+):\s*(.*?)\n\s*\{\s*(\d+),\s*StepCurve::\w+,\s*\{([^}]*)\},\s*\{([^}]*)\},\s*(0x[0-9a-fA-F]+)u\s*\}',
        block_m.group(1),
    ):
        idx = int(m.group(1))
        comment = m.group(2).strip()
        length = int(m.group(3))
        accents = [int(x) for x in m.group(4).split(",") if x.strip()]
        vowels = [int(x) for x in m.group(5).split(",") if x.strip()]
        sniff = int(m.group(6), 16)
        name = comment.split(" — ")[0].split(" - ")[0].strip()
        phrases.append((idx, name, length, accents, vowels, sniff, comment))
    return phrases


def check_phrases(src, results):
    phrases = parse_phrases(src)
    if not phrases:
        fail(results, "phrases", "could not parse kPhrases")
        return
    if len(phrases) != 48:
        fail(results, "phrases", f"expected 48 phrases, parsed {len(phrases)}")
    for idx, name, length, accents, vowels, sniff, comment in phrases:
        tag = f"phrase {idx} \"{name}\""
        # The description follows " — "; the name can contain genre terms
        # like "2-Step" that are not step-count claims.
        desc = comment.split(" — ", 1)[1] if " — " in comment else comment
        before = len(results)
        # 1. Arrays must cover the whole cycle; the rest zero-fills.
        if len(accents) < length:
            fail(results, tag,
                 f"accent array has {len(accents)} steps but length is {length} — "
                 f"steps {len(accents)}..{length - 1} are silent zeros")
        if len(vowels) < length:
            fail(results, tag,
                 f"vowel array has {len(vowels)} steps but length is {length}")
        # 2. Sniff bits must fall inside the cycle.
        stray = [b for b in range(16) if (sniff >> b) & 1 and b >= length]
        if stray:
            fail(results, tag, f"sniffMask sets steps {stray}, outside length {length}")
        # 3. A "N-hit" claim in the description must match the slap count.
        hit_m = re.search(r"(\d+)-hit", desc)
        if hit_m:
            claimed = int(hit_m.group(1))
            slaps = sum(1 for a in accents[:length] if a >= SLAP_THRESHOLD)
            steps = [i for i, a in enumerate(accents[:length]) if a >= SLAP_THRESHOLD]
            if slaps == claimed:
                ok(results, tag, f"{claimed}-hit claim holds, slaps on steps {steps}")
            else:
                fail(results, tag,
                     f'claims {claimed}-hit but fires {slaps} slaps, on steps {steps}')
        # 4. A step-count claim leads the description ("16-step evolving…").
        #    Genre terms ("2-step drum-and-bass") do not.
        step_m = re.match(r"(\d+)-step\b", desc)
        if step_m and int(step_m.group(1)) != length:
            fail(results, tag,
                 f'claims {step_m.group(1)}-step but length is {length}')
        if len(results) == before:
            ok(results, tag, "arrays cover length, sniff mask inside cycle")


def main(argv):
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    default_path = Path(__file__).resolve().parent.parent / "src" / "Didje.cpp"
    path = Path(argv[1]) if len(argv) > 1 else default_path
    if not path.exists():
        print(f"no such file: {path}")
        return 2
    src = path.read_text(encoding="utf-8")
    results = []
    check_toot_ratios(src, results)
    check_phrases(src, results)

    failed = [r for r in results if not r[0]]
    for passed, check, detail in results:
        if not passed:
            print(f"FAIL [{check}] {detail}")
    passed_n = len(results) - len(failed)
    print(f"\n{passed_n} checks passed, {len(failed)} failed, "
          f"out of {len(results)} total.")
    if failed:
        print("Didje.cpp does not match its own labels. Fix the tables, "
              "not the checker.")
        return 1
    print("All tables match their labels.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

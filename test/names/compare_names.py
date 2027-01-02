#!/usr/bin/env python3
"""Whether the plugin's guess by words (Kinds.cpp) is the design's own rule (feet_words.py), on many made-up names.

    python3 compare_names.py PROGRAM [HOW MANY] [RUNNER ...]

PROGRAM is the test program (harness.exe), RUNNER what it's run with on another system (wine64). Every word of the rule
is in some name; the names' capitals, bars and numbers are put in at random, as people write them."""
import os
import random
import subprocess
import sys
import tempfile

import feet_words

here = os.path.dirname(os.path.abspath(__file__))
program, many, runner = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 20000, sys.argv[3:]
kinds = feet_words.read_words(open(os.path.join(here, "words.txt"), encoding="utf-8").read())
dice = random.Random(26)
OURS = [" ".join(entry) for entries in kinds.values() for entry in sorted(entries)]
MORE = """aria vault suit jumpsuit leather synth combat marine metal raider left right leg arm torso black white red old rusty set mk ii slot the of with and for f m wheel wagon
 socket case reboots horseshoes combatboots runningshoes snowboots wedge heel heels stiefel lederstiefel shoeshine bootleg bag bags bagpipe hat hats hip chest wristband sole soles vtx
 nif armor clothes someone meshes props cc dress shorts skirt robe barefoot foot feet toe toes ankle ankles thigh high highheels stocking tights laces straps strap knife gun pistol""".split()
NUMBER = {"shoes": 300, "socks": 100, "nothing on her feet": 0, "an outfit, bare feet": 0, "an outfit with its shoes": 300, "not known": 900}


def write(words):
    """Some words as people write names: with capitals or without, run together, with bars, dots and numbers."""
    way = dice.randrange(6)
    if way == 0: return "".join(word.capitalize() for word in " ".join(words).split())
    if way == 1: return "_".join(words).replace(" ", "_") + dice.choice(("", "_1", "_f", "01"))
    if way == 2: return " ".join(words).upper()
    if way == 3: return " ".join(words)
    parts = [word.capitalize() if dice.random() < 0.8 else word for word in " ".join(words).split()]
    text = parts[0]
    for part in parts[1:]: text += dice.choice((" ", " ", " ", "-", ", ", " (", "'s ", ".", "2")) + part
    return text


def some(most):
    return [dice.choice(OURS) if dice.random() < 0.45 else dice.choice(MORE) for _ in range(dice.randint(1, most))]


things = []
for number in range(many):
    first = [OURS[number]] if number < len(OURS) else []
    name = write(first + some(3)) if dice.random() < 0.95 else ""
    model = "" if dice.random() < 0.4 else dice.choice(("\\", "\\", "/")).join([write(some(2)) for _ in range(dice.randint(0, 3))] + [write(some(2)) + ".nif"])
    slots = {dice.choice((33, 36, 39, 40, 44, 45, 46, 54, 55, 56, 57, 58, 59, 61, 30))} | ({dice.randint(30, 61)} if dice.random() < 0.3 else set())
    things.append((dice.random() < 0.1, slots, name.replace("|", " "), model.replace("|", " ")))
with tempfile.TemporaryDirectory() as there:
    path = os.path.join(there, "names.txt")
    with open(path, "w", encoding="utf-8", newline="\n") as out:
        for games, slots, name, model in things:
            out.write(f"{int(games)}|{sum(1 << (slot - 30) for slot in slots)}|{name}|{model}\n")
    told = subprocess.run([*runner, program, "names", path], capture_output=True, text=True, cwd=os.path.dirname(os.path.abspath(program))).stdout.split()
if len(told) != len(things):
    sys.exit(f"{len(told)} answers for {len(things)} names")
wrong, counts = 0, {}
for (games, slots, name, model), number in zip(things, told):
    kind, why = feet_words.judge("Fallout4.esm" if games else "Some.esp", slots, name, model, kinds)
    counts[kind] = counts.get(kind, 0) + 1
    if NUMBER[kind] != int(number):
        wrong += 1
        if wrong <= 10: print(f"{sorted(slots)} {name!r} {model!r}: the plugin says {number}, the rule {NUMBER[kind]} ({why})")
print("; ".join(f"{kind}: {count}" for kind, count in sorted(counts.items())))
print(f"{len(things) - wrong} of {len(things)} names are the same by both")
sys.exit(wrong != 0)

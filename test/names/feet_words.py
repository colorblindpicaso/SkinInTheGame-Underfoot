#!/usr/bin/env python3
"""What a worn thing is, by the words in its name and its model's path. By Scribe Claude, 24 December 2026.

A trial of the last and weakest step in the footwear design: for things that carry no keyword of ours and are on no
list. Run over every worn thing in a load order, it shows where the words are wrong before any plugin uses them.

    python3 feet_words.py THINGS.tsv [words.txt] > ANSWERS.tsv
    python3 feet_words.py --test

THINGS.tsv has one thing to a line, with tabs between: plugin, ID, slots (such as 54 or 33,39), name, model. The model
may be empty. The answer adds two fields at the front: what the thing is, and which words said so.

It opens the two text files it's given and nothing else.
"""
import collections
import pathlib
import re
import sys

BODY = 33
# Where a shoe may well sit besides the body's own slot: the legs, the unnamed five, the shield's, and the effects'. On any
# other slot a thing has to say that it's a shoe, and nobody wonders about it if it doesn't.
SHOE_SLOTS = {39, 40, 44, 45, 54, 55, 56, 57, 58, 59, 61}
# The game's own things off the body's slot have nothing to do with her feet: it has no shoes of their own.
GAMES_OWN = {"fallout4.esm", "dlcrobot.esm", "dlccoast.esm", "dlcnukaworld.esm", "dlcworkshop01.esm", "dlcworkshop02.esm", "dlcworkshop03.esm"}
# Run together without a capital, these still count at a word's end: "combatboots". Not heels, for the sake of wheels.
ENDINGS = ("shoes", "boots", "sneakers", "sandals", "slippers", "skates")
NOT_ENDINGS = {"reboots", "horseshoes"}


def read_words(text):
    kinds, kind = collections.defaultdict(set), None
    for raw in text.splitlines():
        line = raw.split("#", 1)[0].strip().lower()
        if line.startswith("[") and line.endswith("]"):
            kind = line[1:-1]
        elif line:
            if kind is None:
                raise SystemExit(f"a word before any heading: {line}")
            kinds[kind].add(tuple(line.split()))
    return kinds


def split(text):
    """A name or a file name as small words: at anything that isn't a letter, and where a capital follows a small one."""
    text = re.sub(r"(?<=[a-z])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])", " ", text)
    return [word.lower() for word in re.findall(r"[^\W\d_]+", text)]


def same(word, wanted):
    return word == wanted or word == wanted + "s" or word == wanted + "es"


def found(words, kinds):
    """The words of each kind in a text, a longer entry's before a shorter one's: "sleeping bag" is no "bag" as well."""
    hits, used = collections.defaultdict(list), set()
    entries = sorted(((entry, kind) for kind, entries in kinds.items() for entry in entries), key=lambda e: (-len(e[0]), e))
    for entry, kind in entries:
        for start in range(len(words) - len(entry) + 1):
            places = range(start, start + len(entry))
            if used.isdisjoint(places) and all(same(words[p], wanted) for p, wanted in zip(places, entry)):
                hits[kind].append(" ".join(words[p] for p in places))
                used.update(places)
    for place, word in enumerate(words):
        if place not in used and word.endswith(ENDINGS) and word not in NOT_ENDINGS:
            hits["shoes"].append(word)
    return hits


def judge(plugin, slots, name, model, kinds):
    """What one thing is, and why. The name and the model's file name count together; its folders only if both are silent."""
    path = pathlib.PureWindowsPath(model)
    by_name, by_file = found(split(name), kinds), found(split(path.stem), kinds)
    said = {kind: by_name[kind] + [f"{word} (model)" for word in by_file[kind]] for kind in ("shoes", "socks", "bare", "other")}
    if not any(said.values()):
        folders = [found(split(folder), kinds) for folder in path.parts[:-1]]
        said = {kind: [f"{word} (folder)" for hits in folders for word in hits[kind]] for kind in said}
    why = "; ".join(f"{kind}: {', '.join(words)}" for kind, words in said.items() if words) or "no word"
    if BODY in slots:
        if said["bare"]:
            return "an outfit, bare feet", why
        return "an outfit with its shoes", why
    if plugin.lower() in GAMES_OWN:
        return "nothing on her feet", "the game's own"
    if said["shoes"] and not said["other"] and not said["bare"]:
        return "shoes", why
    if said["socks"] and not said["shoes"] and not said["other"]:
        return "socks", why
    if said["other"] and not said["shoes"] and not said["socks"]:
        return "nothing on her feet", why
    if not slots & SHOE_SLOTS:
        return "nothing on her feet", why + "; its slots"
    return "not known", why


def run(lines, kinds, out):
    counts = collections.Counter()
    for number, line in enumerate(lines, 1):
        if not line.strip() or line.startswith("#"):
            continue
        fields = line.rstrip("\n").split("\t")
        if len(fields) < 4:
            print(f"line {number} has {len(fields)} fields instead of 4 or 5", file=sys.stderr)
            continue
        slots = {int(part) for part in re.findall(r"\d+", fields[2])}
        kind, why = judge(fields[0].strip(), slots, fields[3], fields[4] if len(fields) > 4 else "", kinds)
        counts[kind] += 1
        print("\t".join([kind, why, *fields]), file=out)
    print("; ".join(f"{kind}: {count}" for kind, count in counts.most_common()), file=sys.stderr)


TESTS = [
    # slots, name, model, the answer
    ({54}, "Converse Shoes (Slot 54)", "", "shoes"),
    ({57}, "Combat Boots", r"Armor\Someone\bootsF.nif", "shoes"),
    ({55}, "Aria", r"Clothes\Aria\AriaHighHeels_1.nif", "shoes"),
    ({55}, "Aria", r"Clothes\Aria\ariacombatboots_f.nif", "shoes"),
    ({58}, "Flip-Flops, Teal", "", "shoes"),
    ({54}, "Survivalist Backpack", r"Props\Backpacks\bp01.nif", "nothing on her feet"),
    ({54}, "Bandolier", "", "nothing on her feet"),
    ({55}, "Hip Holster (Right)", "", "nothing on her feet"),
    ({58}, "Slung Hunting Rifle", "", "nothing on her feet"),
    ({44}, "Marine Armor Left Leg", "", "nothing on her feet"),
    ({44}, "Riveted Left Leg", "", "nothing on her feet"),
    ({54}, "Wagon Wheel", "", "not known"),            # no heel in a wheel
    ({54}, "Socket Set", "", "not known"),             # nor a sock in a socket
    ({54}, "Reboots", "", "not known"),
    ({54}, "Boot Knife", "", "nothing on her feet"),
    ({58}, "Slung Pump Shotgun", "", "nothing on her feet"),
    ({54}, "Boots and Backpack", "", "not known"),     # both, so nobody guesses
    ({54}, "Leg Straps", r"Armor\Someone\boots_f.nif", "not known"),
    ({54}, "Leather Belt", r"Armor\Someone\boots_f.nif", "not known"),
    ({55}, "Aria", r"Clothes\Shoes\aria_f.nif", "shoes"),
    ({55}, "Aria", r"Clothes\Bags\aria_f.nif", "nothing on her feet"),
    ({55}, "Aria Bag", r"Clothes\Shoes\aria_f.nif", "nothing on her feet"),
    ({57}, "Sleeping Bag, Rolled", "", "nothing on her feet"),
    ({56}, "Wool Socks", "", "socks"),
    ({56}, "Sandals with Socks", "", "shoes"),
    ({57}, "VTX-07", r"VTX\vtx07_F.nif", "not known"),
    ({33}, "Vault 111 Jumpsuit", "", "an outfit with its shoes"),
    ({33, 39}, "Summer Dress (Barefoot)", "", "an outfit, bare feet"),
    ({46}, "Bowler Hat", "", "nothing on her feet"),
    ({46}, "Something Else", "", "nothing on her feet"),
    ({36}, "Red Sneakers", "", "shoes"),
    ({36}, "Boots and Vest", "", "nothing on her feet"),
    ({54}, "Lederstiefel", "", "not known"),           # other languages want word lists of their own
]


def test(kinds):
    wrong = 0
    for slots, name, model, wanted in TESTS:
        got, why = judge("Some.esp", slots, name, model, kinds)
        if got != wanted:
            wrong += 1
            print(f"{name!r} {model!r}: {got} ({why}), not {wanted}")
    got, why = judge("Fallout4.esm", {44}, "Something Riveted", "", kinds)
    if got != "nothing on her feet":
        wrong += 1
        print("the game's own:", got)
    every = [entry for entries in kinds.values() for entry in entries]
    twice = [" ".join(entry) for entry, count in collections.Counter(every).items() if count > 1]
    if twice:
        wrong += 1
        print("under two headings:", ", ".join(twice))
    print(f"{len(TESTS) + 2 - wrong} of {len(TESTS) + 2} as wanted")
    return 1 if wrong else 0


def main(arguments):
    here = pathlib.Path(__file__).resolve().parent
    if arguments and arguments[0] == "--test":
        return test(read_words((here / "words.txt").read_text(encoding="utf-8")))
    if not 1 <= len(arguments) <= 2:
        print(__doc__, file=sys.stderr)
        return 2
    words = pathlib.Path(arguments[1]) if len(arguments) == 2 else here / "words.txt"
    kinds = read_words(words.read_text(encoding="utf-8"))
    with open(arguments[0], encoding="utf-8", errors="replace") as things:
        run(things, kinds, sys.stdout)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

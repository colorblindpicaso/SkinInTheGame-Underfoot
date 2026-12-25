#!/usr/bin/env python3
"""Lists what runs while Windows loads the plugin's DLL, before any of the plugin's own checks, from the map that the linker
wrote of it: its start-up objects, and a DllMain. None may be the library's. Some of its objects look an address up, and where
there's no sound address file the library ends the game over it, there and then. This goes by each one's name and its file,
so it says whose it is, and not what it calls; and it counts what stands in the tables of what's to run, so that nothing in
them goes without a name here. It also lists the files that the DLL asks Windows for, and what of the C++ runtime's, and lets
none pass that only the newer Visual C++ packages have: without it the plugin wouldn't load.
It runs on any Python from 3.8 on. Usage: early.py <the linker's map>, or early.py test"""
import re, sys

LINE = re.compile(r"\s*[0-9A-Fa-f]{4}:[0-9A-Fa-f]{8}\s+(\S+)\s+[0-9A-Fa-f]{16}\s+(?:f\s+)?(?:i\s+)?(\S.*?)\s*$")
EARLY = re.compile(r"\?\?__E|_GLOBAL__(?:sub_)?I_")  # as Microsoft's compiler names them, and as clang does
WINDOWS = re.compile(r"@W32@REX@@")  # the library's copies of Windows' own constants, which look nothing up
THEIRS = re.compile(r"@(?:RE|REL|REX|F4SE)@@")  # and every other name of its own
RUNTIME = re.compile(r"(?:msvcrt|libcmt)d?:", re.I)  # Microsoft's, which brings a DllMain that does nothing
TABLE = re.compile(r"\s*[0-9A-Fa-f]{4}:[0-9A-Fa-f]{8}\s+([0-9A-Fa-f]{8})H\s+\.CRT\$X([CIL]\w*)\s")  # the tables of what's to run, in parts: C++'s, C's, and what each thread calls
USUAL = {"CA", "CAA", "CZ", "IA", "IAA", "IAC", "IZ", "LA", "LC", "LD", "LZ"}  # the parts that the runtime has for itself
ASKED = re.compile(r":([^\s:]+\.dll)$", re.I)  # the file that an imported name comes from
NEWER = re.compile(r"(?:msvcp140_\w+|concrt140|vcomp140|vccorlib140|\w+140d|ucrtbased)\.dll", re.I)  # Microsoft's, but not in every package of the runtime
SINCE_2019 = "vcruntime140_1.dll"  # what a 64-bit build that catches C++ errors asks for: the packages of 2015 and 2017 lack it
CPP = re.compile(r"(?:msvcp140|vcruntime140(?:_1)?)\.dll", re.I)  # whose functions are listed by name, since each package has more of them than the one before


def bad(name, file):
    """In a file of the library's, all of it is. In one of ours, whatever the library's headers made there, but for Windows' constants."""
    if name == "DllMain":
        return "CommonLib" in file or ":" not in file  # one that's in no library is ours
    return "CommonLib" in file or bool(THEIRS.search(WINDOWS.sub("", name)))


def look(lines, tell=print):
    names, wrong, early, asked, called, entries = 0, 0, set(), set(), {}, 0
    for line in lines:
        one = LINE.match(line)
        if one:
            names += 1
            name, file = one[1], one[2]
            found = ASKED.search(file)
            if found:
                asked.add(found[1].lower())
                if CPP.fullmatch(found[1]):
                    called.setdefault(found[1].lower(), set()).add(re.sub(r"^__imp_", "", name))
            if not (EARLY.match(name) or name == "DllMain"):
                continue
            if name != "DllMain":
                early.add(name)
            wrong += bad(name, file)
            strange = name == "DllMain" and not RUNTIME.match(file)
            tell(f"  {'NOT ALLOWED' if bad(name, file) else 'look here' if strange else 'fine':11}  {name[:120]}  ({file})")
            continue
        part = TABLE.match(line)
        if part and part[2] not in USUAL:
            if part[2][0] == "C":
                entries += int(part[1], 16) // 8
            else:
                tell(f"  {'look here':11}  .CRT$X{part[2]}: something that {'Windows calls as a thread begins' if part[2][0] == 'L' else 'the C runtime calls first of all'}")
    if names < 100 or not early:
        return f"{names} names, {len(early)} start-up objects: this isn't a map that says anything, since the plugin itself has one at least"
    if entries > len(early):
        tell(f"  {'look here':11}  {entries} things stand in C++'s table of what's to run, and only {len(early)} have a name here")
    parts = sorted(one for one in asked if one.startswith("api-ms-win-crt-"))
    files = sorted(asked - set(parts)) + ([f"{len(parts)} parts of the C runtime"] if parts else [])
    tell(f"  it asks for {', '.join(files) or 'no file by its name'}")
    for file, those in sorted(called.items()):
        tell(f"  of {file}: {', '.join(sorted(those))}")
    if SINCE_2019 in asked:
        tell(f"  {'look here':11}  {SINCE_2019} isn't in the Visual C++ packages of 2015 and 2017: the mod's page has to ask for the one of 2015 to 2022")
    newer = sorted(one for one in asked if NEWER.fullmatch(one))
    if newer:
        return f"it asks for {', '.join(newer)}, which an older Visual C++ package doesn't have"
    if wrong:
        return f"{wrong} of what runs that early may not"
    tell(f"{len(early)} start-up objects among {names} names, and none of them the library's")
    return None


def test():
    """Made-up maps: each with a hundred names, the plugin's own log, and one thing more."""
    row = " 0001:000{:05x}       {} 00000001800{:05x} f   {}"
    table = " 0002:000004{:02x} {:08x}H .CRT$X{}                DATA"
    plain = [table.format(0, 8, "CA"), table.format(8, 8, "CU"), table.format(16, 8, "CZ")] + [row.format(i, f"?Name{i}@Guard@@YAXXZ", i, "Guard.obj") for i in range(100)] + [row.format(200, "??__Eg_log@?A0x1234@@YAXXZ", 200, "main.obj")]
    cases = [
        ("nothing more", None, True),
        ("the library's, in its own file", ("??__E?bDisable@ImageSpaceEffectGetHit@RE@@2V?$Relocation@PEA_N@REL@@A@@YAXXZ", "CommonLibF4:Fallout.obj"), False),
        ("a constant of Windows', in the library's own file", ("??__E?FOLDERID_Documents@W32@REX@@3UGUID@12@B@@YAXXZ", "CommonLibF4:REX_W32.obj"), False),
        ("the same, made in ours", ("??__E?FOLDERID_Documents@W32@REX@@3UGUID@12@B@@YAXXZ", "main.obj"), True),
        ("an address that ours looks up", ("??__E?g_slot@?A0x1234@@3V?$Relocation@PEA_K@REL@@A@@YAXXZ", "main.obj"), False),
        ("an address kept with a constant of Windows'", ("??__E?x@W32@REX@@3V?$Relocation@PEA_K@REL@@A@@YAXXZ", "main.obj"), False),
        ("the library's, outside its Windows part", ("??__E?g_all@REX@@3VFModule@1@A@@YAXXZ", "main.obj"), False),
        ("the library's, with no name to go by", ("_GLOBAL__sub_I_IDDB.cpp", "CommonLibF4:IDDB.obj"), False),
        ("the runtime's DllMain", ("DllMain", "MSVCRT:dll_dllmain_stub.obj"), True),
        ("another library's", ("DllMain", "xinput1_4:XINPUT1_4.dll"), True),
        ("one of ours", ("DllMain", "main.obj"), False),
        ("the library's", ("DllMain", "CommonLibF4:Main.obj"), False),
        ("the runtime's own file", ("__imp__Mtx_lock", "msvcprt:MSVCP140.dll"), True),
        ("the one that came in 2019", ("__imp___CxxFrameHandler4", "vcruntime:VCRUNTIME140_1.dll"), True),
        ("a part that only the newer packages have", ("__imp___std_atomic_wait_direct", "msvcprt:MSVCP140_ATOMIC_WAIT.dll"), False),
        ("the debug runtime", ("__imp__malloc_dbg", "ucrtd:ucrtbased.dll"), False),
    ]
    failed = 0

    def check(fine, what):
        nonlocal failed
        failed += not fine
        print(f"  {'pass' if fine else 'FAIL'}  {what}")

    for what, more, fine in cases:
        said = look(plain + ([row.format(300, more[0], 300, more[1])] if more else []), lambda _: None)
        check((said is None) == fine, f"{what}: {said or 'fine'}")
    for what, lines in (("an empty file", []), ("fifty names", plain[-50:]), ("no start-up object", plain[3:100] * 2)):
        said = look(lines, lambda _: None)
        check(said is not None, f"{what}: {said}")
    for what, lines, says in (
        ("a thread's callback that isn't the runtime's is told of", [table.format(24, 8, "LA"), table.format(32, 8, "LB")], ".CRT$XLB"),
        ("and a start-up function of C's", [table.format(24, 8, "IA"), table.format(32, 8, "IU")], ".CRT$XIU"),
        ("and one of C++'s that has no name here", [table.format(24, 8, "CL")], "2 things stand in C++'s table"),
        ("and what it calls of the C++ runtime", [row.format(300, "__imp__Mtx_lock", 300, "msvcprt:MSVCP140.dll"), row.format(301, "_Mtx_unlock", 301, "msvcprt:MSVCP140.dll")], "of msvcp140.dll: _Mtx_lock, _Mtx_unlock"),
        ("and the file that came in 2019", [row.format(300, "__imp___CxxFrameHandler4", 300, "vcruntime:VCRUNTIME140_1.dll")], "look here    vcruntime140_1.dll isn't in"),
    ):
        told = []
        look(lines + plain, told.append)
        check(sum(says in one for one in told) == 1 and sum("look here" in one for one in told) == ("look here" in says or "of C++'s that" in what or ".CRT" in says), what)
    sys.exit(f"{failed} FAILED" if failed else print("ALL PASSED"))


if sys.argv[1] == "test":
    test()
with open(sys.argv[1], encoding="utf-8", errors="replace") as map_file:
    sys.exit(look(map_file))

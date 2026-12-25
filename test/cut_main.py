#!/usr/bin/env python3
"""Cuts out of main.cpp what can be run against a made-up game: all of it but the includes, the
runtime list, the log file and the Script Extender's two entry points. What's left is main.cpp's own
text, line for line. Usage: cut_main.py <main.cpp> <the file to write>"""
import sys

text = open(sys.argv[1], encoding="utf-8").read()


def drop(start, end, what):
    global text
    first = text.find(start)
    last = text.find(end, first)
    if first < 0 or last < 0 or text.count(start) != 1:
        sys.exit(f"cut_main.py: {what} isn't where it was in main.cpp")
    text = text[:first] + text[last:]


drop("// Underfoot: the ground plugin", "namespace\n{", "the head")
drop("\t// The runtimes this build has been made for.", "\tstruct NamedID", "the runtime list")
drop("\t[[nodiscard]] std::optional<std::filesystem::path> DocumentsFolder()", "\t// --- When something breaks.", "the log's opening")
end = text.find("// Read by the Script Extender before any of the plugin's code runs.")
if end < 0:
    sys.exit("cut_main.py: the end isn't where it was in main.cpp")
open(sys.argv[2], "w", encoding="utf-8").write(text[:end])

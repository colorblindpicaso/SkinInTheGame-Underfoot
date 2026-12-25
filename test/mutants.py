#!/usr/bin/env python3
"""Breaks the plugin on purpose, one rule at a time, and runs the tests on each: every one of these has to fail.
A test that passes on a broken plugin tests nothing. Usage: mutants.py <an output folder where build.sh has run> [some words from a fault's name, to plant only those]"""
import os, shutil, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
src = os.path.join(here, "../src") if os.path.isdir(os.path.join(here, "../src")) else os.path.join(here, "../repo/src")
out = os.path.abspath(sys.argv[1])
CC = [sys.executable, "-m", "ziglang", "c++", "-target", "x86_64-windows-gnu", "-std=c++23", "-fms-extensions", "-O1", "-w", "-include", "pre.h"]
MUTANTS = [  # what breaks, the file, the text, what it becomes, the tests to run
    # The rules that need no game
    ("the ground settles at once", "Ground.cpp", "if (held < kSettles || settled", "if (settled", "2"),
    ("what flips goes on counting", "Ground.cpp", "\t\t\theld = Clock::duration::zero();\n", "", "2"),
    ("time in the air counts", "Ground.cpp", "} else if (steady) {", "} else {", "2"),
    ("a time in the air begins it anew", "Ground.cpp", "return false;  // in the air nothing counts, and nothing's lost", "next.reset();\n\t\t\treturn false;", "2"),
    ("a long pause settles it", "Ground.cpp", "Clock::duration::zero(), kLongestStep);", "Clock::duration::zero(), Clock::duration::max());", "2"),
    ("a jump counts from where it began", "Ground.cpp", "fall.top = std::max(fall.top, a_step.height);", "", "3"),
    ("a change of place in the air is a fall", "Ground.cpp", "} else if (leapt) {", "} else if (false) {", "3"),
    ("a change of place at the landing is a fall", "Ground.cpp", "if (leapt || (", "if ((", "3"),
    ("flight ends in a landing", "Ground.cpp", "(a_step.motion != Motion::kOnGround && !Afloat(a_step.motion))", "false", "3"),
    ("a landing doesn't wait to see what it's on", "Ground.cpp", "if (waiting && (a_step.under || fall.intoWater || a_now - landed >= kTouches)) {", "if (waiting) {", "3"),
    ("a landing waits for good", "Ground.cpp", " || a_now - landed >= kTouches)) {", ")) {", "3"),
    ("water is ground", "Ground.cpp", "fall.intoWater = Afloat(a_step.motion);", "fall.intoWater = false;", "3"),
    ("up again too soon, the landing is lost", "Ground.cpp", "\t\t\tif (waiting) {\n\t\t\t\treturn ends(Step{});\n\t\t\t}\n", "\t\t\twaiting = false;\n", "3"),
    # The records
    ("a file's place is where it's found", "Materials.cpp", "places.insert_or_assign(Small(text), index);", "places.insert_or_assign(Small(text), static_cast<std::uint32_t>(i));", "4"),
    ("a file's name counts by its letters' size", "Materials.cpp", "const auto place = places.find(Small(entry.file));", "const auto place = places.find(std::string{ entry.file });", "4"),
    ("a material's parents aren't asked", "Materials.cpp", "for (std::size_t up = 0; up <= kMostParents; ++up) {", "for (std::size_t up = 0; up < 1; ++up) {", "4"),
    ("parents go on for ever", "Materials.cpp", "for (std::size_t up = 0; up <= kMostParents; ++up) {", "for (;;) {", "4"),
    ("anything may be in the list of materials", "Materials.cpp", 'its.name != "BGSMaterialType"', "false", "4"),
    ("anything may be in the list of layers", "Materials.cpp", 'its.name != "BGSCollisionLayer"', "false", "4"),
    ("the last of two with one number counts", "Materials.cpp", "materials.try_emplace(number, material); !fresh", "materials.insert_or_assign(number, material); !fresh", "4"),
    ("a dead body's layer isn't one", "Materials.cpp", 'letters.contains("deadbip") || ', "", "4"),
    ("a list of any length is read", "Materials.cpp", "if (size > a_most) {", "if (false) {", "4"),
    ("the tests' names go before the mod's own", "Globals.cpp", "family = times[0][0] != 0 ? 0 : 1;", "family = times[1][0] != 0 ? 1 : 0;", "5"),
    ("a parent that's no material is followed", "Materials.cpp", "if (step == 0 || !all.contains(step)) {", "if (step == 0) {", "4"),
    ("the first of two globals counts", "Globals.cpp", "all[of][which] = ++times[of][which] == 1 && (flags & kConstant) == 0 ? form : 0;", "if (++times[of][which] == 1 && (flags & kConstant) == 0) { all[of][which] = form; }", "5"),
    ("a constant global is written", "Globals.cpp", " && (flags & kConstant) == 0 ? form", " ? form", "5"),
    ("what was found before is kept", "Globals.cpp", "\t\tfound = {};\n\t\tids = {};\n", "", "5"),
    ("a global isn't looked at again before it's written", "Globals.cpp", "return Still(a_reader, a_image, Index(a_which)) && Memory::Store", "return Has(a_which) && Memory::Store", "5"),
    ("another global where one of ours was will do", "Globals.cpp", " && id == ids[a_which];", ";", "5"),
    ("so will something else with the same number", "Globals.cpp", "a_reader.ClassAt(a_image, at).name == \"TESGlobal\" && a_reader.Load(at + At::kFormID", "a_reader.Load(at + At::kFormID", "5"),
    ("a global that's lost isn't missed", "Underfoot.cpp", "if (!value && shelf.Has(a_which) && broken.empty()) {", "if (false) {", "7"),
    ("one odd thing in the list of globals ends the session", "Globals.cpp", "if (odd * 10 > forms.size()) {", "if (odd != 0) {", "5"),
    ("a list of anything will do for the globals", "Globals.cpp", "if (odd * 10 > forms.size()) {", "if (false) {", "5"),
    ("the tests' globals beside the mod's own go untold", "Globals.cpp", "if (family == 0 && times[1][0] != 0) {", "if (false) {", "5"),
    # Her, and the ground under her
    ("the child guard isn't asked", "Underfoot.cpp", "if (!Cleared(player)) {", "if (false) {", "6"),
    ("the guard is asked once and never again", "Underfoot.cpp", "\t\tauto       answer = asker.Ask(reader, sources.image, a_player);\n", "\t\tif (guard.says == Guard::Says::kClear) {\n\t\t\treturn true;\n\t\t}\n\t\tauto       answer = asker.Ask(reader, sources.image, a_player);\n", "6"),
    ("the pass in which the guard's word changes reads on", "Underfoot.cpp", "\t\t\tguard = std::move(answer);\n\t\t\treturn false;\n", "\t\t\tguard = std::move(answer);\n", "6"),
    ("a child's ground stays as it was", "Underfoot.cpp", "\t\t} else {\n\t\t\tLose();\n\t\t}\n\t\tconst auto stops", "\t\t}\n\t\tconst auto stops", "6"),
    ("her controller may be anything", "Underfoot.cpp", 'if ((whole != "bhkCharProxyController" && whole != "bhkCharRigidBodyController") || (part && *part != its.within)) {', "if (false) {", "6"),
    ("the way to her controller may lead anywhere into it", "Underfoot.cpp", " || (part && *part != its.within)) {", ") {", "6"),
    ("the controller's part has to come first", "Underfoot.cpp", "(part && *part != its.within)", "its.within != 0", "6"),
    ("one bad reading ends the session", "Underfoot.cpp", "if (astray >= kAstray) {", "{", "6"),
    ("nonsense adds up over what makes sense", "Underfoot.cpp", "const auto strayed = std::exchange(astray, Clock::duration::zero());", "const auto strayed = astray;", "6"),
    ("and over the passes that wait for a load", "Underfoot.h", "\t\t\t++minute.paused;\n\t\t\tastray = {};\n", "\t\t\t++minute.paused;\n", "6"),
    ("nonsense counts in a menu too", "Underfoot.cpp", "(a_reading.runs ? step : Clock::duration::zero())", "step", "6"),
    ("a way of moving that there isn't will do", "Underfoot.cpp", "if (motion < 0 || motion > kLastOfAll || a_reading.support > kStands) {", "if (false) {", "6"),
    ("one that has no name here ends the session", "Underfoot.cpp", "motion > kLastOfAll ||", "motion > kLastMotion ||", "6"),
    ("one that has no name here is ground", "Underfoot.cpp", "if (motion > kLastMotion) {", "if (false) {", "6"),
    ("a pass that went wrong goes on to write", "Underfoot.cpp", "if (auto why = stops(); !why.empty()) {\n\t\t\treturn why;  // a pass", "if (auto why = stops(); false) {\n\t\t\treturn why;  // a pass", "6"),
    ("once the ground's global has failed, the numbers are gone on with", "Underfoot.cpp", "\t\tWrite();\n\t\tif (auto why = stops(); !why.empty()) {\n\t\t\treturn why;\n\t\t}\n", "\t\tWrite();\n", "7"),
    ("a global that can't be written is tried for ever", "Underfoot.cpp", "\t\t\tbroken = \"one of our own globals can't be written\";\n", "", "6"),
    ("the materials come before the globals", "Underfoot.cpp", "\t\tif (!problem.empty()) {\n\t\t\tbroken = std::format(\"the game's records", "\t\tif (!problem.empty()) {\n\t\t\tshelf = {};\n\t\t\tbroken = std::format(\"the game's records", "6"),
    ("a body has its material's kind", "Underfoot.cpp", "return catalog.Body(a_layer) || (material && material->landing == Landing::kBody);", "return material && material->landing == Landing::kBody;", "6"),
    ("the log says what a body is made of", "Underfoot.cpp", "\t\tif (Body(a_material, a_layer)) {\n\t\t\treturn \"a body\";\n\t\t}\n", "", "6"),
    ("a body of a strange material is told", "Underfoot.cpp", "if (a_under.held && !a_under.body && !a_under.material", "if (a_under.held && !a_under.material", "6"),
    ("a ramp over stairs is ground whatever it says", "Underfoot.cpp", "if (a_reading.layer == Materials::kStairs && (", "if (false && (", "6"),
    ("no material at all is ground", "Underfoot.cpp", " && (a_reading.material != 0 || a_reading.layer != 0);", ";", "6"),
    ("water counts from the first drop", "Underfoot.cpp", "*under.depth >= kWetDepth)", "*under.depth >= 0.0F)", "6"),
    ("the water's height is taken for the world's", "Underfoot.cpp", "a_reading.water * Ground::kUnitsPerMeter - a_reading.height", "a_reading.water - a_reading.height", "6"),
    ("she who slides isn't on the ground", "Underfoot.cpp", "(a_reading.support == kStands || a_reading.support == kSlides)", "a_reading.support == kStands", "6"),
    ("a global someone else wrote stays", "Underfoot.cpp", "now && *now != value) {", "now && [&] { static float told = -9.0F; return std::exchange(told, value) != value; }()) {", "6"),
    ("a load keeps the ground", "Underfoot.cpp", "\t\twithdrawn.reset();\n\t\tQuiet();\n", "\t\twithdrawn.reset();\n", "6"),
    ("a load forgets nothing of what had settled", "Underfoot.cpp", "\t\tguard = {};\n\t\tplace.reset();\n", "\t\tplace.reset();\n", "6"),
    # Landings
    ("a landing from before a load is offered after it", "Underfoot.cpp", "\t\t\tif (*serial != *seen) {\n\t\t\t\tWithdraw(*seen);\n\t\t\t}\n", "", "7"),
    ("a number is used again once it's withdrawn", "Underfoot.cpp", "last = std::floor(last) + 1.0F;", "last = std::floor(*serial) + 1.0F;", "7"),
    ("a save's numbers that come late aren't minded", "Underfoot.cpp", "highest > last) {", "false) {", "7"),
    ("only the scripts' own of the two is", "Underfoot.cpp", "const auto highest = std::max(a_serial, a_seen);", "const auto highest = a_seen;", "7"),
    ("with nothing to spare", "Underfoot.cpp", "last = highest + kPassedOver;", "last = highest;", "7"),
    ("a landing out of a save is taken for one of this session's", "Underfoot.cpp", "const bool ours = offered && *serial == last;", "const bool ours = offered;", "7"),
    ("the one a save had on offer is used again", "Underfoot.cpp", "\t\t\tlast = std::max({ last, *serial, *seen });\n", "", "7"),
    ("what's withdrawn keeps its height", "Underfoot.cpp", "\t\tSet(Which::kFallUnits, 0.0F);\n", "", "7"),
    ("one that's taken late isn't told", "Underfoot.cpp", "\t\t\twithdrawn = serial;\n", "", "7"),
    ("another world is the same place", "Underfoot.cpp", "return place->world != was->world || ", "return ", "7"),
    ("a room is no place of its own", "Underfoot.cpp", "\t\t\tworld = cell;\n", "", "7"),
    ("every cell is a place of its own", "Underfoot.cpp", "&& world == 0) {\n\t\t\tworld = cell;", ") {\n\t\t\tworld = cell;", "7"),
    ("where she can't be seen is a place", "Underfoot.cpp", "\t\t\tplace->world = was->world;  // between two places she's in none\n", "", "7"),
    ("she goes any way to the side in a pass", "Underfoot.cpp", " || !(std::abs(at[0] - was->x) <= kLongestStride && std::abs(at[1] - was->y) <= kLongestStride);", ";", "7"),
    ("two numbers that differ with nothing on offer are left", "Underfoot.cpp", "if (ours && waited < kWaits) {", "if (waited < kWaits) {", "7"),
    ("a landing nobody takes is on offer for good", "Underfoot.cpp", "if (ours && waited < kWaits) {", "if (ours) {", "7"),
    ("time in a menu counts against it", "Underfoot.cpp", "ran = reading.runs ? step : Clock::duration::zero();", "ran = step;", "7"),
    ("an offer waits for good while she can't be read", "Underfoot.cpp", "auto    ran = step / kUnseen;", "auto    ran = Clock::duration::zero();", "7"),
    ("and that time counts in full, though the game may be paused", "Underfoot.cpp", "auto    ran = step / kUnseen;", "auto    ran = step;", "7"),
    ("a landing whose height couldn't be written is offered", "Underfoot.cpp", "if (unwritten || !shelf.Has(a_which)", "if (!shelf.Has(a_which)", "7"),
    ("a number that was withdrawn before a load is used again after it", "Underfoot.cpp", "\t\twithdrawn.reset();\n\t\tQuiet();\n", "\t\twithdrawn.reset();\n\t\tlast = 0.0F;\n\t\tQuiet();\n", "7"),
    ("or in the next session", "Underfoot.cpp", "\t\tlast += kPassedOver;\n", "", "7"),
    ("a fast fall is taken for a change of place", "Ground.cpp", "std::max(kLongestLeap, kFastestFall * since)", "kLongestLeap", "7"),
    ("she can be put six hundred units lower and it's a fall", "Ground.h", "kLongestLeap = 250.0;", "kLongestLeap = 1000.0;", "7"),
    ("a landing that still waits is forgotten unsaid", "Ground.h", "return falling || waiting; }", "return falling; }", "7"),
    ("the next is offered before the last is taken", "Underfoot.cpp", "} else if (*serial != *seen) {", "} else if (false) {", "7"),
    ("a landing of any height is offered", "Underfoot.cpp", "} else if (counts < *floor) {", "} else if (false) {", "7"),
    ("a ride through the air is a fall", "Underfoot.cpp", "return recorded ? std::clamp(theirs, 0.0F, ours) : ours;", "return ours;", "7"),
    ("the game's own record counts before it has shown that it is one", "Underfoot.cpp", "return recorded ? std::clamp", "return true ? std::clamp", "7"),
    ("a hop shows it", "Underfoot.cpp", "ours >= kLeastToProve && ", "", "7"),
    ("so does a record that's nowhere near", "Underfoot.cpp", " && std::abs(ours - theirs) < ours / 2) {", ") {", "7"),
    ("a record that's no number counts", "Underfoot.cpp", "if (!std::isfinite(theirs)) {", "if (false) {", "7"),
    ("a record from higher up makes a fall longer", "Underfoot.cpp", "std::clamp(theirs, 0.0F, ours)", "std::max(theirs, 0.0F)", "7"),
    ("a landing half written is told as offered", "Underfoot.cpp", "offered = !unwritten;", "offered = true;", "7"),
    ("a long pause allows for a long way", "Ground.cpp", "std::min<Clock::duration>(a_now - std::exchange(last, a_now), kLongestStep)", "a_now - std::exchange(last, a_now)", "3"),
    ("a fall goes on in another controller", "Underfoot.cpp", "\t\t\tfaller.Forget();  // a fall is hers in one controller, from its top to its end\n", "", "7"),
    ("deep water is as hard as its bed", "Underfoot.cpp", "if (afloat || (under.depth && *under.depth >= kBreaksFall)) {", "if (false) {", "7"),
    ("ankle-deep water breaks a fall", "Underfoot.cpp", "*under.depth >= kBreaksFall)", "*under.depth >= kWetDepth)", "7"),
    ("a landing on a body is one on its material", "Underfoot.cpp", "\t\t\t\tunder.landing = Landing::kBody;\n", "\t\t\t\tunder.landing = Landing::kHard;\n", "7"),
    ("the numbers never end", "Underfoot.cpp", "last >= kLastSerial) {", "false) {", "7"),
    # The plugin around it
    ("a bad read isn't caught", "Memory.cpp", "if (fault.code != kAccessViolation && ", "if (", "6"),
    ("a guard page is left without its guard", "Memory.cpp", "VirtualProtect(page, kPageBytes, its.protection | kGuarded, &before) != 0;", "true;", "11"),
    ("the page that Windows names has its guard back wherever it lies", "Memory.cpp", "const bool ours = fault.count >= 2 && fault.touched >= a_at && fault.touched - a_at < a_count;", "const bool ours = fault.count >= 2;", "11"),
    ("so has the one just past what was being read", "Memory.cpp", "fault.touched - a_at < a_count;", "fault.touched - a_at <= a_count;", "11"),
    ("an address that Windows doesn't give is taken for one", "Memory.cpp", "fault.count >= 2 && fault.touched >= a_at", "fault.touched >= a_at", "11"),
    ("what isn't an object of the game's is kept in mind", "Memory.cpp", "return its.name.empty() ? none : classes.emplace", "return classes.emplace", "12"),
    ("one that can't be put back goes untold", "Memory.cpp", "\t\t\t\tg_unguarded.store(true, std::memory_order_release);\n", "", "11"),
    ("the next fault makes the last one forgotten", "Memory.cpp", "\t\ta_code = fault.code;\n", "\t\ta_code = fault.code;\n\t\tg_unguarded.store(false, std::memory_order_release);\n", "11"),
    ("the middle of an object passes for its start", "Memory.cpp", "\t\t\tresult.name += std::format(\"+{:X}\", result.within);\n", "", "11"),
    ("a part of an object is all that the object is", "Memory.cpp", "const bool here = where == result.within;", "const bool here = true;", "11"),
    ("a guard that hasn't proved itself is believed", "Guard.cpp", "if (proof != Proof::kHeld) {", "if (false) {", "6"),
    ("a hole in the list of races is a race that can't be read", "Guard.cpp", "\t\t\tif (race == 0) {\n\t\t\t\tcontinue;  // a hole in the list. The three that count have to be there all the same\n\t\t\t}\n", "", "6"),
    ("a race that isn't there isn't missed", "Guard.cpp", "if (!human || children != kChildRaces.size()) {", "if (!human) {", "6"),
    ("asking takes memory of its own", "Guard.cpp", "std::array<Address, kMostKeywords> keywords;", "std::vector<Address> keywords(kMostKeywords);", "12"),
    ("a pass that found nothing new still writes words", "Underfoot.cpp", "\t\tconst auto from = Clock::now();\n\t\tauto       answer = asker.Ask", "\t\tconst auto from = Clock::now();\n\t\tstatic_cast<void>(Guard::Words(guard));\n\t\tauto       answer = asker.Ask", "12"),
    ("the time that a pass takes isn't kept", "Underfoot.cpp", "\t\t\t\tminute.took += took;\n", "", "12"),
    ("nor the guard's part of it", "Underfoot.cpp", "\t\tminute.guards += Clock::now() - from;\n", "", "12"),
    ("a load doesn't stop it", "main.cpp", "if (!g_loading.load(std::memory_order_acquire)) {\n\t\t\treturn false;", "if (true) {\n\t\t\treturn false;", "9"),
    ("a load that never ends stops it for good", "main.cpp", " < kLongestLoad) {", " < kLongestLoad * 1000) {", "9"),
    ("three minutes are enough for any load", "main.cpp", " < kLongestLoad) {", " < 180s) {", "9"),
    ("after a load that never ended it goes on where it was", "main.cpp", "taken to be\"sv);\n\t\tg_runner->Restart();\n", "taken to be\"sv);\n", "9"),
    ("a message doesn't wait for a pass", "main.cpp", "g_lock.lock(); mine = true;", "mine = g_lock.try_lock() || true;", "9"),
    ("an idle plugin doesn't look up its globals anew", "main.cpp", "\t\t\tg_runner->FindGlobals(handler);\n", "", "9"),
    ("a last line follows the last line", "LogFile.cpp", "if (counts.full.exchange(true) || counts.lines >= g_room.session) {", "if (counts.full.exchange(true)) {", "9"),
    ("a plugin that stops leaves its last ground", "main.cpp", "\t\t\t\tg_runner->Quiet();\n", "", "9"),
    ("a save loaded after that brings it back", "main.cpp", "\t\t\tg_quiet.store(false, std::memory_order_release);\n\t\t\tg_loading", "\t\t\tg_loading", "9"),
    ("the log never ends", "LogFile.cpp", "if (!a_always && counts.lines + 1 >= g_room.session) {", "if (false) {", "9"),
    ("a minute's lines never end", "LogFile.cpp", "if (!a_always && counts.inMinute >= (", "if (false && counts.inMinute >= (", "9"),
    ("an address outside the data section will do", "main.cpp", "if (!found || !g_sources.image.data.Holds(", "if (!found || false && !g_sources.image.data.Holds(", "8"),
    ("an ID that's there twice will do", "main.cpp", " && std::find_if(std::next(entry), a_database.end(), is) == a_database.end()", "", "8"),
    ("an address file cut short will do", "main.cpp", "(size - sizeof(count)) / 16 >= count", "true", "8"),
    ("a fault while it loads goes on to the Script Extender", "main.cpp", 'Safely("while loading"sv, [] { Install(); });', "Install();", "8"),
    ("a fault of another kind while it loads goes on", "main.cpp", "if (Memory::Filter(a_pointers, a_fault) != EXCEPTION_EXECUTE_HANDLER) {\n\t\t\ta_fault = a_code;\n\t\t}\n\t\treturn EXCEPTION_EXECUTE_HANDLER;", "return Memory::Filter(a_pointers, a_fault);", "8"),
    ("a page left without its guard goes untold as it stops", "main.cpp", 'Memory::Unguarded() ? "; and a page was left without its guard" : ""', '""', "8"),
    ("a fault in a pass goes on into the game", "main.cpp", 'Safely("in a pass"sv, [] { PassNow(); });', "PassNow();", "8"),
    ("a pass that broke keeps the lock", "main.cpp", 'Safely("in a pass"sv, [] { PassNow(); });\n\t\tg_lock.unlock();\n', 'Safely("in a pass"sv, [] { PassNow(); });\n\t\tif (!g_idle) {\n\t\t\tg_lock.unlock();\n\t\t}\n', "8"),
    ("a fault in a message goes on into the Script Extender", "main.cpp", "Safely(kWhere, [&] { Take(*a_message); });", "Take(*a_message);", "8"),
    ("the line that says something broke has no net of its own", "main.cpp", "static_cast<void>(FaultIn([&] {", "static_cast<void>([](const auto& a_work) { a_work(); return 0UL; }([&] {", "8"),
    ("the stack's own guard isn't asked for", "main.cpp", "if (fault == kStackOverflow && _resetstkoflw() == 0) {", "if (false) {", "8"),
    ("nor told of when it's gone", "main.cpp", "\t\t\t\tg_stackOpen = true;\n", "", "8"),
    ("a load that failed is told as one that didn't", "main.cpp", "a_message.data ? \"the save has loaded\"sv", "true ? \"the save has loaded\"sv", "9"),
    ("a busy minute leaves no room for the guard's lines", "LogFile.cpp", "a_line.contains(g_room.words) ? g_room.minute : g_room.minute - g_room.kept", "g_room.minute", "9"),
    ("the address file isn't held open", "main.cpp", "\t\treturn whole ? std::optional{ std::move(file) } : std::nullopt;", "\t\tfile.close();\n\t\treturn whole ? std::optional{ std::move(file) } : std::nullopt;", "8"),
    ("two passes at once", "main.cpp", " || !g_lock.try_lock()) {", ") {", "10"),
]
MUTANTS = [one for one in MUTANTS if len(sys.argv) < 3 or sys.argv[2] in one[0]]


def run(cmd, **more):
    return subprocess.run(cmd, cwd=here, capture_output=True, text=True, errors="replace", **more)


env = dict(os.environ, LC_ALL="C.UTF-8", WINEARCH="win64", WINEPREFIX=os.path.join(out, "prefix"), WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree=;mshtml=;winedbg.exe=d", XDG_RUNTIME_DIR=os.environ.get("XDG_RUNTIME_DIR", f"/run/user/{os.getuid()}"))
wine = shutil.which("wine64") or "/usr/lib/wine/wine64"
work = tempfile.mkdtemp(dir=out)
parts = ["Globals", "Ground", "Guard", "LogFile", "Materials", "Memory", "Underfoot"]


def compile_one(source, target, sources, cut):
    done = run(CC + ["-I.", f"-I{sources}", f"-I{cut}", "-c", source, "-o", target])
    return done.returncode == 0, done.stderr


for name in parts:
    ok, why = compile_one(f"{src}/{name}.cpp", f"{work}/{name}.o", src, out)
    assert ok, why
for name in ("harness", "loader_win", "bad_write"):
    ok, why = compile_one(f"{name}.cpp", f"{work}/{name}.o", src, out)
    assert ok, why

# Nothing is planted while the unbroken plugin fails: every fault would be "caught" by that, whatever it is.
for task in sorted({one[4] for one in MUTANTS}, key=int):
    said = subprocess.run([wine, "harness.exe", task], cwd=out, capture_output=True, text=True, errors="replace", env=env, timeout=600)
    if "CHECKS PASSED" not in said.stdout:
        why = next((line.strip() for line in said.stdout.splitlines() if "  FAIL" in line), "it stopped")
        sys.exit(f"the unbroken plugin fails already (test {task}): {why[:200]}")
missed = 0
for number, (what, file, old, new, tests) in enumerate(MUTANTS, 1):
    folder = f"{work}/m{number}"
    shutil.copytree(src, folder)
    text = open(f"{folder}/{file}", encoding="utf-8").read()
    if text.count(old) != 1:
        print(f"  ????  {what}: its text is there {text.count(old)} times")
        missed += 1
        continue
    open(f"{folder}/{file}", "w", encoding="utf-8").write(text.replace(old, new))
    objects = {name: f"{work}/{name}.o" for name in parts + ["harness", "loader_win", "bad_write"]}
    if file == "main.cpp":
        run([sys.executable, "cut_main.py", f"{folder}/main.cpp", f"{folder}/main_cut.inl"], check=True)
        objects["harness"] = f"{folder}/harness.o"
        ok, why = compile_one("harness.cpp", objects["harness"], folder, folder)
    elif file.endswith(".h"):
        for name in parts + ["harness"]:
            objects[name] = f"{folder}/{name}.o"
            ok, why = compile_one(f"{folder}/{name}.cpp" if name in parts else "harness.cpp", objects[name], folder, out)
            if not ok:
                break
    else:
        objects[file[:-4]] = f"{folder}/changed.o"
        ok, why = compile_one(f"{folder}/{file}", objects[file[:-4]], folder, out)
    if not ok:
        print(f"  ????  {what}: it doesn't compile: {why[:300]}")
        missed += 1
        continue
    linked = run(CC[:8] + list(objects.values()) + ["stand_in.rc", "-o", f"{folder}/harness.exe", "-lole32", "-lshell32", "-luuid"])
    assert linked.returncode == 0, linked.stderr
    try:
        said = subprocess.run([wine, "harness.exe", tests], cwd=folder, capture_output=True, text=True, errors="replace", env=env, timeout=240)
        caught = "ALL" not in said.stdout or said.returncode != 0
        how = next((line.strip()[6:150] for line in said.stdout.splitlines() if "  FAIL" in line), "it stopped" if caught else "")
    except subprocess.TimeoutExpired:
        caught, how = True, "it never came back"
    missed += not caught
    print(f"  {'caught' if caught else 'MISSED'}  {what} (test {tests}){': ' + how if how else ''}", flush=True)
    shutil.rmtree(folder)
print(f"{len(MUTANTS) - missed} of {len(MUTANTS)} caught")
shutil.rmtree(work)
sys.exit(missed != 0)

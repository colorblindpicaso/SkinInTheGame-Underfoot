// Runs Underfoot outside the game: the rules that settle the ground and measure a fall, the records it
// reads them by, and all of it together against a made-up game's memory (game.h). Every rule it's
// meant to keep is broken on purpose at least once (mutants.py).
#include "game.h"
#include "fault.h"

#include <cstdio>
#include <cstdlib>
#include <new>
#include <map>
#include <random>
#include <set>
#include <thread>

using namespace std::literals;
using Ground::Clock;
using Ground::Faller;
using Ground::Kind;
using Ground::Landing;
using Ground::Motion;

// A page of memory (loader_win.cpp): 0 is one to read and write, 1 one to read, and 2 one with a guard on it.
void* TakePage();
int   PageIs(const void* a_page);
void  MakePage(void* a_page, int a_how);

static int  g_failures = 0;
static int  g_passes = 0;
static void Check(bool a_ok, const std::string& a_what)
{
	std::printf("  %s  %s\n", a_ok ? "pass" : "FAIL", a_what.c_str());
	++(a_ok ? g_passes : g_failures);
}

struct Log
{
	std::vector<std::string> lines;
	Materials::Teller        tell = [this](std::string_view a_line) { lines.emplace_back(a_line); };
	bool                     Has(std::string_view a_text) const { return std::ranges::any_of(lines, [&](const std::string& a_line) { return a_line.contains(a_text); }); }
	std::string              Last(std::string_view a_start) const
	{
		for (auto at = lines.rbegin(); at != lines.rend(); ++at) {
			if (at->starts_with(a_start)) {
				return *at;
			}
		}
		return "(no such line)";
	}
	std::size_t Count(std::string_view a_text) const { return static_cast<std::size_t>(std::ranges::count_if(lines, [&](const std::string& a_line) { return a_line.contains(a_text); })); }
};

// --- What needs no game.

static void TestTable()
{
	std::printf("TEST 1. The table: 156 materials, and what each is to her feet\n");
	const auto row = [](std::string_view a_name) { return std::ranges::find(MaterialTable::kEntries, a_name, &MaterialTable::Entry::editorID); };
	std::set<std::pair<std::string_view, std::uint32_t>> ids;
	bool                                                 sane = true;
	for (const auto& entry : MaterialTable::kEntries) {
		sane = sane && ids.emplace(entry.file, entry.localID).second && entry.group >= 0 && entry.group <= 5 && entry.landing <= 5 && entry.landing != 4 && entry.localID != 0 && entry.localID < 0x1000000;
	}
	Check(std::size(MaterialTable::kEntries) == 156 && sane, "every row has its own ID, a group and a landing");
	// Some of each landing class, by name, as the design has them.
	const std::map<std::uint32_t, std::vector<std::string_view>> ruled{
		{ 0, { "MaterialStoneConcrete", "MaterialStoneBrick", "MaterialGroundTileVinyl", "Material_Glass", "MaterialDirtSnowIce", "MaterialMetalStairs", "MaterialSubwayGate", "MaterialMetalVertibirdChassisLarge", "MaterialBodyBone", "Material_Other" } },
		{ 1, { "Material_Wood", "MaterialWoodStairs", "MaterialWoodCrate", "MaterialMetalBarrel", "MaterialMetalSign", "MaterialMetalChairFolding", "MaterialMetalShoppingCart", "MaterialPlasticTrafficCone", "MaterialDirtGravel", "MaterialClothCarpet" } },
		{ 2, { "Material_Dirt", "MaterialGrass", "MaterialGroundDirtLeaves", "MaterialGroundGrassBush", "MaterialDirtlSand", "MaterialDirtSandSandbag", "MaterialDirtSnow", "MaterialDirtMud", "MaterialWaterPuddle", "MaterialMetalAuto", "MaterialPaperBoxCardboard", "MaterialRubberTire", "MaterialOtherBasket", "Material_Organic", "MaterialInsectFloor" } },
		{ 3, { "MaterialClothCushion", "Material_Cloth" } },
		{ 5, { "Material_Actor", "MaterialActorSkin", "MaterialActorSkinSmall", "MaterialActorMetalArmoredPower", "MaterialActorSkeleton" } }
	};
	for (const auto& [landing, names] : ruled) {
		const bool right = std::ranges::all_of(names, [&](std::string_view a_name) { return row(a_name) != std::end(MaterialTable::kEntries) && row(a_name)->landing == landing; });
		Check(right, std::format("{}: {} of them as the design has them", Ground::NameOf(static_cast<Landing>(landing)), names.size()));
	}
	const bool wood = std::ranges::all_of(MaterialTable::kEntries, [](const MaterialTable::Entry& a_entry) { return a_entry.group != 2 || a_entry.landing == 1; });
	const bool bodies = std::ranges::all_of(MaterialTable::kEntries, [](const MaterialTable::Entry& a_entry) { return (a_entry.landing == 5) == (a_entry.editorID.starts_with("MaterialActor") || a_entry.editorID == "Material_Actor"); });
	Check(wood && bodies, "wood of every kind gives, and nothing but an actor's own materials is a body");
}

// Passes ten milliseconds apart, unless a test says otherwise.
struct Steps
{
	Clock::time_point now = Clock::time_point{} + 1h;
	Ground::Settler   settler;
	int               Feed(std::optional<Kind> a_kind, int a_many, std::chrono::milliseconds a_step = 10ms)  // how many passes it took to settle, or -1
	{
		int at = -1;
		for (int i = 0; i < a_many; ++i) {
			now += a_step;
			if (settler.Feed(a_kind, now) && at < 0) {
				at = i + 1;
			}
		}
		return at;
	}
};

static void TestSettling()
{
	std::printf("TEST 2. The ground settles\n");
	{
		Steps s;
		Check(s.settler.Settled() == Kind::kNone, "no reading at first");
		const auto took = s.Feed(Kind::kStone, 60);
		Check(took == 26 && s.settler.Settled() == Kind::kStone, std::format("a quarter of a second on stone, and it's stone: {} passes", took));
		Check(s.Feed(Kind::kStone, 200) == -1, "and it's said once");
		Check(s.Feed(Kind::kWood, 25) == -1 && s.settler.Settled() == Kind::kStone, "a little less on wood, and it's still stone");
		Check(s.Feed(Kind::kWood, 1) == 1 && s.settler.Settled() == Kind::kWood, "a little more, and it's wood");
	}
	{
		Steps s;
		s.Feed(Kind::kWood, 60);
		bool settled = false;
		for (int i = 0; i < 300; ++i) {  // a door's threshold, as a log from the game has it
			settled |= s.Feed(i % 2 == 0 ? Kind::kMetal : Kind::kStone, 2 + i % 3) >= 0;
		}
		Check(!settled && s.settler.Settled() == Kind::kWood, "a threshold that flips every few hundredths of a second for nine seconds: nothing");
	}
	{
		Steps s;
		s.Feed(Kind::kStone, 60);
		s.Feed(Kind::kWood, 15);
		Check(s.Feed(std::nullopt, 500) == -1 && s.settler.Settled() == Kind::kStone, "five seconds in the air change nothing");
		const auto took = s.Feed(Kind::kWood, 60);
		Check(took == 12, std::format("and what had begun goes on where it was: {} passes more", took));
	}
	{
		Steps s;
		s.Feed(Kind::kStone, 2);
		Check(s.Feed(Kind::kStone, 1, 5s) == -1 && s.Feed(Kind::kStone, 1, 5s) == -1 && s.Feed(Kind::kStone, 1, 5s) == 1, "a long pause between two passes counts as a tenth of a second, and no more");
		s.settler.Forget();
		Check(s.settler.Settled() == Kind::kNone && s.Feed(Kind::kStone, 25) == -1 && s.Feed(Kind::kStone, 1) == 1, "forgotten, it has to settle anew");
	}
}

struct Falls
{
	Clock::time_point now = Clock::time_point{} + 1h;
	Faller            faller;
	std::vector<Faller::Did> said;
	Faller::Did       Feed(Motion a_motion, double a_height, std::optional<Landing> a_under = std::nullopt, std::uint32_t a_material = 0, std::chrono::milliseconds a_step = 10ms)
	{
		now += a_step;
		return faller.Feed({ a_motion, a_height, a_under, a_material, 1, 100.0F, 0.5F }, now);
	}
	// Down from one height to another as things fall, a hundredth of a second at a time.
	void Drop(double a_from, double a_to)
	{
		double height = a_from;
		for (double speed = 0.0; height > a_to; speed += 6.87) {
			static_cast<void>(Feed(Motion::kInAir, height));
			height -= speed * 0.01 + 0.01;
		}
	}
};

static void TestFalls()
{
	std::printf("TEST 3. Falls\n");
	const auto near = [](double a, double b, double a_by) { return std::abs(a - b) <= a_by; };
	{
		Falls f;
		static_cast<void>(f.Feed(Motion::kOnGround, 8000, Landing::kHard, 7));
		f.Drop(8000, 7790);
		const auto did = f.Feed(Motion::kOnGround, 7790, Landing::kSoft, 9);
		const auto& fall = f.faller.Last();
		Check(did == Faller::Did::kLanded && near(fall.Drop(), 210, 0.01) && fall.on == Landing::kSoft && fall.material == 9 && !fall.intoWater, std::format("three meters, onto something soft: {:.2f} units in {:.2f} s", fall.Drop(), fall.seconds));
		Check(near(fall.seconds, 0.78, 0.05) && fall.gameStart == 100.0F && fall.gameTime == 0.5F, "how long it took, and the game's own record of it");
		Check(f.Feed(Motion::kOnGround, 7790, Landing::kSoft, 9) == Faller::Did::kNothing, "it's told once");
	}
	{
		Falls f;
		static_cast<void>(f.Feed(Motion::kOnGround, 8000, Landing::kHard));
		for (const auto up : { 8010, 8030, 8045, 8050, 8048 }) {
			static_cast<void>(f.Feed(up < 8040 ? Motion::kJumping : Motion::kInAir, up));
		}
		f.Drop(8045, 7900);
		Check(f.Feed(Motion::kOnGround, 7900, Landing::kHard) == Faller::Did::kLanded && near(f.faller.Last().Drop(), 150, 0.01), std::format("a jump counts from its top: {:.1f}", f.faller.Last().Drop()));
	}
	{
		Falls f;
		static_cast<void>(f.Feed(Motion::kOnGround, 8000, Landing::kHard));
		static_cast<void>(f.Feed(Motion::kJumping, 8030));
		static_cast<void>(f.Feed(Motion::kInAir, 8060));
		Check(f.Feed(Motion::kOnGround, 8075, Landing::kHard) == Faller::Did::kLanded && f.faller.Last().Drop() == 0.0, "up onto a ledge: a landing with no drop");
	}
	for (const auto motion : { Motion::kSwimming, Motion::kFloating }) {
		Falls f;
		f.Drop(8000, 7650);
		Check(f.Feed(motion, 7650) == Faller::Did::kLanded && f.faller.Last().intoWater && near(f.faller.Last().Drop(), 350, 0.01), std::format("from the air to {}: into water", Ground::NameOf(motion)));
	}
	{
		Falls f;
		f.Drop(8000, 7790);
		Check(f.Feed(Motion::kFlying, 7780) == Faller::Did::kDropped && f.Feed(Motion::kOnGround, 7500, Landing::kHard) == Faller::Did::kNothing, "one that turns into flight (the console's tcl) is no fall");
	}
	{
		Falls f;
		f.Drop(8000, 7900);
		Check(f.Feed(Motion::kInAir, 1200) == Faller::Did::kDropped, "moved six thousand units in one pass: a change of place, and no fall");
		f.Drop(1200, 1100);
		Check(f.Feed(Motion::kOnGround, 1100, Landing::kHard) == Faller::Did::kLanded && near(f.faller.Last().Drop(), 100, 0.5), std::format("and what she falls at the new place counts from there: {:.1f}", f.faller.Last().Drop()));
		f.Drop(1100, 1000);
		Check(f.Feed(Motion::kOnGround, 5000, Landing::kHard) == Faller::Did::kDropped, "moved and set down in one pass: no fall either");
	}
	for (const auto& [by, did] : { std::pair{ 700.0, Faller::Did::kNothing }, std::pair{ 900.0, Faller::Did::kDropped } }) {
		Falls f;
		f.Drop(12000, 11900);
		f.now += 2s;  // nothing came for two seconds
		Check(f.Feed(Motion::kInAir, 11900 - by) == did, std::format("{:.0f} units lower after two seconds without a pass: {}", by, did == Faller::Did::kNothing ? "she may have fallen that far in the step that such a pause counts for" : "a change of place"));
	}
	{
		Falls f;
		f.Drop(8000, 7790);
		int waited = 0;
		while (f.Feed(Motion::kOnGround, 7790 - waited) == Faller::Did::kNothing && ++waited < 50) {}
		Check(waited == 10 && !f.faller.Last().on && near(f.faller.Last().Drop(), 210, 0.01), std::format("down, and nothing seen under her: told after a tenth of a second, {} passes, with the height she came down at", waited));
	}
	{
		Falls f;
		f.Drop(8000, 7790);
		static_cast<void>(f.Feed(Motion::kOnGround, 7790));
		static_cast<void>(f.Feed(Motion::kOnGround, 7790));
		Check(f.Feed(Motion::kOnGround, 7789, Landing::kSomeGive, 3) == Faller::Did::kLanded && f.faller.Last().on == Landing::kSomeGive && near(f.faller.Last().Drop(), 210, 0.01), "seen a little later: it's that");
		f.Drop(7789, 7500);
		static_cast<void>(f.Feed(Motion::kOnGround, 7500));
		Check(f.Feed(Motion::kJumping, 7510) == Faller::Did::kLanded && !f.faller.Last().on, "off the ground again before it's seen: the landing is told as it stands");
		f.Drop(7520, 7400);
		Check(f.Feed(Motion::kOnGround, 7400, Landing::kHard) == Faller::Did::kLanded && near(f.faller.Last().Drop(), 120, 0.5), std::format("and the next is a fall of its own: {:.1f}", f.faller.Last().Drop()));
	}
	{
		Falls f;
		f.Drop(8000, 7900);
		f.faller.Forget();
		Check(f.Feed(Motion::kOnGround, 7790, Landing::kHard) == Faller::Did::kNothing, "one that was forgotten has no landing");
		bool nothing = true;
		for (int i = 0; i < 500; ++i) {  // she slides, and she's on the ground all the while
			nothing = nothing && f.Feed(Motion::kOnGround, 7790 - i, Landing::kHard) == Faller::Did::kNothing;
		}
		Check(nothing && !f.faller.UnderWay(), "a long slide down a slope is no fall");
	}
}

// --- The records.

static void TestRecords()
{
	std::printf("TEST 4. The game's materials and layers\n");
	const auto read = [](Scene& a_scene, Materials::Catalog& a_catalog, Log& a_log) { Memory::Reader reader; return a_catalog.Read(reader, a_scene.game.Image(), a_scene.handler, a_log.tell); };
	{
		Scene              s;
		Log                log;
		Materials::Catalog catalog;
		const auto         problem = read(s, catalog, log);
		Check(problem.empty() && catalog.Size() == 159, std::format("read: {} materials{}", catalog.Size(), problem));
		bool right = true;
		for (const auto& entry : MaterialTable::kEntries) {
			const auto one = catalog.Find(s.numbers.at(std::string{ entry.editorID }));
			right = right && one && std::to_underlying(one->kind) == entry.group && std::to_underlying(one->landing) == entry.landing && one->how == entry.editorID && (one->form & 0xFFFFFF) == entry.localID;
		}
		Check(right, "each of the table's 156 is what the table says, in a load order of its own, with a file's name written another way");
		const auto child = catalog.Find(s.numbers.at("child")), jelly = catalog.Find(s.numbers.at("jelly"));
		Check(child && child->kind == Kind::kStone && child->landing == Landing::kHard && child->name == "Wet Concrete" && child->how.starts_with("by its parent 00055F39"), "one that comes of concrete, two steps up, is stone: \"" + (child ? child->how : "") + "\"");
		Check(jelly && jelly->kind == Kind::kOther && jelly->landing == Landing::kHard && jelly->how == "in no table", "one that comes of nothing is other, and hard to land on");
		Check(!catalog.Find(Scene::kStrange), "and a number that no form has is nobody's");
		Check(catalog.Body(8) && catalog.Body(30) && catalog.Body(32) && catalog.Body(33) && !catalog.Body(0) && !catalog.Body(1) && !catalog.Body(13) && !catalog.Body(17) && !catalog.Body(22) && !catalog.Body(31), "someone's body: \"" + log.Last("layers: ") + "\"");
		Check(log.Has("156 in the table, 2 by a parent, 1 in neither; 159 numbers, 0 shared") && !log.Has("rows of the table that this game has no material for"), "\"" + log.Last("materials: ") + "\"");
	}
	{
		Scene s;
		std::erase_if(s.files, [](Address a_file) { return Materials::Small(reinterpret_cast<const char*>(a_file + Materials::At::kFileName)) == "dlccoast.esm"; });
		std::erase(s.materials, s.Named("Material_Glass"));
		Game::Put(s.Named("Material_Dirt") + Materials::At::kNumber, s.numbers.at("Material_Wood"));
		s.layers.clear();
		s.Fill();
		Log                log;
		Materials::Catalog catalog;
		Check(read(s, catalog, log).empty() && log.Has("DLCCoast.esm isn't loaded") && log.Has("1 rows of the table that this game has no material for: 00012F39 Material_Glass") && log.Has("1 shared; 0x"), "a DLC that isn't there, a material that's gone, and two with one number: each is told");
		const auto both = s.numbers.at("Material_Wood");
		const auto first = *std::ranges::find_if(s.materials, [&](Address a_at) { return Game::Get<std::uint32_t>(a_at + Materials::At::kNumber) == both; });
		const auto counts = catalog.Find(both);
		Check(counts && counts->form == Game::Get<std::uint32_t>(first + Materials::At::kFormID), std::format("and of those two the first in the game's list counts: {:08X}", counts ? counts->form : 0));
		Check(catalog.Body(8) && catalog.Body(30) && catalog.Body(32) && catalog.Body(33) && log.Has("none is named for a body"), "no layers' names: the usual four");
	}
	const auto refuses = [&](const std::string& a_what, const std::function<void(Scene&)>& a_break, const std::string& a_says = "") {
		Scene s;
		a_break(s);
		Log                log;
		Materials::Catalog catalog;
		const auto         problem = read(s, catalog, log);
		Check(!problem.empty() && problem.contains(a_says) && catalog.Size() == 0 && !catalog.Find(s.numbers.at("Material_Stone")) && !catalog.Body(30), a_what + ": \"" + problem + "\"");
	};
	const auto forms = [](Scene& a_scene, std::uint32_t a_kind) { return a_scene.handler + Materials::At::kForms + a_kind * Materials::At::kArrayBytes; };
	refuses("no handler", [](Scene& s) { s.handler = 0; });
	refuses("a list of files with no names in it", [](Scene& s) { std::memset(reinterpret_cast<void*>(s.files[2] + Materials::At::kFileName), 0, 200); });
	refuses("no files at all", [](Scene& s) { s.files.clear(); s.Fill(); });
	refuses("a list as long as a misread", [&](Scene& s) { Game::Put(forms(s, Materials::At::kMaterialKind) + 0x10, 5000000U); }, "reads as 5000000 long");
	refuses("a list that isn't there", [&](Scene& s) { Game::Put(forms(s, Materials::At::kMaterialKind), Address{ 0 }); });
	refuses("something else among the materials", [](Scene& s) { s.materials[5] = s.race; s.Fill(); });
	refuses("something else among the layers", [](Scene& s) { s.layers[2] = s.race; s.Fill(); });
	refuses("no materials", [](Scene& s) { s.materials.clear(); s.Fill(); });
	refuses("a pointer to nowhere among them", [](Scene& s) { s.materials[7] = 0x7FFF00000000; s.Fill(); });
	for (const bool nowhere : { true, false }) {
		Scene s;
		Game::Put(s.Named("jelly") + Materials::At::kParent, nowhere ? Address{ 0x7FFF00000000 } : s.race);
		Log                log;
		Materials::Catalog catalog;
		Check(read(s, catalog, log).empty() && catalog.Size() == 159 && catalog.Find(s.numbers.at("jelly"))->how == "in no table" && log.Has("0 shared; 1 have a parent that isn't one of them"), std::format("a parent that's {} isn't followed, and that's told", nowhere ? "nowhere" : "something else"));
	}
	{
		Scene s;  // a parent of itself, and two of each other
		Game::Put(s.Named("jelly") + Materials::At::kParent, s.Named("jelly"));
		Log                log;
		Materials::Catalog catalog;
		Check(read(s, catalog, log).empty() && catalog.Find(s.numbers.at("jelly"))->kind == Kind::kOther, "one that's its own parent doesn't hold it up for good");
	}
}

static void TestGlobals()
{
	std::printf("TEST 5. The mod's own globals\n");
	using Globals::Which;
	const auto find = [](Scene& a_scene, Globals::Shelf& a_shelf, Log& a_log) { Memory::Reader reader; return a_shelf.Find(reader, a_scene.game.Image(), a_scene.handler, a_log.tell); };
	{
		Scene          s;
		Log            log;
		Globals::Shelf shelf;
		Memory::Reader reader;
		Check(find(s, shelf, log).empty() && shelf.Has(Which::kGround) && shelf.HasFalls() && log.Has("the ground's six are there, as DMT_GroundUnderfoot1"), "\"" + log.Last("globals: ") + "\"");
		Check(shelf.Get(reader, s.game.Image(), Which::kFallFloor) == 140.0F && shelf.Get(reader, s.game.Image(), Which::kFallSerial) == 41.0F && shelf.Put(reader, s.game.Image(), Which::kFallUnits, 210.5F) && s.Value("_FallUnits") == 210.5F, "each is where its name says, read and written");
		Game::Put(s.ours.at("DMT_GroundUnderfoot1_FallFloorUnits") + Globals::At::kValue, std::numeric_limits<float>::quiet_NaN());
		Check(!shelf.Get(reader, s.game.Image(), Which::kFallFloor), "one that holds no number is none");
		const auto seen = s.ours.at("DMT_GroundUnderfoot1_FallSeen");
		const auto number = Game::Get<std::uint32_t>(seen + Globals::At::kFormID);
		Game::Put(seen + Globals::At::kFormID, number + 1);
		const bool other = !shelf.Get(reader, s.game.Image(), Which::kFallSeen) && !shelf.Put(reader, s.game.Image(), Which::kFallSeen, 5.0F) && s.Value("_FallSeen") == 40.0F && reader.Fault().empty();
		Game::Put(seen + Globals::At::kFormID, number);
		Check(other && shelf.Get(reader, s.game.Image(), Which::kFallSeen) == 40.0F, "another global that has come to lie where one of ours was: neither read nor written");
		Game::Put(s.ours.at("DMT_GroundUnderfoot1"), Game::Get<Address>(s.race));
		Check(!shelf.Put(reader, s.game.Image(), Which::kGround, 5.0F) && s.Value() == 77.0F && !shelf.Get(reader, s.game.Image(), Which::kGround), "and one that has become something else is left alone");
	}
	{
		Scene s(true, "sitg_groundUNDERFOOT");
		for (const auto end : { "", "_FallUnits", "_FallClass", "_FallSerial", "_FallSeen", "_FallFloorUnits" }) {
			s.Global("DMT_GroundUnderfoot1"s + end, 0xFE001A00, 9.0F);
		}
		s.Fill();
		Log            log;
		Globals::Shelf shelf;
		Memory::Reader reader;
		Check(find(s, shelf, log).empty() && log.Has("the ground's six are there, as SITG_GroundUnderfoot") && shelf.Put(reader, s.game.Image(), Which::kGround, 3.0F) && s.Value("", "sitg_groundUNDERFOOT") == 3.0F && s.Value() == 9.0F, "the mod's own names go before the tests', however they're written: \"" + log.Last("globals: ") + "\"");
	}
	{
		Scene          s(false);
		Log            log;
		Globals::Shelf shelf;
		Memory::Reader reader;
		Check(find(s, shelf, log).empty() && !shelf.Has(Which::kGround) && !shelf.HasFalls() && !shelf.Put(reader, s.game.Image(), Which::kGround, 1.0F) && log.Has("The ground goes unwritten"), "none of them there: \"" + log.Last("globals: ") + "\"");
		s.Global("DMT_GroundUnderfoot1", 0xFE001900, 0.0F);
		s.Fill();
		Check(find(s, shelf, log).empty() && shelf.Has(Which::kGround) && !shelf.HasFalls() && log.Has("No landing is offered"), "the ground's alone: \"" + log.Last("globals: ") + "\"");
	}
	const auto alone = [&](const std::string& a_what, const std::function<void(Scene&)>& a_break, std::string_view a_says, bool a_ground) {
		Scene s(true, "SITG_GroundUnderfoot");
		s.Global("DMT_GroundUnderfoot1", 0xFE001A00, 9.0F);
		a_break(s);
		s.Fill();
		Log            log;
		Globals::Shelf shelf;
		Memory::Reader reader;
		const bool     found = find(s, shelf, log).empty();
		static_cast<void>(shelf.Put(reader, s.game.Image(), Which::kGround, 3.5F));
		static_cast<void>(shelf.Put(reader, s.game.Image(), Which::kFallSeen, 3.5F));
		const auto line = log.Last("globals: ");
		const auto written = std::ranges::count_if(s.globals, [](Address a_at) { return Game::Get<float>(a_at + Globals::At::kValue) == 3.5F; });
		Check(found && !shelf.HasFalls() == a_ground && shelf.Has(Which::kGround) == a_ground && line.contains(a_says) && line.contains("not there: SITG_FootwearKind, SITG_FootwearThingHigh, SITG_FootwearThingLow, SITG_FootwearThingSlot, SITG_FootwearMark; ") && written == 1 && s.Value(a_ground ? "" : "_FallSeen", "SITG_GroundUnderfoot") == 3.5F, a_what + ": \"" + line + "\"");
	};
	for (const int more : { 1, 2 }) {
		alone(std::format("the ground's is there {} times: which one is ours, nobody knows, so none is written", more + 1), [&](Scene& s) { const auto was = s.ours.at("SITG_GroundUnderfoot"); for (int i = 0; i < more; ++i) { s.Global("SITG_GroundUnderfoot", 0xFE001B00U + static_cast<std::uint32_t>(i), 8.0F); } s.ours["SITG_GroundUnderfoot"] = was; }, "; SITG_GroundUnderfoot is there more than once, so it's left alone; DMT_GroundUnderfoot1 is there too, and is left alone. The ground goes unwritten", false);
	}
	alone("one of a landing's is there twice", [](Scene& s) { const auto was = s.ours.at("SITG_GroundUnderfoot_FallSeen"); s.Global("sitg_groundunderfoot_fallseen", 0xFE001B00, 8.0F); s.ours["SITG_GroundUnderfoot_FallSeen"] = was; }, "; SITG_GroundUnderfoot_FallSeen is there more than once, so it's left alone; DMT_GroundUnderfoot1 is there too, and is left alone. No landing is offered", true);
	alone("the ground's is constant", [](Scene& s) { Game::Put(s.ours.at("SITG_GroundUnderfoot") + Globals::At::kFlags, 0x40U); }, "; SITG_GroundUnderfoot is constant, so it's left alone; DMT_GroundUnderfoot1 is there too, and is left alone. The ground goes unwritten", false);
	alone("one of a landing's is", [](Scene& s) { Game::Put(s.ours.at("SITG_GroundUnderfoot_FallSeen") + Globals::At::kFlags, 0x48U); }, "; SITG_GroundUnderfoot_FallSeen is constant, so it's left alone; DMT_GroundUnderfoot1 is there too, and is left alone. No landing is offered", true);
	{
		Scene          s;
		Log            log;
		Globals::Shelf shelf;
		const bool     once = find(s, shelf, log).empty() && shelf.Has(Which::kGround);
		s.handler = 0;
		Check(once && find(s, shelf, log) == "TESDataHandler isn't there" && !shelf.Has(Which::kGround) && !shelf.HasFalls(), "looked for once more, and nothing found: what was found before is forgotten");
	}
	{
		Scene s;
		s.globals[1] = s.race;
		s.Fill();
		Log            log;
		Globals::Shelf shelf;
		const auto     problem = find(s, shelf, log);
		Check(!problem.empty() && !shelf.Has(Which::kGround), "something else in a list of nine: \"" + problem + "\"");
		for (std::uint32_t i = 0; i < 40; ++i) {
			s.Global(std::format("SomeoneElses{}", i), 0x0B000900 + i, 1.0F);
		}
		s.Fill();
		Check(find(s, shelf, log).empty() && shelf.Has(Which::kGround) && shelf.HasFalls() && log.Has("; 1 in the list aren't globals and are left alone, the first a \"TESRace\""), "and in a list of nearly fifty: that one is left alone, and ours are found: \"" + log.Last("globals: ") + "\"");
	}
}

// --- All of it, from the game's memory to the globals.

struct Play
{
	Scene             s;
	Log               log;
	Underfoot::Runner r;
	Clock::time_point now = Clock::time_point{} + 1h;
	std::string       stopped;
	bool              world = true;  // the physics' steps go on, as they do but in a menu
	std::uint32_t     steps = 0;

	explicit Play(bool a_globals = true, bool a_learn = true) :
		s(a_globals), r(s.Sources(), log.tell)
	{
		if (a_learn) {
			r.Learn(s.handler);
		}
	}
	void Pass(int a_many = 1, std::uint32_t a_thread = 7)
	{
		for (int i = 0; i < a_many && stopped.empty(); ++i) {
			now += 10ms;
			if (world) {
				Game::Put(s.controller + At::kMotionCount, ++steps);
			}
			stopped = r.Pass(now, a_thread);
		}
	}
	float Ground() const { return s.Value(); }
	// From one height to another through the air, and then on what's under her.
	void Fall(double a_from, double a_to)
	{
		s.Move(Motion::kInAir);
		const auto material = Game::Get<std::uint32_t>(s.controller + At::kMaterial);
		const auto layer = Game::Get<std::int32_t>(s.controller + At::kLayer);
		s.On(material, layer, 0);
		Game::Put(s.controller + At::kFallStart, static_cast<float>(a_from / 70));
		double height = a_from;
		for (double speed = 0.0; height > a_to; speed += 6.87) {
			s.Place(height);
			Pass();
			height -= speed * 0.01 + 0.01;
		}
		s.Place(a_to);
		s.On(material, layer);
		s.Move(Motion::kOnGround);
		Pass();
	}
};

static void TestGround()
{
	std::printf("TEST 6. The ground, from the game's memory to the global\n");
	{
		Play p(true, false);
		p.Pass(100);
		Check(p.stopped.empty() && p.Ground() == 77.0F && p.s.Value("_FallSerial") == 41.0F, "before the game's records are read, nothing is written");
		p.r.Learn(p.s.handler);
		Check(p.Ground() == -1.0F && p.s.Value("_FallSerial") == 40.0F, "once they are: no reading, and a landing that nobody took is no longer offered");
		p.Pass(25);
		Check(p.Ground() == -1.0F, "a quarter of a second isn't over");
		p.Pass(2);
		Check(p.Ground() == 1.0F && p.r.Settled() == Kind::kStone, "and then: \"" + p.log.Last("ground: ") + "\"");
	}
	{
		Play p;
		int  wrong = 0;
		for (const auto& entry : MaterialTable::kEntries) {
			p.s.Stand(std::string{ entry.editorID }, entry.landing == 5 ? 1 : 13);
			p.Pass(30);
			wrong += p.Ground() != static_cast<float>(entry.landing == 5 ? 0 : entry.group);
		}
		Check(wrong == 0 && p.stopped.empty(), std::format("each of the 156 under her in turn: the global says its group, and soft for the {} that are a body", std::ranges::count(MaterialTable::kEntries, 5U, &MaterialTable::Entry::landing)));
	}
	{
		Play p;
		p.s.Stand("Material_Wood");
		p.Pass(40);
		p.s.On(Scene::kStrange, 1);
		p.Pass(40);
		Check(p.Ground() == 6.0F && p.log.Count("which no form of the game's has") == 1, "a material that no form has: 6, and told once: \"" + p.log.Last("ground: she's on") + "\"");
		p.s.Stand("Material_Wood");
		p.Pass(40);
		p.s.On(0, 0);
		p.Pass(200);
		Check(p.Ground() == 2.0F, "no material and no layer (getting into power armor): it stays as it was");
		p.s.On(Scene::kStrange, Materials::kStairs);
		p.Pass(200);
		p.s.Stand("Material_Other", Materials::kStairs);
		p.Pass(200);
		Check(p.Ground() == 2.0F, "a ramp over stairs with a material that says nothing: the same");
		p.s.Stand("MaterialStoneConcreteStairs", Materials::kStairs);
		p.Pass(40);
		Check(p.Ground() == 1.0F, "one that says stone: stone");
		p.s.Stand("Material_Other", 1);
		p.Pass(40);
		Check(p.Ground() == 5.0F, "and other, where it's no ramp, is other");
	}
	{
		Play p;
		for (const auto layer : { 8, 30, 32, 33 }) {
			p.s.Stand("Material_Stone");
			p.Pass(40);
			p.log.lines.clear();
			p.s.Stand("MaterialMetalHeavy", layer);
			p.Pass(40);
			const auto line = p.log.Last("ground: ");
			Check(p.Ground() == 0.0F && line.contains("on a body | ") && !line.contains("Metal") && !line.contains(std::format("layer {}", layer)) && !line.contains("0x"), std::format("someone under her, by layer {}: soft, whatever they wear, and the log says no more than that: \"{}\"", layer, line));
		}
		p.log.lines.clear();
		p.s.Stand("Material_Stone");
		p.Pass(40);
		p.s.On(Scene::kStrange, 30);
		p.Pass(40);
		Check(p.Ground() == 0.0F && !p.log.Has("which no form"), "a body of a material that no form has is a body");
	}
	{
		Play       p;
		const auto at = 7868.79;
		const auto says = [&](double a_depth, std::string_view a_material) { p.s.Dry(); p.s.Stand("Material_Dirt"); p.Pass(40); p.s.Stand(std::string{ a_material }); p.s.Water(at + a_depth); p.Pass(40); return p.Ground(); };
		Check(says(9.5, "Material_Stone") == 1.0F && says(-50, "Material_Stone") == 1.0F, "water under her ankles, or far below her: it's the ground that counts");
		Check(says(10.5, "Material_Stone") == 4.0F && says(120, "Material_Dirt") == 4.0F, "ankle deep and deeper: wet, whatever the bed is: \"" + p.log.Last("ground: 4") + "\"");
		p.s.Dry();
		p.s.On(0, 0, 0);
		p.s.Move(Motion::kSwimming);
		p.Pass(40);
		Check(p.Ground() == 4.0F, "swimming, with nothing under her: wet");
		p.s.Move(Motion::kOnGround);
		p.s.Stand("Material_Dirt");
		p.Pass(40);
		p.s.Water(1.0e30);
		Game::Put(p.s.controller + At::kWaterHeight, std::numeric_limits<float>::infinity());
		p.Pass(40);
		Check(p.Ground() == 0.0F && p.stopped.empty(), "a height of water that's no number is no water");
	}
	{
		Play p;
		p.Pass(40);
		p.s.Set("", -1.0F);
		p.Pass();
		Check(p.Ground() == 1.0F, "someone else writes into the global: it's put right within a pass");
		p.s.Move(Motion::kInAir);
		p.s.On(p.s.numbers.at("Material_Stone"), 1, 0);
		p.Pass(400);
		Check(p.Ground() == 1.0F, "four seconds in the air: as it was");
		p.s.Move(Motion::kOnGround);
		p.s.On(p.s.numbers.at("Material_Wood"), 1, 1);
		p.Pass(40);
		Check(p.Ground() == 2.0F, "and sliding counts as standing");
		p.r.Restart();
		Check(p.Ground() == -1.0F && p.s.Value("_FallSerial") == p.s.Value("_FallSeen"), "a save loads: no reading, at once");
		p.Pass(20);
		Check(p.Ground() == -1.0F, "nor a fifth of a second later");
		p.Pass(10);
		Check(p.Ground() == 2.0F, "until it has settled anew");
	}
	{
		Play p;
		p.Pass(40);
		Game::Put(p.s.race + Guard::At::kRaceFlags, 0x0C02A15FU);
		p.Pass();
		Check(p.stopped.empty() && p.Ground() == -1.0F && p.log.Has("child guard: a child, by test 2") && p.log.Has("There's no reading for her"), "her race becomes a child's where it is: in that pass there's no reading: \"" + p.log.Last("child guard: a child") + "\"");
		Game::Put(p.s.player + At::kProcess, Address{ 0x7FFF00000000 });  // reading on would stop the plugin
		p.Pass(500);
		Check(p.stopped.empty() && p.Ground() == -1.0F, "and nothing more of hers is read");
		Game::Put(p.s.race + Guard::At::kRaceFlags, 0x0C02A15BU);
		Game::Put(p.s.player + At::kProcess, p.s.process);
		p.Pass(40);
		Check(p.Ground() == 1.0F, "and back");
		p.s.game.Keywords(p.s.base + Guard::At::kBaseKeywords, { 0x001157E8 });
		p.Pass();
		Check(p.stopped.empty() && p.Ground() == -1.0F && p.log.Count("child guard: a child, by test 3") == 1, "and so for the child keyword on her base record");
		p.Pass(50);
		Check(p.log.Count("child guard: ") == 5, "the guard is asked at every pass, and the log has a line for each change of its word");
	}
	{
		Play p;
		p.Pass(40);
		Game::Put(p.s.race + Guard::At::kRaceFlags, 0x0C02A15FU);
		p.Pass();
		Game::Put(p.s.race + Guard::At::kRaceFlags, 0x0C02A15BU);
		Game::Put(p.s.player + At::kProcess, Address{ 0x7FFF00000000 });  // reading on stops the plugin
		p.Pass();
		const bool waits = p.stopped.empty() && p.log.lines.back().starts_with("child guard: clear");
		p.Pass();
		Check(waits && !p.stopped.empty(), "the pass that finds her cleared writes that down, and reads nothing before the next one has asked again");
	}
	{
		Play       p;
		const auto lends = p.s.Race(0x0011D83F, 0x0C02A15F, { 0x00013794 });
		p.Pass(40);
		Game::Put(p.s.player + Guard::At::kRace, lends);
		p.Pass();
		Check(p.Ground() == -1.0F, "another race on her: asked at once, in the same pass");
	}
	{
		Scene             s;
		Log               log;
		Underfoot::Runner r(s.Sources(), log.tell);
		Game::Put(s.handler + Guard::At::kFormArrays + Guard::At::kRaceKind * Guard::At::kFormArrayBytes + 0x10, 0U);
		r.Learn(s.handler);
		auto now = Clock::time_point{} + 1h;
		std::string stopped;
		for (int i = 0; i < 100; ++i) {
			stopped += r.Pass(now += 10ms, 1);
		}
		Check(stopped.empty() && s.Value() == -1.0F && log.Has("Everyone counts as a child"), "a guard that can't prove itself: no reading");
	}
	{  // holes in the game's list of races, as its other lists may have them; and one of the three that count gone
		Scene      s;
		const auto array = s.handler + Guard::At::kFormArrays + Guard::At::kRaceKind * Guard::At::kFormArrayBytes;
		const auto list = Game::Get<Address>(array);
		const auto many = Game::Get<std::uint32_t>(array + 0x10);
		std::vector<Address> races{ 0 };
		for (std::uint32_t i = 0; i < many; ++i) {
			races.insert(races.end(), { Game::Get<Address>(list + i * 8), 0 });
		}
		const auto proves = [&](const std::vector<Address>& a_races) {
			s.game.Array(array, a_races);
			Memory::Reader reader;
			Guard::Asker   asker;
			const auto     says = asker.Prove(reader, s.game.Image(), s.handler);
			return std::pair{ asker.Proven() && asker.Ask(reader, s.game.Image(), s.player).says == Guard::Says::kClear, says };
		};
		const auto holes = proves(races);
		races.back() = races[races.size() - 2] = 0;
		const auto less = proves(races);
		Check(holes.first && !less.first && less.second.contains("a child race isn't there"), "holes in the list of races are passed over, and a race that isn't there is missed: \"" + holes.second + "\"");
	}
	for (const auto& [what, at] : std::map<std::string, int>{ { "no player", 0 }, { "no process", 1 }, { "no middle-high data", 2 }, { "no controller", 3 } }) {
		Play p;
		p.Pass(40);
		const std::array<Address, 4> from{ p.s.playerSlot, p.s.player + At::kProcess, p.s.process + At::kMiddleHigh, p.s.middle + At::kController };
		const auto                   was = Game::Get<Address>(from[static_cast<std::size_t>(at)]);
		Game::Put(from[static_cast<std::size_t>(at)], Address{ 0 });
		p.Pass();
		const bool gone = p.Ground() == -1.0F;
		Game::Put(from[static_cast<std::size_t>(at)], was);
		p.Pass(30);
		Check(gone && p.stopped.empty() && p.Ground() == 1.0F, what + ": no reading, and one again when it's back");
	}
	const auto stops = [](const std::string& a_what, const std::function<void(Play&)>& a_break) {
		Play p;
		p.Pass(40);
		a_break(p);
		p.Pass(120);
		p.r.Quiet();
		Check(!p.stopped.empty() && p.Ground() == -1.0F, a_what + " ends the session, and the ground says no reading: \"" + p.stopped + "\"");
	};
	stops("a pointer to nowhere on the way to her controller", [](Play& p) { Game::Put(p.s.process + At::kMiddleHigh, Address{ 0x7FFF00000000 }); });
	stops("something else where the player should be", [](Play& p) { Game::Put(p.s.playerSlot, p.s.race); });
	stops("something else where her controller should be", [](Play& p) { Game::Put(p.s.middle + At::kController, p.s.base); });
	stops("a pointer into the middle of her controller", [](Play& p) { Game::Put(p.s.middle + At::kController, p.s.Controller("bhkCharProxyController", 0x20, 0x10)); });
	stops("a way of moving that there isn't", [](Play& p) { Game::Put(p.s.controller + At::kMotion, 11); });
	stops("a way of being held up that there isn't", [](Play& p) { Game::Put(p.s.controller + At::kSupport, std::uint8_t{ 3 }); });
	{
		Play p;
		p.Pass(40);
		Game::Put(p.s.controller + At::kMotion, -1);
		p.Pass(90);
		const bool quiet = p.stopped.empty() && p.Ground() == -1.0F;
		Game::Put(p.s.controller + At::kMotion, 0);
		p.Pass(40);
		Check(quiet && p.stopped.empty() && p.Ground() == 1.0F, "for less than a second it's only no reading: a controller that's being made may say anything");
	}
	{  // the game is paused on nonsense for ten seconds, and then goes on
		Play p;
		p.Pass(40);
		Game::Put(p.s.controller + At::kMotion, -1);
		p.Pass(20);
		p.world = false;
		p.Pass(1000);
		const bool waits = p.stopped.empty() && p.Ground() == -1.0F;
		p.world = true;
		p.Pass(70);
		const bool still = p.stopped.empty();
		p.Pass(20);
		Check(waits && still && !p.stopped.empty(), "ten seconds of it in a menu don't count, and the second goes on after them: \"" + p.stopped + "\"");
	}
	{  // three quarters of a second of nonsense, time and again, with something else between
		const auto again = [](const std::string& a_what, const std::function<void(Play&)>& a_between) {
			Play p;
			p.Pass(40);
			for (int i = 0; i < 6; ++i) {
				Game::Put(p.s.controller + At::kMotion, -1);
				p.Pass(75);
				a_between(p);
			}
			Game::Put(p.s.controller + At::kMotion, 0);
			p.Pass(40);
			Check(p.stopped.empty() && p.Ground() == 1.0F, "nonsense counts on end, and begins anew after " + a_what);
		};
		again("one pass that makes sense", [](Play& p) { Game::Put(p.s.controller + At::kMotion, 0); p.Pass(); });
		again("one without a controller", [](Play& p) { Game::Put(p.s.middle + At::kController, Address{ 0 }); p.Pass(); Game::Put(p.s.middle + At::kController, p.s.controller); });
		again("a load, by its message", [](Play& p) { p.r.Restart(); });
		again("a load, by the passes that wait for it", [](Play& p) { p.r.Paused(); });
	}
	for (const int way : { 7, 8, 9, 10 }) {
		Play p;
		p.Pass(40);
		Game::Put(p.s.controller + At::kMotion, way);
		p.Pass();
		const bool atOnce = p.Ground() == -1.0F;
		p.Pass(500);
		const bool quiet = p.stopped.empty() && p.Ground() == -1.0F && p.log.Count("which this build doesn't know") == 1;
		Game::Put(p.s.controller + At::kMotion, 0);
		p.Pass(40);
		Check(atOnce && quiet && p.stopped.empty() && p.Ground() == 1.0F, std::format("way {} of moving, which has no name here, for five seconds: no reading while it lasts, and it's told once", way));
	}
	{
		Play p;
		p.Pass(40);
		const auto page = reinterpret_cast<Address>(TakePage());
		std::memcpy(reinterpret_cast<void*>(page), reinterpret_cast<const void*>(p.s.ours.at("DMT_GroundUnderfoot1")), 0x38);
		*std::ranges::find(p.s.globals, p.s.ours.at("DMT_GroundUnderfoot1")) = page;
		p.s.ours["DMT_GroundUnderfoot1"] = page;
		p.s.Fill();
		p.r.Learn(p.s.handler);
		p.Pass(40);
		const bool wrote = p.Ground() == 1.0F;
		MakePage(reinterpret_cast<void*>(page), 1);
		p.s.Stand("Material_Wood");
		p.Pass(40);
		Check(wrote && p.stopped == "one of our own globals can't be written" && p.Ground() == 1.0F, "a global that can be read and not written ends the session: \"" + p.stopped + "\"");
	}
	{
		Play p;
		p.Pass(40);
		p.s.Set("", 5.0F);  // which every pass puts right
		p.s.Set("_FallSeen", 7.0F);
		Game::Put(p.s.process + At::kMiddleHigh, Address{ 0x7FFF00000000 });
		p.Pass();
		Check(!p.stopped.empty() && p.Ground() == 5.0F && p.s.Value("_FallSerial") == 40.0F, "a pass in which a read faults writes nothing");
	}
	{  // the game's data is loaded a second time, and something's wrong with it
		Play p;
		p.Pass(40);
		const auto old = p.s.ours.at("DMT_GroundUnderfoot1");
		const auto more = p.s.Global("DMT_GroundUnderfoot1", 0xFE001900, 4.0F);
		p.s.globals[2] = p.s.globals.back();
		p.s.globals.pop_back();
		p.s.materials[3] = p.s.race;
		p.s.Fill();
		Game::Put(old + Globals::At::kValue, 6.0F);
		p.r.Learn(p.s.handler);
		p.Pass();
		p.r.Quiet();
		Check(p.stopped.contains("materials") && Game::Get<float>(more + Globals::At::kValue) == -1.0F && Game::Get<float>(old + Globals::At::kValue) == 6.0F, "the game's data once more, with materials that can't be read: the new global says no reading, and the old one's place isn't touched: \"" + p.stopped + "\"");
	}
	{
		Play p;
		p.Pass(40);
		p.s.globals[0] = p.s.race;
		p.s.Fill();
		p.s.Set("", 6.0F);
		p.r.Learn(p.s.handler);
		p.Pass();
		p.r.Quiet();
		Check(!p.stopped.empty() && p.Ground() == 6.0F, "and with globals that can't be: nothing is written where one was before: \"" + p.stopped + "\"");
	}
	stops("records that can't be read", [](Play& p) { p.s.materials[3] = p.s.race; p.s.Fill(); p.r.Learn(p.s.handler); });
	{
		Play       p;
		const auto other = p.s.Controller("bhkCharRigidBodyController");
		p.Pass(40);
		Game::Put(p.s.middle + At::kController, other);
		p.s.controller = other;
		p.s.Stand("Material_Wood");
		p.Pass(40);
		Check(p.stopped.empty() && p.Ground() == 2.0F, "the game's other kind of controller will do as well");
		const auto third = p.s.Controller("bhkCharProxyController", 0x10, 0x10);
		Game::Put(p.s.middle + At::kController, third);
		p.s.controller = third;
		p.s.Stand("Material_Stone");
		p.Pass(40);
		Check(p.stopped.empty() && p.Ground() == 1.0F && p.log.Has("her controller is a bhkCharProxyController+10") && p.log.Count("her controller is a ") == 3, "and so will one in which the controller's own part comes second, as long as the way leads to that part");
	}
	{
		Play p(false);
		p.Pass(40);
		Check(p.stopped.empty() && p.log.Has("ground: 1, stone"), "without the globals it reads and tells the log all the same: \"" + p.log.Last("ground: ") + "\"");
	}
	{
		Play p;
		p.Pass(6000, 1);
		p.Pass(100, 9);
		Check(p.log.Has("minute: 60.0 seconds, 6000 passes, 6000 of them on the game's main thread;") && p.log.Has("under her 1 changes and 1 settled, the global written 1 times; 0 landings, 0 offered") && p.log.Has("passes come on thread 1, the game's main thread") && p.log.Has("passes come on thread 9, not the game's main thread, which is 1"), "a line a minute, and one for each thread: \"" + p.log.Last("minute: ") + "\"");
	}
}

// Counts what's asked of the heap, on any thread.
static std::atomic<std::size_t> g_asked{ 0 };
void* operator new(std::size_t a_size)
{
	++g_asked;
	if (void* const at = std::malloc(a_size == 0 ? 1 : a_size)) {
		return at;
	}
	throw std::bad_alloc();
}
void operator delete(void* a_at) noexcept { std::free(a_at); }
void operator delete(void* a_at, std::size_t) noexcept { std::free(a_at); }

static void TestThrift()
{
	std::printf("TEST 12. What a pass costs\n");
	Play p;
	p.s.game.Keywords(p.s.base + Guard::At::kBaseKeywords, { 0x00013794, 0x0002CB72, 0x0B000801, 0x0B000802, 0x0B000803 });
	p.Pass(40);
	const auto asks = [&](const std::function<void()>& a_do) { const auto before = g_asked.load(); a_do(); return g_asked.load() - before; };
	const auto stands = asks([&] { p.Pass(1000); });
	p.s.Move(Motion::kInAir);
	p.s.On(0, 0, 0);
	double     height = 7868.79;
	const auto rises = asks([&] { for (int i = 0; i < 500; ++i) { p.s.Place(height += 1.0); p.Pass(); } });
	Check(p.stopped.empty() && stands == 0 && rises == 0, std::format("a thousand passes with her standing, and five hundred in the air: the heap is asked for nothing ({} and {} times)", stands, rises));
	Play q;
	q.s.game.Keywords(q.s.base + Guard::At::kBaseKeywords, { 0x001157E8 });
	q.Pass(40);
	const auto child = asks([&] { q.Pass(1000); });
	Play u;
	Game::Put(u.s.handler + Guard::At::kFormArrays + Guard::At::kRaceKind * Guard::At::kFormArrayBytes + 0x10, 0U);
	u.r.Learn(u.s.handler);
	u.Pass(40);
	const auto unproved = asks([&] { u.Pass(1000); });
	Check(child == 0 && unproved == 0 && q.Ground() == -1.0F && u.Ground() == -1.0F, std::format("nor while the guard says no, or hasn't proved itself ({} and {})", child, unproved));
	{
		Memory::Reader reader;
		Scene          s;
		const auto     at = s.game.Take(8);
		std::mt19937_64 dice(20261224);
		static_cast<void>(reader.ClassAt(s.game.Image(), s.player));
		const auto rubbish = asks([&] { for (int i = 0; i < 100000; ++i) { Game::Put(at, dice()); static_cast<void>(reader.ClassAt(s.game.Image(), at)); } });
		Check(rubbish == 0 && reader.Fault().empty(), std::format("a hundred thousand things that are no object of the game's: none is kept in mind ({} times)", rubbish));
	}
	p.Pass(6000);
	const auto line = p.log.Last("minute: ");
	double     each = 0.0, guards = 0.0, longest = 0.0;
	const int  read = std::sscanf(line.substr(std::min(line.size(), line.find("offered; ") + 9)).c_str(), "%lf microseconds a pass, %lf of them the guard's, and %lf the longest", &each, &guards, &longest);
	Check(read == 3 && each > 0.0 && guards > 0.0 && guards < each && longest > each, "and the log says once a minute what a pass takes: \"..." + p.log.Last("minute: ").substr(p.log.Last("minute: ").find("offered")) + "\"");
}

static void TestLandings()
{
	std::printf("TEST 7. Landings, from the game's memory to the globals\n");
	const auto units = [](const Play& p) { return p.s.Value("_FallUnits"); };
	const auto on = [](const Play& p) { return p.s.Value("_FallClass"); };
	const auto serial = [](const Play& p) { return p.s.Value("_FallSerial"); };
	{
		Play p;
		p.Pass(40);
		p.Fall(8162.79, 7868.79);
		Check(std::abs(units(p) - 294.0F) < 0.01F && on(p) == 0.0F && serial(p) == 142.0F, "4.2 meters onto concrete, and its number is past the one that was on offer before: \"" + p.log.Last("landing ") + "\"");
		p.Pass(40);
		p.Fall(8218.79, 7868.79);
		Check(std::abs(units(p) - 294.0F) < 0.01F && serial(p) == 142.0F && p.log.Has("not offered: number 142 hasn't been taken yet"), "the next, before the scripts have taken that one: nothing they may be reading changes");
		p.s.Set("_FallSeen", 142.0F);
		p.s.Stand("MaterialGrass");
		p.Fall(8218.79, 7868.79);
		Check(std::abs(units(p) - 350.0F) < 0.01F && on(p) == 2.0F && serial(p) == 143.0F, "taken: the next is offered, five meters onto grass");
	}
	{
		Play p;
		p.Pass(40);
		p.Fall(7868.79 + 139, 7868.79);
		const bool under = serial(p) == 40.0F && p.log.Has("not offered: it's under 140 units");
		p.s.Set("_FallFloorUnits", 100.0F);
		p.Fall(7868.79 + 139, 7868.79);
		Check(under && serial(p) == 142.0F, "under the floor it isn't offered, and the floor can be changed in play");
		p.s.Set("_FallSeen", 142.0F);
		p.log.lines.clear();
		p.Fall(7868.79 + 60, 7868.79);
		Check(serial(p) == 142.0F && !p.log.Has("landing "), "a hop has no line in the log");
	}
	{
		Play p;
		p.Pass(40);
		p.s.Water(7868.79 + 36);
		p.Fall(8218.79, 7868.79);
		const bool deep = on(p) == 4.0F && serial(p) == 142.0F;
		p.s.Set("_FallSeen", 142.0F);
		p.s.Water(7868.79 + 34);
		p.Fall(8218.79, 7868.79);
		Check(deep && on(p) == 0.0F && serial(p) == 143.0F, "water knee deep breaks a fall, and less of it is the bed under it");
		p.s.Set("_FallSeen", 143.0F);
		p.s.Water(7868.79 + 500);
		p.s.Move(Motion::kInAir);
		p.s.On(0, 0, 0);
		for (double height = 8218.79; height > 7868.79; height -= 10) {
			p.s.Place(height);
			p.Pass();
		}
		p.s.Move(Motion::kSwimming);
		p.Pass();
		Check(on(p) == 4.0F && serial(p) == 144.0F && p.log.Last("landing ").contains("| 4 (deep water) | now swimming"), "a dive: \"" + p.log.Last("landing ") + "\"");
	}
	{
		Play p;
		p.Pass(40);
		p.log.lines.clear();
		p.s.Stand("MaterialMetalHeavy", 30);
		p.Fall(8218.79, 7868.79);
		const auto line = p.log.Last("landing ");
		Check(on(p) == 5.0F && serial(p) == 142.0F && line.contains("5 (a body), on a body | ") && !line.contains("layer") && !line.contains("Metal"), "onto someone: a class of its own, and not a word more: \"" + line + "\"");
		p.s.Set("_FallSeen", 142.0F);
		p.s.Water(7868.79 + 60);
		p.Fall(8218.79, 7868.79);
		Check(on(p) == 4.0F && !p.log.Last("landing ").contains("layer") && !p.log.Last("landing ").contains("body"), "nor when they're under deep water");
	}
	{
		Play p;
		p.Pass(40);
		p.s.On(Scene::kStrange, 1);
		p.Fall(8218.79, 7868.79);
		Check(on(p) == 0.0F && serial(p) == 142.0F, "onto a material that no form has: hard");
		p.s.Set("_FallSeen", 142.0F);
		p.s.Stand("Material_Other", Materials::kStairs);
		p.Fall(8218.79, 7868.79);
		Check(on(p) == 0.0F && serial(p) == 143.0F, "onto a ramp that says nothing of the ground: hard as well");
	}
	{
		Play p;
		p.Pass(40);
		p.s.Move(Motion::kInAir);
		p.s.On(0, 0, 0);
		p.s.Place(8218.79);
		p.Pass(5);
		p.s.Set("_FallSerial", 97.0F);
		p.s.Set("_FallSeen", 96.0F);
		p.r.Restart();
		p.s.Move(Motion::kOnGround);
		p.s.Stand("Material_Stone");
		p.s.Place(7868.79);
		p.Pass(40);
		Check(serial(p) == 96.0F && !p.log.Has("landing "), "a save loads in the middle of a fall: no landing, and none from before it");
		p.Fall(8218.79, 7868.79);
		Check(serial(p) == 242.0F, "and the next has a number past the one that was on offer in that save: scripts that a save caught at 97 can't take it for theirs");
		p.s.Set("_FallSeen", 242.0F);
		p.Pass();
		p.s.Set("_FallSeen", 243.0F);  // the scripts finish taking one that a save had caught them at
		p.Pass();
		Check(serial(p) == 243.0F && units(p) == 0.0F, "and if theirs runs ahead with nothing on offer, the plugin's follows, so no old landing looks new, and none has a height");
		p.Fall(8218.79, 7868.79);
		const auto run = [&](int a_passes, bool a_world) { p.world = a_world; p.Pass(a_passes); p.world = true; };
		run(990, true);
		const bool still = serial(p) == 344.0F && units(p) > 349.0F;  // theirs ran ahead of every number there was, so ours went on a hundred past it
		run(5000, false);
		const bool paused = serial(p) == 344.0F && units(p) > 349.0F;
		run(20, true);
		Check(still && paused && serial(p) == 243.0F && units(p) == 0.0F && p.log.Has("landing: number 344 wasn't taken in ten seconds, so it's withdrawn"), "one that nobody takes in ten seconds is withdrawn, height and all, and time in a menu doesn't count");
		p.Fall(8218.79, 7868.79);
		Check(serial(p) == 345.0F, "so the next can wake them, by a number that none has had");
		p.s.Set("_FallSeen", 345.0F);
		p.Pass();
		p.Fall(8218.79, 7868.79);
		run(1010, true);
		p.s.Set("_FallSeen", 346.0F);  // the scripts come to it after all
		p.Pass();
		const bool late = serial(p) == 346.0F && units(p) == 0.0F && p.log.Count("landing: number 346 was taken after all, late") == 1;
		p.Pass(50);
		p.Fall(8218.79, 7868.79);
		Check(late && serial(p) == 347.0F && units(p) > 349.0F && p.log.Count("late") == 1, "one that they take after that has no height left to do harm, and the next is a new one again");
		p.r.Quiet();
		Check(serial(p) == 346.0F && units(p) == 0.0F && p.Ground() == -1.0F, "a plugin that stops takes back what's on offer");
	}
	{
		// A landing is offered and withdrawn, and then the player saves. A script that the save caught as
		// it took that one still has its number.
		Play p;
		p.Pass(40);
		p.Fall(8218.79, 7868.79);
		const auto caught = serial(p);
		p.Pass(1010);
		const bool gone = serial(p) == 40.0F && p.log.Has("wasn't taken in ten seconds");
		p.r.Restart();  // that save is loaded: the two numbers in it agree, at 40
		p.Pass(40);
		p.Fall(8218.79, 7868.79);
		const auto next = serial(p);
		Play later;  // and here in a session of its own, which has never heard of the first
		later.s.Set("_FallSerial", 40.0F);
		later.r.Restart();
		later.Pass(40);
		later.Fall(8218.79, 7868.79);
		Check(gone && caught == 142.0F && next > caught && later.s.Value("_FallSerial") > caught, std::format("number {:g} is withdrawn, and a save has it nowhere: after the load the next is {:g}, and in another session {:g}", caught, next, later.s.Value("_FallSerial")));
	}
	// The save's own numbers come only after the word that it has loaded, into a session that has heard of none.
	for (const auto& [what, serialThen, seenThen, offeredThen] : { std::tuple{ "with a landing on offer"s, 5001.0F, 5000.0F, false }, std::tuple{ "that agree"s, 5001.0F, 5001.0F, false }, std::tuple{ "as one of this session's is on offer"s, 5001.0F, 5000.0F, true } }) {
		Play q(true, false);
		q.s.Set("_FallSerial", 0.0F);
		q.s.Set("_FallSeen", 0.0F);
		q.r.Learn(q.s.handler);
		q.r.Restart();
		q.Pass(40);
		if (offeredThen) {
			q.Fall(8218.79, 7868.79);
		}
		const bool before = (serial(q) != 0.0F) == offeredThen;
		q.s.Set("_FallSerial", serialThen);
		q.s.Set("_FallSeen", seenThen);
		q.s.Set("_FallUnits", 900.0F);
		q.Pass();
		const bool settled = serial(q) == seenThen && (serialThen == seenThen || units(q) == 0.0F);
		q.Fall(8218.79, 7868.79);
		Check(before && settled && serial(q) == 5102.0F && q.log.Count("landing: the numbers have come to stand at") == 1, std::format("a save's own numbers {} come late: what's from before isn't on offer, and the next is {:g}: \"{}\"", what, serial(q), q.log.Last("landing: the numbers")));
	}
	// One of them stops being what it was, in the middle of a session.
	for (const auto& [what, end, breaks] : { std::tuple{ "another form"s, ""s, 0 }, std::tuple{ "another global"s, ""s, 1 }, std::tuple{ "no number"s, ""s, 2 }, std::tuple{ "another global"s, "_FallSeen"s, 1 }, std::tuple{ "no number"s, "_FallSerial"s, 2 } }) {
		Play p;
		p.Pass(40);
		const auto at = p.s.ours.at("DMT_GroundUnderfoot1" + end);
		breaks == 0 ? Game::Put(at, Game::Get<Address>(p.s.race)) : breaks == 1 ? Game::Put(at + Globals::At::kFormID, 0x0B000777U) : Game::Put(at + Globals::At::kValue, std::numeric_limits<float>::infinity());
		p.Pass(3);
		Check(p.stopped == "DMT_GroundUnderfoot1" + end + " isn't there any more, or holds no number", "where one of ours was there's " + what + ": \"" + p.stopped + "\"");
	}
	{
		// Something carries her through the air: ours has the whole ride in it. The game's own record says where it had her begin to fall.
		const auto ride = [&](Play& p, double a_top, double a_down, float a_record) {
			p.s.Set("_FallSeen", serial(p));
			p.s.Move(Motion::kInAir);
			const auto material = Game::Get<std::uint32_t>(p.s.controller + At::kMaterial);
			const auto layer = Game::Get<std::int32_t>(p.s.controller + At::kLayer);
			p.s.On(material, layer, 0);
			Game::Put(p.s.controller + At::kFallStart, a_record);
			for (double height = 7868.79; height < a_top; height += 10) {
				p.s.Place(height);
				p.Pass();
			}
			for (double height = a_top; height > a_down; height -= 10) {
				p.s.Place(height);
				p.Pass();
			}
			p.s.Place(a_down);
			p.s.On(material, layer);
			p.s.Move(Motion::kOnGround);
			p.Pass();
			return p.log.Last("landing ");
		};
		Play p;
		p.Pass(40);
		static_cast<void>(ride(p, 9868.79, 8868.79, 7868.79F / 70));
		Check(serial(p) == 142.0F && std::abs(units(p) - 1000.0F) < 10.5F && !p.log.Has("the game's own record of a fall"), std::format("before that record has shown that it is one, ours counts: number {:g}, {:.1f} units", serial(p), units(p)));
		p.s.Set("_FallSeen", serial(p));
		p.Fall(8868.79 + 100, 8868.79);
		const bool low = !p.log.Has("the game's own record of a fall");
		p.Fall(8868.79 + 300, 8868.79);
		Check(low && p.log.Count("landing: the game's own record of a fall agrees with ours, 300.0 units and 300.0") == 1 && serial(p) == 143.0F && std::abs(units(p) - 300.0F) < 0.01F, "a fall of four meters shows that it is, and one of a meter and a half doesn't: \"" + p.log.Last("landing: the game's own record of a fall") + "\"");
		auto line = ride(p, 9868.79, 8868.79, 7868.79F / 70);
		Check(serial(p) == 143.0F && line.ends_with("| not offered: by the game's own it's 0.0, under 140 units"), "then a ride of a thousand units up and down again, which the game has begin below where she lands: no landing: \"..." + line.substr(line.rfind('|')) + "\"");
		line = ride(p, 9868.79, 8868.79, (8868.79F + 100) / 70);
		Check(serial(p) == 143.0F && line.contains("| not offered: by the game's own it's 100.0, under 140 units"), "or a meter and a half above it: \"..." + line.substr(line.rfind('|')) + "\"");
		line = ride(p, 9868.79, 8868.79, (8868.79F + 350) / 70);
		Check(serial(p) == 144.0F && std::abs(units(p) - 350.0F) < 0.01F && line.ends_with("| offered as number 144, for the 350.0 units of the game's own"), "or five meters: a landing of five meters: \"..." + line.substr(line.rfind('|')) + "\"");
		line = ride(p, 9868.79, 8868.79, (9868.79F + 71) / 70);
		Check(serial(p) == 145.0F && std::abs(units(p) - 1000.0F) < 10.5F && line.ends_with("| offered as number 145"), "a record from higher up than ours changes nothing");
		line = ride(p, 9868.79, 8868.79, std::numeric_limits<float>::quiet_NaN());
		Check(serial(p) == 146.0F && std::abs(units(p) - 1000.0F) < 10.5F, "nor does one that's no number: \"" + line.substr(line.find("the game's own"), 40) + "\"");
	}
	{
		// The room for how far she fell can't be written, and the number after it could.
		Play       p;
		const auto page = reinterpret_cast<Address>(TakePage());
		const auto was = p.s.ours.at("DMT_GroundUnderfoot1_FallUnits");
		std::memcpy(reinterpret_cast<void*>(page), reinterpret_cast<const void*>(was), 0x38);
		*std::ranges::find(p.s.globals, was) = page;
		p.s.ours["DMT_GroundUnderfoot1_FallUnits"] = page;
		p.s.Fill();
		p.r.Learn(p.s.handler);
		p.Pass(40);
		p.s.Set("_FallClass", 3.0F);
		MakePage(reinterpret_cast<void*>(page), 1);
		p.Fall(8218.79, 7868.79);
		Check(p.stopped == "one of our own globals can't be written" && serial(p) == 40.0F && on(p) == 3.0F && units(p) == 0.0F && p.log.Last("landing 1: ").ends_with("| not offered: one of the globals can't be written") && !p.log.Has("offered as"), "a landing whose height can't be written isn't offered: nothing's written after the write that failed, and the log says so");
		p.r.Quiet();
		Check(serial(p) == 40.0F, "nor by the plugin that has stopped");
	}
	for (const int how : { 1, 2 }) {
		// The ground's can't be written, or not even read, and the scripts have just run ahead: the numbers aren't
		// touched in that pass.
		Play       p;
		const auto page = reinterpret_cast<Address>(TakePage());
		const auto was = p.s.ours.at("DMT_GroundUnderfoot1");
		std::memcpy(reinterpret_cast<void*>(page), reinterpret_cast<const void*>(was), 0x38);
		*std::ranges::find(p.s.globals, was) = page;
		p.s.ours["DMT_GroundUnderfoot1"] = page;
		p.s.Fill();
		p.r.Learn(p.s.handler);
		p.Pass(40);
		p.s.Set("", 5.0F);
		p.s.Set("_FallSeen", 60.0F);
		MakePage(reinterpret_cast<void*>(page), how);
		p.Pass();
		Check(!p.stopped.empty() && serial(p) == 40.0F, "and so when it's the ground's that can't be " + (how == 1 ? "written"s : "read"s) + ": \"" + p.stopped + "\"");
	}
	{
		// An offer that nobody takes, while she can't be read: in power armor's own controller, say, or uncleared.
		for (const auto& [what, at] : std::map<std::string, int>{ { "without a controller", 0 }, { "moving in a way that has no name", 1 }, { "without the guard's word", 2 } }) {
			Play p;
			p.Pass(40);
			p.Fall(8218.79, 7868.79);
			at == 0 ? Game::Put(p.s.middle + At::kController, Address{ 0 }) : at == 1 ? Game::Put(p.s.controller + At::kMotion, 8) : Game::Put(p.s.race + Guard::At::kRaceFlags, 0x0C02A15FU);
			p.Pass(5900);
			const bool still = serial(p) == 142.0F && units(p) > 349.0F;
			p.Pass(200);
			Check(still && serial(p) == 40.0F && units(p) == 0.0F && p.stopped.empty(), "on offer while she's " + what + ": it's withdrawn after a minute, and not before, since the game may be paused");
		}
	}
	const auto moved = [&](const std::string& a_what, bool a_lands, const std::function<void(Play&)>& a_move) {
		Play p;
		p.Pass(40);
		p.s.Move(Motion::kInAir);
		p.s.On(0, 0, 0);
		for (double height = 8218.79; height > 8000; height -= 10) {
			p.s.Place(height);
			p.Pass();
		}
		a_move(p);
		p.s.Move(Motion::kOnGround);
		p.s.Stand("Material_Stone");
		p.s.Place(7868.79);
		p.Pass(40);
		Check(p.stopped.empty() && serial(p) == (a_lands ? 142.0F : 40.0F) && p.log.Has("fall: forgotten, since she was moved somewhere else") == !a_lands && (!a_lands || std::abs(units(p) - 350.0F) < 0.01F), a_what);
	};
	moved("in mid-air she comes into another world: that's no fall", false, [](Play& p) { p.s.Enter(p.s.Cell(p.s.game.Form("TESWorldSpace", 0x100, 0x000A7FF4))); });
	moved("or into a room", false, [](Play& p) { p.s.Enter(p.s.Cell(0)); });
	moved("or from one room to another, with nothing between", false, [](Play& p) { p.s.Enter(p.s.Cell(0)); p.Pass(); p.log.lines.clear(); p.r.Restart(); p.Pass(2); p.s.Enter(p.s.Cell(0)); });
	moved("or over there by way of nowhere", false, [](Play& p) { p.s.Enter(0); p.Pass(3); p.s.Enter(p.s.Cell(0)); });
	moved("or six hundred units to the side in one pass", false, [](Play& p) { p.s.Aside(600); });
	{
		// Put 600 units lower in the air, as the console can, and in the same place.
		for (const double by : { -600.0, 600.0 }) {
			Play p;
			p.Pass(40);
			p.s.Move(Motion::kInAir);
			p.s.On(0, 0, 0);
			double height = 8900.0;
			for (int i = 0; i < 20; ++i) {
				p.s.Place(height -= 5);
				p.Pass();
			}
			height += by;
			for (int i = 0; i < 5; ++i) {
				p.s.Place(height -= 5);
				p.Pass();
			}
			p.s.Move(Motion::kOnGround);
			p.s.Stand("Material_Stone");
			p.Pass(40);
			Check(p.stopped.empty() && serial(p) == 40.0F && p.log.Count("fall: forgotten") == 1 && (!p.log.Has("landing ") || !p.log.Last("landing ").contains("offered as")), std::format("put {} units {} in the air, in the same place: what she did before that is forgotten", std::abs(by), by < 0 ? "lower" : "higher"));
		}
		Play p;  // and a fall as long and fast as they come, on a machine that stutters
		p.Pass(40);
		p.s.Move(Motion::kInAir);
		p.s.On(0, 0, 0);
		double height = 30000.0, speed = 0.0;
		for (int i = 0; height > 7868.79; ++i) {
			const int wait = i % 9 == 0 ? 25 : 1;  // hundredths of a second, of which a tenth at most counts for the game's own clock
			const int step = std::min(wait, 10);
			height = std::max(height - speed * step * 0.01, 7868.79);
			speed += 6.87 * step;
			p.now += std::chrono::milliseconds(10 * (wait - 1));
			p.s.Place(height);
			p.Pass();
		}
		p.s.Place(7868.79);
		p.s.Move(Motion::kOnGround);
		p.s.Stand("Material_Stone");
		p.Pass(40);
		Check(p.stopped.empty() && units(p) > 22000.0F && !p.log.Has("fall: forgotten"), std::format("a fall of three hundred meters, at {:.0f} units a second in the end, with a quarter of a second lost now and then: it's one fall, of {:.0f} units", speed, units(p)));
	}
	{
		Play p;  // down, and moved before what she's on was seen
		p.Pass(40);
		p.s.Move(Motion::kInAir);
		p.s.On(0, 0, 0);
		for (double height = 8218.79; height > 7868.79; height -= 10) {
			p.s.Place(height);
			p.Pass();
		}
		p.s.Place(7868.79);
		p.s.Move(Motion::kOnGround);
		p.Pass(2);
		p.s.Enter(p.s.Cell(0));
		p.s.Stand("Material_Stone");
		p.Pass(40);
		Check(serial(p) == 40.0F && p.log.Count("fall: forgotten, since she was moved somewhere else") == 1, "a landing that still waits for its ground as she's moved: forgotten too, and the log says so");
	}
	moved("she drifts six hundred units to the side in thirty passes: that's a fall", true, [](Play& p) { for (int i = 1; i <= 30; ++i) { p.s.Aside(20 * i); p.Pass(); } });
	moved("from one cell of her world into the next: so is that", true, [](Play& p) { p.s.Enter(p.s.Cell(p.s.world)); });
	moved("and one in which her cell can't be seen for a moment", true, [](Play& p) { p.s.Enter(0); p.Pass(3); p.s.Enter(p.s.cell); });
	{
		Play       p;
		const auto other = p.s.Controller("bhkCharProxyController");
		p.Pass(40);
		p.s.Move(Motion::kInAir);
		p.s.On(0, 0, 0);
		double height = 8218.79;
		for (; height > 7950; height -= 10) {
			p.s.Place(height);
			p.Pass();
		}
		Game::Put(p.s.middle + At::kController, other);
		p.s.controller = other;
		p.s.Move(Motion::kInAir);
		p.s.On(0, 0, 0);
		for (; height > 7868.79; height -= 10) {
			p.s.Place(height);
			p.Pass();
		}
		p.s.Place(7868.79);
		p.s.Move(Motion::kOnGround);
		p.s.Stand("Material_Stone");
		p.Pass(40);
		Check(serial(p) == 40.0F && p.stopped.empty(), "her controller changes in the middle of one: no landing");
	}
	{
		Play p;
		p.s.Set("_FallSeen", -5.0F);
		p.r.Restart();
		p.Pass(40);
		p.Fall(8218.79, 7868.79);
		Check(serial(p) == 242.0F, "from a number that's none, they go on from the highest there was");
		p.s.Set("_FallSerial", 15999800.0F);
		p.s.Set("_FallSeen", 15999800.0F);
		p.r.Restart();
		p.Pass(40);
		p.Fall(8218.79, 7868.79);
		const bool near = serial(p) == 15999901.0F;
		p.r.Restart();
		p.Pass(40);
		p.Fall(8218.79, 7868.79);
		Check(near && serial(p) == 15999800.0F && p.log.Last("landing ").ends_with("| not offered: there are no numbers left"), "and at sixteen million, where a float still counts by ones, they end: \"..." + p.log.Last("landing ").substr(p.log.Last("landing ").rfind('|')) + "\"");
	}
	{
		Play p(false);
		p.s.Global("DMT_GroundUnderfoot1", 0xFE001900, 0.0F);
		p.s.Fill();
		p.r.Learn(p.s.handler);
		p.Pass(40);
		p.Fall(8218.79, 7868.79);
		Check(p.stopped.empty() && p.Ground() == 1.0F && p.log.Has("not offered: there are no globals to offer it in"), "without the falls' own globals: the ground is written, and no landing is offered");
	}
	{  // she runs about at random: whatever happens, the globals keep their rules
		Play            p;
		std::mt19937    dice(20261223);
		const auto      roll = [&](int a_most) { return static_cast<int>(dice() % static_cast<unsigned>(a_most)); };
		double          height = 7868.79;
		float           highest = 41.0F;  // the number that was last on offer, or the highest of the two that a load brought back
		std::size_t     offered = 0, withdrawn = 0, late = 0;
		bool            right = true;
		p.Pass(40);
		for (int i = 0; i < 200000 && p.stopped.empty(); ++i) {
			if (roll(40) == 0) {
				const auto& entry = MaterialTable::kEntries[static_cast<std::size_t>(roll(156))];
				p.s.Stand(std::string{ entry.editorID }, std::array{ 1, 13, 17, 31, 30, 8 }[static_cast<std::size_t>(roll(6))]);
			}
			if (roll(60) == 0) {
				p.s.Move(static_cast<Motion>(std::array{ 0, 0, 0, 1, 2, 2, 4, 5, 8 }[static_cast<std::size_t>(roll(9))]));
			}
			if (i / 5000 % 3 != 0 && roll(200) == 0) {  // the scripts take what's on offer, but for fifty seconds now and then they don't come round to it
				p.s.Set("_FallSeen", serial(p));
			}
			if (serial(p) < highest && roll(2000) == 0) {  // or take one that's been withdrawn
				p.s.Set("_FallSeen", highest);
				++late;
			}
			if (roll(3000) == 0) {
				highest = std::max(serial(p), p.s.Value("_FallSeen"));
				p.r.Restart();
			}
			p.world = roll(50) != 0;
			height += roll(61) - 30.5;
			p.s.Place(height);
			const auto wasUnits = units(p), wasClass = on(p), wasSerial = serial(p);
			p.Pass();
			const auto nowSerial = serial(p);
			if (nowSerial == wasSerial) {
				right = right && units(p) == wasUnits && on(p) == wasClass;
			} else if (nowSerial != p.s.Value("_FallSeen")) {
				++offered;
				right = right && nowSerial > highest && units(p) >= 140.0F && on(p) >= 0.0F && on(p) <= 5.0F;
				highest = nowSerial;
			} else {
				++withdrawn;
				right = right && units(p) == 0.0F;
			}
			right = right && p.Ground() >= -1.0F && p.Ground() <= 6.0F && p.Ground() == std::floor(p.Ground());
		}
		Check(p.stopped.empty() && right && offered > 100 && withdrawn > 20 && late > 5, std::format("half an hour at random: what's offered never changes under its number, no number is used twice, what's withdrawn has no height, and no global says what it shouldn't ({} landings offered, {} withdrawn, {} taken late)", offered, withdrawn, late));
	}
}

// --- Memory that says anything.

static void TestGoneWrong()
{
	std::printf("TEST 11. Memory gone wrong\n");
	{
		const auto     page = TakePage();
		const auto     at = reinterpret_cast<Address>(page) + 0x120;
		Memory::Reader reader;
		std::uint64_t  value = 0;
		Game::Put(at, 77.0F);
		MakePage(page, 2);
		const bool read = Memory::Copy(at, &value, 8), left = PageIs(page) == 2, wrote = Memory::Store(at, 5.0F), leftToo = PageIs(page) == 2, once = reader.Load(at, value, "a page with a guard on it");
		MakePage(page, 0);
		Check(!read && left && !wrote && leftToo && !once && Game::Get<float>(at) == 77.0F && reader.Fault().contains("0x80000001"), "a page with a guard on it, as at the end of a thread's stack: neither read nor written, and its guard is back on each time: \"" + reader.Fault() + "\"");
	}
	{
		// A guard page that's been given back in the meantime, and one that's there.
		const auto        page = TakePage();
		const auto        at = reinterpret_cast<Address>(page) + 0x100;
		constexpr Address kNowhere = 0x7FFF00000000;
		const auto        caught = [](std::uint32_t a_code, Address a_touched, Address a_at, std::size_t a_bytes, std::uint32_t a_numbers = 2) { return std::pair{ TellOfFault(a_code, a_touched, a_at, a_bytes, a_numbers) == a_code, Memory::Unguarded() }; };
		static_cast<void>(Memory::Unguarded());
		const auto        gone = caught(0x80000001, kNowhere, kNowhere, 8), back = caught(0x80000001, at + 8, at, 16), other = caught(0xC0000005, kNowhere, kNowhere, 8);
		const bool        guarded = PageIs(page) == 2;
		MakePage(page, 0);
		Check(gone.first && gone.second && back.first && !back.second && guarded && other.first && !other.second, "a page whose guard can't be put back is told of, and one that has it again isn't");
		bool untouched = true, told = true;
		for (const auto& [touched, from, bytes, numbers] : { std::tuple{ at - 1, at, std::size_t{ 16 }, 2U }, std::tuple{ at + 16, at, std::size_t{ 16 }, 2U }, std::tuple{ at + 8, Address{ 0 }, std::size_t{ 0 }, 2U }, std::tuple{ at + 8, at, std::size_t{ 16 }, 1U }, std::tuple{ at, ~Address{ 0 } - 7, std::size_t{ 8 }, 2U } }) {
			const auto one = caught(0x80000001, touched, from, bytes, numbers);
			told = told && one.first && one.second;
			untouched = untouched && PageIs(page) == 0;
		}
		Check(told && untouched, "and if the address that Windows names isn't in what was being read, or it names none, no page is changed, and that's told of too");
		std::thread([&] { static_cast<void>(TellOfFault(0x80000001, kNowhere, kNowhere, 8)); static_cast<void>(TellOfFault(0xC0000005, kNowhere, kNowhere, 8)); }).join();
		static_cast<void>(TellOfFault(0xC0000005, kNowhere, kNowhere, 8));
		const bool first = Memory::Unguarded(), again = Memory::Unguarded();
		Check(first && !again, "whichever thread it was on, and whatever faults come after it; and once it's been asked for, it's done with");
	}
	{
		Game           game;
		Memory::Reader reader;
		const auto     line = Game::PartsOf("TESNPC");
		const auto     whole = game.Take(0x300);
		Game::Put(whole, game.Class(line));
		Game::Put(whole + 0x158, game.Class(line, true, 0x158));
		const auto &its = reader.ClassAt(game.Image(), whole), &part = reader.ClassAt(game.Image(), whole + 0x158);
		Check(its.name == "TESNPC" && its.within == 0 && its.form && part.name == "TESNPC+158" && part.within == 0x158 && !part.form && part.Where("BGSKeywordForm") == 0x158, "an address in the middle of an object leads to no object, but to a part of one: \"" + part.name + "\"");
	}
	Play                         whole(true, false);  // one made-up game, put right again after each round
	auto&                        s = whole.s;
	const auto                   from = s.game.memory.data();
	const std::vector<std::byte> kept(from, from + s.game.used), image = s.game.block;
	std::vector<std::byte>       shadow;  // the game as it is but for what the plugin writes
	std::mt19937_64              dice(20261224);
	const auto                   roll = [&](std::uint64_t a_most) { return dice() % a_most; };
	std::vector<Address>         objects{ s.player, s.race, s.base, s.process, s.middle, s.controller, s.handler };
	for (const auto& more : { s.files, s.materials, s.layers, s.globals }) {
		objects.insert(objects.end(), more.begin(), more.end());
	}
	std::map<std::string, int> ends;
	int                        elsewhere = 0, outside = 0, stops = 0;
	double                     longest = 0.0;
	constexpr int              kRounds = 20000;
	for (int round = 0; round < kRounds; ++round) {
		std::ranges::copy(kept, from);
		std::ranges::copy(image, s.game.block.data());
		const auto spoil = [&] {
			for (auto many = 1 + roll(6); many != 0; --many) {
				Address at = 0;
				switch (roll(8)) {
				case 0: at = s.playerSlot; break;
				case 1: at = s.player + roll(0x1000); break;
				case 2: at = s.controller + roll(0x480); break;
				case 3: at = s.handler + roll(0x1100); break;
				case 4: at = std::array{ s.process + roll(0x100), s.middle + At::kController, s.player + At::kProcess, s.process + At::kMiddleHigh }[roll(4)]; break;
				case 5: at = reinterpret_cast<Address>(s.game.block.data()) + roll(s.game.block.size() - 8); break;  // the class records themselves
				case 6: at = objects[roll(objects.size())] + roll(0x80); break;
				default: at = reinterpret_cast<Address>(from) + roll(kept.size() - 8); break;
				}
				at &= roll(4) == 0 ? ~Address{ 0 } : ~Address{ 7 };
				switch (roll(8)) {
				case 0: Game::Put(at, std::uint64_t{ 0 }); break;
				case 1: Game::Put(at, ~std::uint64_t{ 0 }); break;
				case 2: Game::Put(at, dice()); break;
				case 3: Game::Put(at, static_cast<std::uint32_t>(dice())); break;
				case 4: Game::Put(at, static_cast<std::uint32_t>(roll(40))); break;
				case 5: Game::Put(at, objects[roll(objects.size())] + (roll(3) == 0 ? roll(0x200) : 0)); break;
				case 6: Game::Put(at, reinterpret_cast<Address>(from) + s.game.memory.size() - 1 - roll(16)); break;
				default: Game::Put(at, std::numeric_limits<float>::quiet_NaN()); break;
				}
			}
		};
		Log               log;
		Underfoot::Runner r(s.Sources(), log.tell);
		std::string       stopped;
		auto              now = Clock::time_point{} + 1h;
		const auto        pass = [&](int a_many) { for (; a_many > 0 && stopped.empty(); --a_many) { now += 10ms; stopped = r.Pass(now, 7); } };
		const bool        early = roll(3) == 0;  // before the records are read, or in the middle of a session
		const auto        began = Clock::now();
		if (early) {
			spoil();
		} else {
			r.Learn(s.handler);
			pass(static_cast<int>(roll(40)));
			spoil();
		}
		shadow.assign(from, from + kept.size());
		const auto both = [&](Address a_at, auto a_value) { Game::Put(a_at, a_value); std::memcpy(shadow.data() + (a_at - reinterpret_cast<Address>(from)), &a_value, sizeof(a_value)); };
		if (early) {
			r.Learn(s.handler);
		}
		pass(20);
		for (int leap = 0; leap < 2; ++leap) {  // up, down and on her feet again
			both(s.controller + At::kMotion, 2);
			for (int i = 0; i < 6; ++i) {
				both(s.player + At::kPosition + 8, 8300.0F - 60.0F * static_cast<float>(i));
				pass(1);
			}
			both(s.controller + At::kMotion, 0);
			pass(12);
			if (roll(2) == 0) {
				r.Restart();
			}
		}
		longest = std::max(longest, std::chrono::duration<double>(Clock::now() - began).count());
		// Nothing but the values of our own globals may have changed.
		for (const auto& [name, at] : s.ours) {
			if (name.starts_with("DMT_")) {
				std::memcpy(shadow.data() + (at + Globals::At::kValue - reinterpret_cast<Address>(from)), reinterpret_cast<const void*>(at + Globals::At::kValue), sizeof(float));
			}
		}
		elsewhere += std::memcmp(shadow.data(), from, kept.size()) != 0;
		const auto kind = std::to_underlying(r.Settled());
		outside += kind < -1 || kind > 6;
		stops += !stopped.empty();
		++ends[stopped.empty() ? "it goes on" : stopped.substr(0, stopped.find_first_of(":(\""))];
	}
	Check(elsewhere == 0 && outside == 0, std::format("{} rounds with something of the game's gone wrong: {} times it stops, and never is anything written but our own globals' values", kRounds, stops));
	Check(longest < 1.0, std::format("and it never hangs: the longest round took {:.0f} ms", longest * 1000.0));
	std::vector<std::pair<int, std::string>> most;
	for (const auto& [how, many] : ends) {
		most.emplace_back(many, how);
	}
	std::ranges::sort(most, std::greater{});
	for (std::size_t i = 0; i < most.size() && i < 12; ++i) {
		std::printf("        | %5d  %s\n", most[i].first, most[i].second.c_str());
	}
}

// Plays a log of an older build's (0.3.2 to 0.3.8, which wrote a line for each change under her) to this one: what
// the game said then, ten milliseconds at a time, and what this build would have made of it.
static int Replay(const std::string& a_path)
{
	Play          p;
	std::ifstream in(a_path, std::ios::binary);
	std::string   line;
	const auto    after = [&](std::string_view a_text) { const auto at = line.find(a_text); return at == std::string::npos ? std::string{} : line.substr(at + a_text.size()); };
	const auto    clock = [&] { const auto two = [&](std::size_t a_at) { return std::atoi(line.substr(a_at, 2).c_str()); }; return std::chrono::hours(24 * two(9) + two(12)) + std::chrono::minutes(two(15)) + std::chrono::seconds(two(18)) + std::chrono::milliseconds(std::atoi(line.substr(21, 3).c_str())); };
	std::map<std::uint32_t, std::uint32_t> forms;  // the form that each number of the game's stands for
	while (std::getline(in, line)) {
		if (const auto number = after("ground: material 0x"), form = after("-> form 0x"); !number.empty() && !form.empty()) {
			forms[static_cast<std::uint32_t>(std::stoul(number.substr(0, 8), nullptr, 16))] = static_cast<std::uint32_t>(std::stoul(form.substr(0, 8), nullptr, 16));
		}
	}
	for (const auto& [number, form] : forms) {
		for (const auto material : p.s.materials) {
			if (Game::Get<std::uint32_t>(material + Materials::At::kFormID) == form) {
				Game::Put(material + Materials::At::kNumber, number);
			}
		}
	}
	p.r.Learn(p.s.handler);
	in.clear();
	in.seekg(0);
	std::size_t                             raw = 0;
	std::map<int, std::chrono::milliseconds> spent;
	std::optional<std::chrono::milliseconds> last;
	while (std::getline(in, line) && p.stopped.empty()) {
		if (line.size() < 40 || line[0] != '[') {
			continue;
		}
		const auto now = clock();
		if (last && now > *last) {
			for (auto left = std::min(now - *last, std::chrono::milliseconds(120000)); left >= 10ms; left -= 10ms) {
				p.Pass();
				spent[static_cast<int>(p.Ground())] += 10ms;
			}
		}
		last = now;
		if (line.contains("game loaded: the reading restarts")) {
			p.r.Restart();
		}
		const auto number = after("ground: material 0x");
		if (number.empty()) {
			continue;
		}
		++raw;
		const auto before = p.log.lines.size();
		p.s.On(static_cast<std::uint32_t>(std::stoul(number.substr(0, 8), nullptr, 16)), std::atoi(after("| layer ").c_str()), static_cast<std::uint8_t>(std::atoi(after("support state ").c_str())));
		p.s.Place(std::atof(after("her height ").c_str()));
		Game::Put(p.s.controller + At::kWaterHeight, static_cast<float>(std::atof(after("water height ").c_str())));
		static_cast<void>(before);
	}
	for (const auto& one : p.log.lines) {
		if (one.starts_with("ground: ")) {
			std::printf("%s\n", one.c_str());
		}
	}
	std::string shares;
	for (const auto& [kind, time] : spent) {
		shares += std::format(" {} {:.1f} min,", Ground::NameOf(static_cast<Kind>(kind)), std::chrono::duration<double>(time).count() / 60);
	}
	std::printf("%zu changes in the old log, %zu settled here;%s %s\n", raw, p.log.Count("changes under her since"), shares.c_str(), p.stopped.c_str());
	return 0;
}

#include "lists_test.h"

// --- What she has on her feet.

static void TestKinds()
{
	std::printf("TEST 13. What a thing is, by a list's word and by its own name\n");
	using Fk = Feet::Kind;
	const std::map<std::string, Fk> words{ { "bare", Fk::kBare }, { "none", Fk::kBare }, { "socks", Fk::kSocks }, { "sock", Fk::kSocks }, { "thin socks", Fk::kThinSocks }, { "thick sock", Fk::kThickSocks }, { "tape", Fk::kTape }, { "footwraps", Fk::kFootwraps }, { "sole cover", Fk::kSoleCovers },
		{ "shoes", Fk::kShoes }, { "shoe", Fk::kShoes }, { "sandals", Fk::kSandals }, { "flip-flops", Fk::kFlipFlops }, { "flip flop", Fk::kFlipFlops }, { "sneakers", Fk::kSneakers }, { "flats", Fk::kFlats }, { "soft soles", Fk::kSoftSoles }, { "moccasins", Fk::kSoftSoles }, { "slipper", Fk::kSoftSoles },
		{ "heels", Fk::kHeels }, { "wedge", Fk::kWedges }, { "boots", Fk::kBoots }, { "skates", Fk::kSkates } };
	bool all = true;
	for (const auto& [word, kind] : words) {
		all &= Kinds::ByWord(word) == kind;
	}
	Check(all && !Kinds::ByWord("loafers") && !Kinds::ByWord("") && !Kinds::ByWord("bares") && !Kinds::ByWord("shoess"), std::format("{} words of a list, one or many; and what isn't one of them is nothing", words.size()));
	const std::map<Fk, int> numbers{ { Fk::kNotYet, -2 }, { Fk::kNone, -1 }, { Fk::kBare, 0 }, { Fk::kSocks, 100 }, { Fk::kThinSocks, 101 }, { Fk::kThickSocks, 102 }, { Fk::kTape, 200 }, { Fk::kFootwraps, 201 }, { Fk::kSoleCovers, 202 }, { Fk::kShoes, 300 }, { Fk::kSandals, 301 }, { Fk::kFlipFlops, 302 },
		{ Fk::kSneakers, 303 }, { Fk::kFlats, 304 }, { Fk::kSoftSoles, 305 }, { Fk::kHeels, 306 }, { Fk::kWedges, 307 }, { Fk::kBoots, 308 }, { Fk::kSkates, 309 }, { Fk::kUnknown, 900 } };
	const std::map<Fk, std::string_view> names{ { Fk::kFlipFlops, "flip-flops" }, { Fk::kSoftSoles, "soft soles" }, { Fk::kFootwraps, "footwraps" }, { Fk::kBare, "nothing on her feet" }, { Fk::kUnknown, "something unknown" } };
	Check(std::ranges::all_of(names, [](const auto& a_one) { return Kinds::NameOf(a_one.first) == a_one.second; }), "each has a name for the log");
	Check(std::ranges::all_of(numbers, [](const auto& a_one) { return Kinds::Number(a_one.first) == a_one.second && Kinds::NameOf(a_one.first) != "a number that's none"; }) && Kinds::IsShoes(Fk::kShoes) && Kinds::IsShoes(Fk::kSkates) && !Kinds::IsShoes(Fk::kSoleCovers) && !Kinds::IsShoes(Fk::kUnknown), "the numbers are the design's, and can't change");
	struct Row { std::initializer_list<int> slots; std::string_view name, model; Fk kind; };
	const std::string_view someones = R"(Armor\Someone\boots_f.nif)";
	for (const auto& row : std::initializer_list<Row>{
			 { { 54 }, "Converse Shoes (Slot 54)", "", Fk::kShoes }, { { 57 }, "Combat Boots", R"(Armor\Someone\bootsF.nif)", Fk::kShoes }, { { 55 }, "Aria", R"(Clothes\Aria\AriaHighHeels_1.nif)", Fk::kShoes }, { { 55 }, "Aria", R"(Clothes\Aria\ariacombatboots_f.nif)", Fk::kShoes },
			 { { 58 }, "Flip-Flops, Teal", "", Fk::kShoes }, { { 54 }, "Survivalist Backpack", R"(Props\Backpacks\bp01.nif)", Fk::kBare }, { { 54 }, "Bandolier", "", Fk::kBare }, { { 55 }, "Hip Holster (Right)", "", Fk::kBare }, { { 58 }, "Slung Hunting Rifle", "", Fk::kBare },
			 { { 44 }, "Marine Armor Left Leg", "", Fk::kBare }, { { 54 }, "Wagon Wheel", "", Fk::kUnknown }, { { 54 }, "Socket Set", "", Fk::kUnknown }, { { 54 }, "Reboots", "", Fk::kUnknown }, { { 54 }, "Boot Knife", "", Fk::kBare }, { { 58 }, "Slung Pump Shotgun", "", Fk::kBare },
			 { { 54 }, "Boots and Backpack", "", Fk::kUnknown }, { { 54 }, "Leg Straps", someones, Fk::kUnknown }, { { 54 }, "Leather Belt", someones, Fk::kUnknown }, { { 55 }, "Aria", R"(Clothes\Shoes\aria_f.nif)", Fk::kShoes }, { { 55 }, "Aria", "Clothes/Bags/aria_f.nif", Fk::kBare },
			 { { 55 }, "Aria Bag", R"(Clothes\Shoes\aria_f.nif)", Fk::kBare }, { { 57 }, "Sleeping Bag, Rolled", "", Fk::kBare }, { { 56 }, "Wool Socks", "", Fk::kSocks }, { { 56 }, "Sandals with Socks", "", Fk::kShoes }, { { 57 }, "VTX-07", R"(VTX\vtx07_F.nif)", Fk::kUnknown },
			 { { 33 }, "Vault 111 Jumpsuit", "", Fk::kShoes }, { { 33, 39 }, "Summer Dress (Barefoot)", "", Fk::kBare }, { { 46 }, "Bowler Hat", "", Fk::kBare }, { { 46 }, "Something Else", "", Fk::kBare }, { { 36 }, "Red Sneakers", "", Fk::kShoes }, { { 36 }, "Boots and Vest", "", Fk::kBare },
			 { { 58 }, "Glow Nails, Green", "", Fk::kBare }, { { 58 }, "Glowing Toenails", "", Fk::kBare }, { { 57 }, "Gold Anklet", "", Fk::kBare }, { { 57 }, "Toe Rings", "", Fk::kBare }, { { 57 }, "Ankle Chain", "", Fk::kBare }, { { 57 }, "Foot Jewelry", "", Fk::kBare }, { { 57 }, "Pedicure", "", Fk::kBare },
			 { { 54 }, "Lederstiefel", "", Fk::kUnknown }, { { 54 }, "HDBoots2", "", Fk::kShoes }, { { 54 }, "HDBoot", "", Fk::kShoes }, { { 54 }, "Barefoot Boots", "", Fk::kUnknown }, { { 54 }, "", "", Fk::kUnknown }, { { 61 }, "Heeled Thing", "", Fk::kUnknown }, { { 54 }, "Glasses Case", "", Fk::kBare } }) {
		std::uint32_t slots = 0;
		for (const int slot : row.slots) {
			slots |= Kinds::Slot(static_cast<std::uint32_t>(slot));
		}
		const auto guess = Kinds::ByName(false, slots, row.name, row.model);
		Check(guess.kind == row.kind && !guess.why.empty(), std::format("\"{}\"{}: {}, {}", row.name, row.model.empty() ? "" : std::format(" {}", row.model), Kinds::NameOf(guess.kind), guess.why));
	}
	bool each = true;
	for (std::uint32_t slot = 30; slot <= 61; ++slot) {
		const bool may = slot == 39 || slot == 40 || slot == 44 || slot == 45 || (slot >= 54 && slot <= 59) || slot == 61;
		each &= slot == 33 || (Kinds::ByName(false, Kinds::Slot(slot), "Lederstiefel", "").kind == Fk::kUnknown) == may;
	}
	Check(each, "a thing that no word tells of is unknown on the legs, 54 to 59 and 61, and nothing to do with her feet anywhere else");
	Check(Kinds::ByName(true, Kinds::Slot(44), "Something Riveted", "").kind == Fk::kBare && Kinds::ByName(true, Kinds::kBody, "Vault Suit", "").kind == Fk::kShoes, "the game's own things: nothing on her feet off the body's slot, and an outfit has its shoes");
}

// Her clothes are only looked at on the game's main thread.
struct Dressed : Play
{
	void Pass(int a_many = 1, std::uint32_t a_thread = 1) { Play::Pass(a_many, a_thread); }
};

static void TestFeet()
{
	std::printf("TEST 14. What she has on, from the game's memory to the global\n");
	constexpr std::uint32_t kBareWord = 0x0B000800, kSockWord = 0x0B000801, kThird = 0x0B000802;
	const auto line = [](std::string a_kind, std::string a_from, std::size_t a_at, bool a_keyword = false) { return Lists::Height{ std::nullopt, "somewhere else", a_kind == "bare" || a_kind == "none", a_keyword, 0, a_at, a_kind, std::move(a_from) }; };
	const auto shows = [](Dressed& a_play, float a_number, const std::string& a_what) {
		a_play.Pass(40);
		Check(a_play.stopped.empty() && a_play.s.Feet() == a_number, std::format("{}: {:g}; \"{}\"", a_what, a_play.s.Feet(), a_play.log.Last("worn: ")));
	};
	{
		Dressed p;
		p.s.Wardrobe();
		p.r.Learn(p.s.handler);
		Lists::Heights lines{ { kBareWord, line("bare", "Barefoot.txt, line 1", 1, true) }, { kSockWord, line("thin socks", "Socks.txt, line 1", 2, true) }, { 0x0B000910, line("tape", "Tape.txt, line 1", 3) }, { 0xFE042805, line("wedges", "Wedges.txt, line 4: Toy-Block Wedge", 4) }, { 0xFE042806, line("loafers", "Wedges.txt, line 5", 5) } };
		p.r.Give(lines, { 0x00, 0x03 });
		Check(p.s.Feet() == -2.0F, "the game's data has loaded, and nothing is known yet: -2");
		shows(p, 0, "her skin alone");
		const auto converse = p.s.Armor(0x1C000801, "Converse Shoes (Slot 54)"), backpack = p.s.Armor(0x1D000801, "Survivalist Backpack"), wedges = p.s.Armor(0xFE042805, "Toy-Block Wedge, Crossed"), loafers = p.s.Armor(0xFE042806, "Aria"), socks = p.s.Armor(0x0B000901, "Bobby", { kSockWord }), tape = p.s.Armor(0x0B000910, "Tape"), suit = p.s.Armor(0x0001942D, "Vault 111 Jumpsuit"), dress = p.s.Armor(0x0B000940, "Agatha's Dress", { 0x000A0000, kBareWord }), thing = p.s.Armor(0x1E000801, "VTX-07"), leg = p.s.Armor(0x0301F000, "Riveted Boot");
		// The design's looks, one after the other.
		p.s.Wear({ 54 }, converse);
		shows(p, 300, "a pair on no list, by its name");
		p.s.Wear({ 54 }, backpack);
		shows(p, 0, "a backpack on the very same slot");
		p.s.Wear({ 57 }, converse);
		shows(p, 300, "and the pair on another");
		p.s.Off({ 54, 57 });
		p.s.Wear({ 33, 39 }, dress);
		shows(p, 0, "a dress that says by a listed keyword that it has no shoes");
		p.s.Wear({ 33, 39 }, dress, p.s.Copy({ 0x000A0000 }));
		shows(p, 300, "switched to Shod at the workbench: this copy has lost the keyword");
		Check(p.log.Last("worn: ").contains("0B000940 \"Agatha's Dress\" on 33 39: 300, shoes: this copy has lost the keyword 0B000800, by Barefoot.txt, line 1"), "        \"" + p.log.Last("worn: ") + "\"");
		p.s.Wear({ 33, 39 }, dress, p.s.Copy({ 0x000A0000, kBareWord }));
		shows(p, 0, "and back");
		// The outfit of his log, 26 December, 12:19 a.m.: two slots of its own, and its parts on six more.
		const auto part = p.s.Part(0xFE01F833);
		p.s.Wear({ 34 }, dress, p.s.Copy({ 0x000A0000, kBareWord }));
		p.s.Wear({ 37, 38, 39, 40, 44, 45 }, part);
		shows(p, 0, "an outfit whose parts lie on her legs' slots, too");
		Check(!p.log.Has("FE01F833") && !p.log.Has("25000835"), "        and neither they nor her skin's own parts are things that she wears");
		p.s.Off({ 37, 38, 39, 40, 44, 45 });
		p.s.Wear({ 34 }, p.s.skin);
		p.s.Wear({ 56 }, socks);
		shows(p, 101, "socks");
		p.s.Wear({ 57 }, tape);
		shows(p, 200, "tape over them");
		p.s.Wear({ 33, 39 }, suit);
		shows(p, 300, "a jumpsuit of the game's over the tape");
		p.s.Wear({ 54 }, wedges);
		shows(p, 307, "wedges over that: a pair of its own comes before the shoes that are drawn on");
		p.s.Wear({ 54 }, loafers);
		shows(p, 300, "a pair whose kind in the list is a word that this build doesn't know");
		p.s.Off({ 54 });
		p.s.Wear({ 33, 39 }, dress);
		p.s.Wear({ 55 }, thing);
		shows(p, 900, "a thing that nobody can place, over socks and tape");
		p.s.Wear({ 54 }, wedges);
		shows(p, 307, "and with wedges as well: shoes come first");
		p.s.Off({ 54, 55, 56, 57 });
		p.s.Wear({ 44 }, leg);
		shows(p, 0, "one of the game's own things on her leg, whatever it's called");
		p.s.Off({ 44 });
		p.s.Wear({ 55 }, thing, 0, p.s.Model(R"(Data\Meshes\Clothes\A folder with a long name, and another\And one more, so that it's past sixty-three\VTX\HighHeels.nif)"));
		shows(p, 300, "a thing that only its model's path tells of");
		p.s.Off({ 55 });
		Game::Put(p.s.race + Guard::At::kFormID, 0x0001D31EU);
		shows(p, 300, "in power armor, by the race that the game lends her");
		Game::Put(p.s.race + Guard::At::kFormID, 0x00013746U);
		shows(p, 0, "and out of it");
		p.s.Wear({ 41 }, p.s.Armor(0x00154ABC, "T-60 Torso", { 0x0004D8A1 }));
		shows(p, 300, "a piece of it, by its keyword");
		p.s.Off({ 41 });
		// A swap, one pair off and the next on.
		p.s.Wear({ 54 }, converse);
		p.Pass(40);
		p.s.Off({ 54 });
		bool never = true;
		for (int i = 0; i < 12; ++i) {  // under a quarter of a second
			p.Pass();
			never &= p.s.Feet() == 300.0F;
		}
		p.s.Wear({ 54 }, wedges);
		for (int i = 0; i < 12; ++i) {
			p.Pass();
			never &= p.s.Feet() == 300.0F;
		}
		p.Pass(30);
		Check(never && p.s.Feet() == 307.0F, "a swap never reads as bare feet");
		// A line for the item comes before one for its keyword, and of two keywords' lines the later counts.
		const auto two = p.s.Armor(0x0B000950, "Thing", { kSockWord, kThird }), other = p.s.Armor(0x0B000951, "Thing", { kThird, kSockWord });
		lines[kThird] = line("boots", "Later.txt, line 9", 9, true);
		p.r.Give(lines, { 0x00, 0x03 });
		p.s.Wear({ 54 }, two);
		shows(p, 308, "two listed keywords on one thing: the later line counts");
		p.s.Wear({ 54 }, other);
		shows(p, 308, "        whichever comes first on it");
		lines[0x0B000951] = line("none", "Mine.txt, line 1", 10);
		p.r.Give(lines, { 0x00, 0x03 });
		shows(p, 0, "its own line, read once more, comes before both");
		lines[0x0B000951] = Lists::Height{ 1.0F, "Heights.txt, line 1" };
		p.r.Give(lines, { 0x00, 0x03 });
		shows(p, 308, "but not if it only gives a height");
		p.s.Wear({ 54 }, thing, p.s.Copy({ kThird }));
		shows(p, 308, "a copy that has got a listed keyword at the workbench");
		p.s.Wear({ 54 }, two, p.s.Copy({}));
		shows(p, 900, "a pair that has lost its own: nobody can place it, by its name");
		// What the looks above couldn't tell apart, each with nothing else on that would say the same.
		p.s.Wear({ 54 }, loafers);
		shows(p, 300, "the pair with the unknown word, over a dress without shoes: shoes, and never bare feet");
		const auto marked = p.s.Armor(0x0B000952, "Thing"), summer = p.s.Armor(0x0B000953, "Summer Dress (Barefoot)", { kBareWord });
		lines[0x0B000952] = line("none", "Mine.txt, line 2", 11);
		p.r.Give(lines, { 0x00, 0x03 });
		p.s.Wear({ 54 }, marked);
		shows(p, 0, "a thing that its own line calls bare");
		p.s.Wear({ 54 }, marked, p.s.Copy({ kThird }));
		shows(p, 308, "what a copy of it has got at the workbench comes before that line");
		p.s.Off({ 54 });
		p.s.Wear({ 33, 39 }, summer);
		shows(p, 0, "an outfit whose name says barefoot, and whose keyword does");
		p.s.Wear({ 33, 39 }, summer, p.s.Copy({}));
		shows(p, 300, "and the copy that has lost it at the workbench has its shoes, whatever its name says");
	}
	{
		// The copy's data, wrong or in the same place anew.
		Dressed p;
		p.s.Wardrobe();
		p.r.Learn(p.s.handler);
		p.r.Give({ { kBareWord, line("bare", "Barefoot.txt, line 1", 1, true) } }, {});
		const auto dress = p.s.Armor(0x0B000940, "Dress", { kBareWord });
		const auto here = p.s.Copy({ kBareWord }), form = Game::Get<Address>(here + Worn::At::kCopyKeywords);
		p.s.Wear({ 33 }, dress, here);
		shows(p, 0, "a copy with the keyword");
		Game::Put(form + Worn::At::kKeywords + 8, 0U);
		p.Pass(120);
		Check(p.s.Feet() == 300.0F && p.stopped.empty(), "it loses it in the very same place: seen within a second, and settled a moment later");
		double longest = 0.0;
		for (int i = 0; i < 6; ++i) {
			const float then = i % 2 == 0 ? 0.0F : 300.0F;
			Game::Put(form + Worn::At::kKeywords + 8, i % 2 == 0 ? 1U : 0U);
			int passes = 0;
			for (; p.s.Feet() != then && passes < 200; ++passes) {
				p.Pass();
			}
			longest = std::max(longest, passes / 100.0);
			p.Pass(7);
		}
		Check(p.stopped.empty() && longest > 0.5 && longest < 1.5, std::format("such a change is looked for once a second, and not in every pass: {:.2f} seconds at the longest, a quarter of one to settle among them", longest));
		const auto odd = p.s.Copy({}), wrong = p.s.Copy({}), none = p.s.Copy({}), back = p.s.Copy({});
		Game::Put(odd, p.s.game.Class({ "InstanceData@TESObjectWEAP", "TBO_InstanceData" }));
		const auto strange = p.s.game.Take(0x40);
		Game::Put(strange, p.s.game.Class({ "BGSSkinForm", "BaseFormComponent" }));
		Game::Put(strange + Worn::At::kKeywords, Address{ 0x7FF123450000 });
		Game::Put(strange + Worn::At::kKeywords + 8, 5U);
		Game::Put(wrong + Worn::At::kCopyKeywords, strange);
		Game::Put(none + Worn::At::kCopyKeywords, Address{ 0 });
		Game::Put(back + Worn::At::kCopyKeywords, dress + Worn::At::kArmorKeywords - Worn::At::kKeywords);
		Game::Put(dress + Worn::At::kArmorKeywords - Worn::At::kKeywords, p.s.game.Class(Game::PartsOf("TESObjectARMO"), true, 0x208));
		for (const auto& [copy, what, says] : { std::tuple{ odd, "a weapon's data", "; a \"InstanceData@TESObjectWEAP\" for this copy" }, std::tuple{ wrong, "something else where its keywords should be, with a pointer to nowhere in it", "; a \"BGSSkinForm\" where this copy's keywords should be" }, std::tuple{ none, "none at all", "" }, std::tuple{ back, "the way back into the record", "" } }) {
			p.s.Wear({ 33 }, dress, copy);
			p.Pass(100);
			const auto said = p.log.Last("worn: ");
			Check(p.stopped.empty() && p.s.Feet() == 0.0F && (says[0] == '\0' ? !said.contains("; a \"") : said.ends_with(says)), std::format("{}: the record's keywords count; \"{}\"", what, said));
		}
	}
	{
		// Who may be read, and when.
		Dressed p;
		p.s.Wardrobe();
		p.r.Learn(p.s.handler);
		const auto boots = p.s.Armor(0x1C000801, "Boots");
		p.s.Wear({ 54 }, boots);
		p.Pass(5);
		const bool early = p.s.Feet() == -2.0F;
		p.Pass(40);
		Check(early && p.s.Feet() == 300.0F, "after a load it's -2 until something has held for a quarter of a second");
		p.r.Restart();
		Check(p.s.Feet() == -2.0F, "and again after the next");
		p.Pass(40);
		Game::Put(p.s.player + Worn::At::kBiped, Address{ 0 });
		p.Pass(60);
		Check(p.stopped.empty() && p.s.Feet() == 300.0F, "no table of her clothes for a second: what had settled stands");
		Game::Put(p.s.player + Worn::At::kBiped, p.s.game.Take(0x10 + Worn::kSlotCount * Worn::At::kSlotSize));
		p.Pass(60);
		Check(p.stopped.empty() && p.s.Feet() == 300.0F, "nor does an empty one, without even her skin, mean bare feet");
		p.r.Restart();
		p.Pass(60);
		Check(p.stopped.empty() && p.s.Feet() == -2.0F, "and if nothing had, it stays at -2");
		Game::Put(p.s.player + Worn::At::kBiped, p.s.table);
		p.Pass(40);
		const auto child = p.s.Race(0x00012345, 0x0C02A15F, {});
		Game::Put(p.s.player + Guard::At::kRace, child);
		Game::Put(p.s.player + Worn::At::kBiped, Address{ 0x7FF123450000 });  // reading it would stop the plugin
		p.Pass(3);
		const bool none = p.s.Feet() == -1.0F;
		p.Pass(100);
		Check(none && p.s.Feet() == -1.0F && p.stopped.empty() && p.log.Has("footwear: no reading, since she may not be read"), "a child: -1 at once, and nothing of what she has on is read");
		Game::Put(p.s.player + Guard::At::kRace, p.s.race);
		Game::Put(p.s.player + Worn::At::kBiped, p.s.table);
		p.Pass(40);
		Check(p.s.Feet() == 300.0F, "a grown woman again: read again");
		p.Pass(40, 2);
		Game::Put(p.s.player + Worn::At::kBiped, Address{ 0x7FF123450000 });
		p.Pass(40, 2);
		Check(p.stopped.empty() && p.s.Feet() == 300.0F, "a pass on another thread than the game's main one doesn't look at her clothes");
		p.Pass(10);
		Check(p.stopped.empty() && p.s.Feet() == -1.0F && p.log.Last("footwear: ").contains("0xC0000005"), "a table that can't be read: -1 for the rest of the session, \"" + p.log.Last("footwear: ") + "\"");
		Game::Put(p.s.player + Worn::At::kBiped, p.s.table);
		p.s.Stand("MaterialGrass");
		p.Pass(60);
		const bool ground = p.Ground() == 0.0F && p.s.Feet() == -1.0F;
		p.r.Restart();
		const bool after = p.s.Feet() == -1.0F;
		p.Pass(60);
		Check(ground && after && p.stopped.empty() && p.s.Feet() == -1.0F && p.Ground() == 0.0F && p.log.Count("for the rest of the session") == 1, "the ground goes on without it, and a load doesn't bring it back");
	}
	{
		// A plugin that stops, and each pointer of a thing that she wears led nowhere, once.
		const auto broken = [&](const std::string& a_what, const std::function<void(Dressed&, Address, Address, Address)>& a_break) {
			Dressed p;
			p.s.Wardrobe();
			p.r.Learn(p.s.handler);
			p.r.Give({ { kBareWord, line("bare", "Barefoot.txt, line 1", 1, true) } }, {});
			const auto dress = p.s.Armor(0x0B000940, "Dress", { kBareWord, 0x000A0000 }), copy = p.s.Copy({ kBareWord }), model = p.s.Model("Clothes\\Dress.nif");
			p.s.Wear({ 33 }, dress, copy, model);
			a_break(p, dress, copy, model);
			p.Pass(60);
			Check(p.stopped.empty() && p.s.Feet() == -1.0F && p.Ground() == 1.0F && p.log.Has("no reading for the rest of the session"), a_what + ": \"" + p.log.Last("footwear: ") + "\"");
		};
		const Address nowhere = 0x7FF123450000;
		broken("a thing that lies nowhere", [&](Dressed& p, Address, Address, Address) { p.s.Wear({ 33 }, nowhere); });
		broken("its name", [&](Dressed&, Address a_dress, Address, Address) { Game::Put(a_dress + Worn::At::kName, nowhere); });
		broken("its keywords", [&](Dressed&, Address a_dress, Address, Address) { Game::Put(a_dress + Worn::At::kArmorKeywords, nowhere); });
		broken("one of them", [&](Dressed&, Address a_dress, Address, Address) { Game::Put(Game::Get<Address>(a_dress + Worn::At::kArmorKeywords), nowhere); });
		broken("what the game keeps for this copy", [&](Dressed& p, Address a_dress, Address, Address a_model) { p.s.Wear({ 33 }, a_dress, nowhere, a_model); });
		broken("its form of keywords", [&](Dressed&, Address, Address a_copy, Address) { Game::Put(a_copy + Worn::At::kCopyKeywords, nowhere); });
		broken("the list in there", [&](Dressed&, Address, Address a_copy, Address) { Game::Put(Game::Get<Address>(a_copy + Worn::At::kCopyKeywords) + Worn::At::kKeywords, nowhere); });
		broken("its model", [&](Dressed& p, Address a_dress, Address a_copy, Address) { p.s.Wear({ 33 }, a_dress, a_copy, nowhere); });
		broken("the model's path", [&](Dressed&, Address, Address, Address a_model) { Game::Put(a_model + Worn::At::kModelPath, nowhere); });
		// Numbers that can't be: passed over, and nothing is read by them.
		Dressed p;
		p.s.Wardrobe();
		p.r.Learn(p.s.handler);
		p.r.Give({ { kBareWord, line("bare", "Barefoot.txt, line 1", 1, true) } }, {});
		const auto dress = p.s.Armor(0x0B000940, "Barefoot Dress", { kBareWord });
		Game::Put(dress + Worn::At::kArmorKeywords + 8, 100000U);
		p.s.Wear({ 33 }, dress);
		shows(p, 0, "a hundred thousand keywords are none, and its name says it");
		p.r.Quiet();
		Check(p.s.Feet() == -1.0F, "and a plugin that has stopped says -1");
	}
	{
		Dressed p;
		p.s.Wardrobe("");
		p.r.Learn(p.s.handler);
		Game::Put(p.s.player + Worn::At::kBiped, Address{ 0x7FF123450000 });
		p.Pass(100);
		Check(p.stopped.empty() && !p.r.ReadsFeet() && p.log.Has("What she has on isn't read") && !p.log.Has("footwear: ") && !p.log.Has("worn: ") && p.Ground() == 1.0F, "without a global for it, nothing of her clothes is read, and the ground goes on");
		Dressed q;
		q.s.Wardrobe();
		q.r.Learn(q.s.handler);
		q.Pass(40);
		const auto asks = [&](const std::function<void()>& a_do) { const auto before = g_asked.load(); a_do(); return g_asked.load() - before; };
		q.s.Wear({ 33 }, q.s.Armor(0x0B000940, "Dress", { kBareWord }), q.s.Copy({ 0x000A0000, 0x000A0001 }));
		q.Pass(100);
		const auto many = asks([&] { q.Pass(1000); });
		Check(q.stopped.empty() && many == 0, std::format("a thousand passes with a copy on: the heap is asked for nothing ({} times)", many));
	}
}

#include "main_cut.h"
#include "marks_test.h"
#include "dll.h"

int main(int a_count, char** a_words)
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	const std::string only = a_count > 1 ? a_words[1] : "";
	if (only == "replay" && a_count > 2) {
		return Replay(a_words[2]);
	}
	if (only == "names" && a_count > 2) {  // for names/compare_names.py: what each line's thing is, by its words alone
		std::ifstream names(a_words[2]);
		for (std::string line; std::getline(names, line);) {
			const auto one = line.find('|'), two = line.find('|', one + 1), three = line.find('|', two + 1);
			const auto slots = static_cast<std::uint32_t>(std::stoul(line.substr(one + 1)));
			std::printf("%d\n", Kinds::Number(Kinds::ByName(line[0] == '1', slots, line.substr(two + 1, three - two - 1), line.substr(three + 1)).kind));
		}
		return 0;
	}
	if (only == "dll") {
		static_cast<void>(TestDll());
	} else {
		int number = 0;
		for (const auto test : { TestTable, TestSettling, TestFalls, TestRecords, TestGlobals, TestGround, TestLandings, TestLoading, TestSession, TestThreads, TestGoneWrong, TestThrift, TestKinds, TestFeet, TestFootwear, TestLines, TestLists, TestOrder, TestMarks, TestHisList }) {
			if (++number; only.empty() || only == std::to_string(number)) {
				test();
			}
		}
	}
	std::printf(g_failures == 0 ? "ALL %d CHECKS PASSED\n" : "%d checks passed, %d FAILED\n", g_passes, g_failures);
	return g_failures != 0;
}

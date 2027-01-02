#pragma once
// The plugin's own DLL, loaded as the Script Extender loads it. This program stands in for the game's
// file: its name (it has to be run as Fallout4.exe), its version, its sections, and an address database
// that leads to what was made up here. Nothing of the plugin's is reached but through its two exports,
// the task and the messages it asked for, the globals it writes, and its log. dll.sh sets it up.

void                  MakeWritable(void*, std::size_t);
void*                 LoadPlugin(const wchar_t*);
void*                 InPlugin(void*, const char*);
void                  UnloadPlugin(void*);
bool                  HasFileVersion();
std::filesystem::path Documents();
unsigned long         Writes();
void                  BreakWrite(unsigned long);

namespace Extender
{
	struct Load
	{
		std::uint32_t version, runtime, editor, isEditor;
		void* (*Query)(std::uint32_t);
		std::uint32_t (*Handle)();
		std::uint32_t (*Release)();
		const void* (*Info)(const char*);
		const char* (*Folder)();
	};
	struct Message { const char* sender; std::uint32_t type, length; void* data; };
	struct Messaging { std::uint32_t version; bool (*Register)(std::uint32_t, const char*, void*); void* rest[2]; };
	struct Tasks { std::uint32_t version; void (*Add)(void*); void (*AddUI)(void*); void (*AddPermanent)(void*); };
	enum : std::uint32_t { kPreLoadGame = 2, kPostLoadGame = 3, kGameDataReady = 10 };

	inline void (*listener)(Message*) = nullptr;
	inline void* task = nullptr;
	inline const Messaging messaging{ 1, [](std::uint32_t, const char*, void* a_handler) { listener = reinterpret_cast<void (*)(Message*)>(a_handler); return true; }, {} };
	inline const Tasks     tasks{ 2, [](void*) {}, [](void*) {}, [](void* a_task) { task = a_task; } };

	inline constexpr std::uint32_t Version(std::uint32_t a, std::uint32_t b, std::uint32_t c) { return (a << 24) | (b << 16) | (c << 4); }
	inline void*                   Query(std::uint32_t a_id) { return a_id == 1 ? const_cast<Messaging*>(&messaging) : a_id == 5 ? static_cast<void*>(const_cast<Tasks*>(&tasks)) : nullptr; }
	inline void                    Send(std::uint32_t a_type, bool a_data) { Message message{ "F4SE", a_type, 0, a_data ? reinterpret_cast<void*>(1) : nullptr }; listener(&message); }
	// The task's Run, by its place in a table of Microsoft's: its destructor is the first.
	inline void RunTask() { (*static_cast<void (***)(void*)>(task))[1](task); }
}

static int TestDll()
{
	namespace fs = std::filesystem;
	using Extender::Version;
	constexpr auto nextGen = Version(1, 10, 984), extender = Version(0, 7, 2);
	const fs::path plugins = "Data/F4SE/Plugins", database = plugins / "version-1-10-984-0.bin", logFile = Documents() / "My Games" / "Fallout4" / "F4SE" / "Underfoot.log";
	fs::create_directories(plugins);
	fs::create_directories(logFile.parent_path());

	for (const auto stretch : { g_gameReadOnly, g_gameData }) {
		MakeWritable(stretch, Game::kRoom);
	}
	Game::inProgram = true;
	Scene s;
	// What she can put on, and two lists of footwear: one by another author, and the player's own.
	s.Wardrobe();
	const auto wedges = s.Armor(0x01000801, "Thing"), belt = s.Armor(0x01000802, "Red Boots"), backpack = s.Armor(0x01000803, "Survivalist Backpack"), strange = s.Armor(0x01000804, "Riveted Thing");
	std::uint32_t pages = 0xFE001910;
	for (const auto name : { "DMT_FootwearThingHigh1", "DMT_FootwearThingLow1", "DMT_FootwearThingSlot1", "DMT_FootwearMark1" }) {
		s.Global(name, pages++, 5.0F);
	}
	s.Fill();
	const fs::path lists = plugins / "Footwear", own = logFile.parent_path() / "Footwear.txt";
	{
		std::error_code problem;
		fs::remove_all(lists, problem);
		fs::remove(own, problem);
		fs::create_directories(lists);
		std::ofstream(lists / "Some Shoes.txt", std::ios::binary) << "Some.esp | 801 | wedges | 4.34 | Toy-Block Wedge\r\n";
	}
	// The slots, in the data section, and what they lead to.
	const auto slot = [&](std::size_t a_which) { return s.game.DataEnd() - 0x100 + a_which * 8; };
	Game::Put(slot(0), s.player);
	Game::Put(slot(1), s.handler);

	const auto writeDatabase = [&](std::size_t a_leaveOut = 0) {
		const std::map<std::uint64_t, std::uint64_t> all{ { 1, 0x1000 }, { 2690919, slot(0) - s.game.Base() }, { 2688883, slot(1) - s.game.Base() }, { 99999999, Game::From(g_gameData) } };
		std::string                                  rest;
		for (const auto& [id, offset] : all) {
			rest.append(reinterpret_cast<const char*>(&id), 8);
			rest.append(reinterpret_cast<const char*>(&offset), 8);
		}
		std::ofstream       out(database, std::ios::binary);
		const std::uint64_t count = all.size();
		out.write(reinterpret_cast<const char*>(&count), 8);
		out.write(rest.data(), static_cast<std::streamsize>(rest.size() - a_leaveOut));
	};
	const auto lines = [&] {
		std::vector<std::string> all;
		std::ifstream            in(logFile);
		for (std::string line; std::getline(in, line);) {
			if (!line.empty() && line.back() == '\r') {
				line.pop_back();
			}
			const auto at = line.find("[info] ");
			all.push_back(at == std::string::npos ? line : line.substr(at + 7));
		}
		return all;
	};
	const auto last = [&](std::string_view a_text) {
		const auto all = lines();
		for (auto one = all.rbegin(); one != all.rend(); ++one) {
			if (one->contains(a_text)) {
				return *one;
			}
		}
		return std::string{ "(no such line)" };
	};
	const auto times = [&](std::string_view a_text) { const auto all = lines(); return std::ranges::count_if(all, [&](const std::string& a_line) { return a_line.contains(a_text); }); };

	void*      plugin = nullptr;
	unsigned long writes = 0;  // how many the last start made to files, which is one for each line of its log
	const auto start = [&](std::uint32_t a_runtime, std::uint32_t a_extender, bool a_editor, unsigned long a_badWrite = 0) {
		if (plugin) {
			UnloadPlugin(std::exchange(plugin, nullptr));
		}
		Extender::listener = nullptr;
		Extender::task = nullptr;
		plugin = LoadPlugin(L"Data\\F4SE\\Plugins\\Underfoot.dll");
		if (!plugin) {
			std::printf("the DLL doesn't load\n");
			return false;
		}
		static Extender::Load gives;
		gives = { a_extender, a_runtime, 0, a_editor ? 1U : 0U, Extender::Query, [] { return 7U; }, [] { return 0U; }, [](const char*) -> const void* { return nullptr; }, [] { return "Fallout4"; } };
		const auto load = reinterpret_cast<bool (*)(const Extender::Load*)>(InPlugin(plugin, "F4SEPlugin_Load"));
		if (!load) {
			return false;
		}
		WatchWrites(plugin);
		const auto before = Writes();
		BreakWrite(a_badWrite == 0 ? 0 : before + a_badWrite);
		const bool went = load(&gives);
		BreakWrite(0);
		writes = Writes() - before;
		return went;
	};
	// The Script Extender's queue, for so long.
	const auto play = [&](std::chrono::milliseconds a_long) { const auto until = SteadyClock::now() + a_long; do { Extender::RunTask(); std::this_thread::sleep_for(2ms); } while (SteadyClock::now() < until); };
	const auto ready = [&] { Extender::Send(Extender::kGameDataReady, false); Extender::Send(Extender::kGameDataReady, true); };

	std::printf("TEST 1. The plugin's own DLL: what it says of itself, and what it refuses\n");
	Check(HasFileVersion(), "this program carries the game's version");
	writeDatabase();
	const auto refused = [&](const std::string& a_what, std::uint32_t a_runtime, std::uint32_t a_extender, bool a_editor, std::string_view a_says) {
		const bool went = start(a_runtime, a_extender, a_editor);
		Check(!went && last("").starts_with(a_says) && times("") == 2 && !Extender::task && !Extender::listener && s.Value() == 77.0F, a_what + ": \"" + last("") + "\"");
	};
	refused("the old game", Version(1, 10, 163), extender, false, "refused: this build wasn't made for runtime 1.10.163.0; nothing changed");
	{
		const auto                    data = static_cast<const char*>(InPlugin(plugin, "F4SEPlugin_Version"));
		std::array<std::uint32_t, 16> runtimes{};
		std::uint32_t                 version = 0, address = 0, layout = 0, least = 0;
		if (data) {
			std::memcpy(&version, data + 4, 4);
			std::memcpy(runtimes.data(), data + 0x210, 64);
			std::memcpy(&address, data + 0x208, 4);
			std::memcpy(&layout, data + 0x20C, 4);
			std::memcpy(&least, data + 0x250, 4);
		}
		Check(data && std::string_view(data + 8) == "Underfoot" && data[0x108] == 0 && version == Version(0, 6, 0) && runtimes[0] == nextGen && runtimes[1] == 0 && address == 2 && layout == 2 && least == extender, "its version data: Underfoot 0.5.0, no author, 1.10.984 alone, by Address Library and by next-gen's layouts, Script Extender 0.7.2 or later");
	}
	refused("a later game", Version(1, 11, 191), extender, false, "refused: this build wasn't made for runtime 1.11.191.0; nothing changed");
	refused("an older Script Extender", nextGen, Version(0, 7, 1), false, "refused: Script Extender 0.7.1.0 is older than 0.7.2.0; nothing changed");
	refused("the Creation Kit", nextGen, extender, true, "refused: the Creation Kit; nothing changed");
	constexpr auto broken = "refused: Address Library's file for 1.10.984.0 isn't there, or isn't whole; nothing changed"sv;
	fs::remove(database);
	refused("no address database", nextGen, extender, false, broken);
	writeDatabase(24);
	refused("one that's cut short", nextGen, extender, false, broken);
	std::ofstream(database, std::ios::binary | std::ios::trunc).close();
	refused("one that's empty", nextGen, extender, false, broken);
	writeDatabase();

	std::printf("TEST 2. The plugin's own DLL: a session\n");
	{
		const bool went = start(nextGen, extender, false);
		Check(went && Extender::listener && Extender::task && times("id: ") == 2 && times("a permanent task is registered") == 1, "it loads and finds two addresses; its task and its listener are in: \"" + last(" loading, ") + "\"");
		if (!went) {
			for (const auto& line : lines()) {
				std::printf("        | %s\n", line.c_str());
			}
			return 1;
		}
	}
	play(400ms);
	Check(s.Value() == 77.0F, "before the game's data has loaded, nothing is written");
	ready();
	Check(times("child guard: proved on the game's own records") == 1 && times("materials: 159 of them") == 1 && times("layers: 10 of them") == 1 && times("the ground's six are there") == 1 && s.Value() == -1.0F && s.Value("_FallSerial") == 40.0F, "then the guard proves itself, the records are read, and the ground says no reading: \"" + last("materials: 159") + "\"");
	play(400ms);
	Check(s.Value() == 1.0F, "she stands on concrete: \"" + last("ground: 1") + "\"");
	s.Stand("MaterialGrass");
	play(400ms);
	Check(s.Value() == 0.0F, "on grass: " + std::format("{:g}", s.Value()));
	// What she has on her feet.
	const bool bare = s.Feet() == 0.0F && times("files: 1 list, 1 thing in this game whose kind they give") == 1;
	s.Wear({ 54 }, wedges);
	play(500ms);
	const bool listed = s.Feet() == 307.0F;
	s.Wear({ 54 }, backpack);
	play(500ms);
	const bool sack = s.Feet() == 0.0F;
	s.Wear({ 55 }, belt);
	play(500ms);
	Check(bare && listed && sack && s.Feet() == 300.0F, "bare feet, wedges by their list, a backpack where the wedges were, and boots by their name: \"" + last("footwear: 300") + "\", \"" + last("worn: 01000802") + "\"");
	std::ofstream(own, std::ios::binary) << "Some.esp | 802 | none | | a belt with a picture of boots\r\n";
	// A fall of five meters, back onto concrete.
	s.Move(Motion::kInAir);
	s.On(0, 0, 0);
	for (double height = 8218.79; height > 7868.79; height -= 25) {
		s.Place(height);
		play(6ms);
	}
	s.Place(7868.79);
	s.Move(Motion::kOnGround);
	s.Stand("MaterialStoneConcrete");
	play(400ms);
	Check(std::abs(s.Value("_FallUnits") - 350.0F) < 0.01F && s.Value("_FallClass") == 0.0F && s.Value("_FallSerial") == 142.0F && s.Value() == 1.0F, "a fall of five meters is offered: \"" + last("landing 1") + "\"");
	Extender::Send(Extender::kPreLoadGame, false);
	s.Set("", 3.0F);
	s.Set("_FallSerial", 9.0F);
	s.Set("_FallSeen", 8.0F);
	play(400ms);
	const bool still = s.Value() == 3.0F;
	Extender::Send(Extender::kPostLoadGame, true);
	Check(s.Feet() == -2.0F && times("the player's own Footwear.txt: 1 item, 0 mistakes") == 1, "after a load nothing's known of her feet yet, and the player's own list has been read");
	Check(still && s.Value() == -1.0F && s.Value("_FallSerial") == 8.0F, "nothing while a save loads, and after it there's no reading, and no landing from before");
	play(400ms);
	Check(s.Value() == 1.0F, "until the ground has settled");
	Check(s.Feet() == 0.0F, "and what the player says of her belt counts: \"" + last("worn: 01000802") + "\"");
	{
		// The page's answer goes into the player's list on the disk, and out of it again.
		const auto        text = [&] { std::ifstream in(own, std::ios::binary); return std::string{ std::istreambuf_iterator<char>{ in }, {} }; };
		const auto        mark = [&](float a_number) { Game::Put(s.ours.at("DMT_FootwearMark1") + Globals::At::kValue, a_number); play(500ms); };
		const std::string his = text();
		s.Wear({ 57 }, strange);
		play(500ms);
		const bool asked = s.Feet() == 900.0F && s.Feet("DMT_FootwearThingHigh1") == 256.0F && s.Feet("DMT_FootwearThingLow1") == 2052.0F && s.Feet("DMT_FootwearThingSlot1") == 57.0F;
		mark(20521.0F);
		Check(asked && s.Feet() == 300.0F && s.Feet("DMT_FootwearMark1") == 0.0F && text() == his + "some.esp | 804 | shoes | | Riveted Thing [said in the game]\r\n" && !fs::exists(own.string() + ".new"), "a thing that nobody can place, and the player's word for it: \"" + last("mark: ") + "\"");
		mark(9.0F);
		const bool back = s.Feet() == 900.0F && text() == his;
		mark(9.0F);
		Check(back && s.Feet("DMT_FootwearMark1") == -1.0F && text() == his, "taken back, and once more, when there's none: \"" + last("mark: ") + "\"");
		s.Off({ 57 });
		play(500ms);
	}
	const auto child = s.Race(0x0011D83F, 0x0C02A15F, { 0x00013794, 0x001157E8 });
	Game::Put(s.player + Guard::At::kRace, child);
	Game::Put(s.player + At::kProcess, Address{ 0x7FF0000 });  // nowhere: reading it would stop the plugin
	Game::Put(s.player + Worn::At::kBiped, Address{ 0x7FF0000 });
	play(1200ms);
	const bool none = s.Value() == -1.0F && s.Feet() == -1.0F && times("child guard: a child, by test 2") == 1 && times("idle") == 0;
	Game::Put(s.player + Guard::At::kRace, s.race);
	Game::Put(s.player + At::kProcess, s.process);
	Game::Put(s.player + Worn::At::kBiped, s.table);
	play(400ms);
	Check(none && s.Value() == 1.0F && s.Feet() == 0.0F, "no reading of a child, and nothing more of her read; again when she's grown: \"" + last("child guard: a child") + "\"");
	{
		std::thread worker([&] { Extender::RunTask(); });
		worker.join();
		Check(times("not the game's main thread") == 1, "a pass on a thread of its own is told: \"" + last("not the game's main thread") + "\"");
	}
	Check(times("idle for the rest of the session") == 0, "and it never went idle");
	std::printf("        its log:\n");
	for (const auto& line : lines()) {
		std::printf("        | %s\n", line.c_str());
	}

	std::printf("TEST 3. The plugin's own DLL: when something goes wrong\n");
	const auto stops = [&](const std::string& a_what, const std::function<void()>& a_break, const std::function<void()>& a_mend, std::string_view a_says) {
		const bool went = start(nextGen, extender, false);
		ready();
		play(400ms);
		const bool worked = s.Value() == 1.0F;
		a_break();
		play(50ms);
		a_mend();
		const auto says = last("idle for the rest of the session");
		play(400ms);
		Check(went && worked && says.contains(a_says) && s.Value() == -1.0F && s.Feet() == -1.0F, a_what + ": \"" + says + "\", and the ground says no reading from then on");
	};
	stops("the way to her controller leads nowhere", [&] { Game::Put(s.process + At::kMiddleHigh, Address{ 0x7FF0000 }); }, [&] { Game::Put(s.process + At::kMiddleHigh, s.middle); }, "faulted (0xC0000005)");
	stops("something else where the player should be", [&] { Game::Put(slot(0), s.race); }, [&] { Game::Put(slot(0), s.player); }, "TESRace");
	stops("a line of a pass breaks off in the middle, with a bad address", [&] { BreakLine("child guard: a child"); Game::Put(s.race + Guard::At::kRaceFlags, 0x0C02A15FU); }, [&] { Game::Put(s.race + Guard::At::kRaceFlags, 0x0C02A15BU); }, "a fault in a pass (0xC0000005)");
	Check(LineBroke(), "        and that line did");
	{
		static_cast<void>(start(nextGen, extender, false));
		const auto all = writes;  // the last line says that the task is registered: by then the listener is in as well
		for (const auto which : { 3UL, all }) {
			const bool went = start(nextGen, extender, false, which);
			const auto says = last("");
			const auto many = static_cast<unsigned long>(times(""));
			const bool listens = Extender::listener != nullptr, tasked = Extender::task != nullptr;
			if (listens) {
				ready();
				Extender::Send(Extender::kPreLoadGame, false);
				Extender::Send(Extender::kPostLoadGame, true);
			}
			if (tasked) {
				play(50ms);
			}
			const bool goesOn = !listens || last("") == "the save has loaded";
			Check(went && listens == (which == all) && tasked == (which == all) && goesOn && times(says) == 1 && many == which && says == "idle for the rest of the session: a fault while loading (0xC0000005)",
				std::format("a bad address in the middle of writing line {} of the {} it writes as it loads: that line's gone and no other, and the plugin stays: \"{}\"", which, all, says));
		}
	}
	if (plugin) {
		UnloadPlugin(plugin);
	}
	return g_failures != 0;
}

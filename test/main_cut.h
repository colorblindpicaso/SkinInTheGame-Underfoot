#pragma once
// main.cpp itself, run against a made-up game: its messages, its loads, its log, and its passes on
// real threads. cut_main.py cuts it out of main.cpp as it stands; what it asks of the Script Extender
// and the library is stood in for here, and no more than it asks.

#include "Kinds.h"
#include "Lists.h"
#include "LogFile.h"
#include "Order.h"

#include <malloc.h>
#include <set>
#include <thread>

#define F4SEAPI

extern "C" {
__declspec(dllimport) unsigned long __stdcall GetCurrentThreadId();
__declspec(dllimport) unsigned long __stdcall GetModuleFileNameW(void*, wchar_t*, unsigned long);
__declspec(dllimport) void* __stdcall CreateFileW(const wchar_t*, unsigned long, unsigned long, void*, unsigned long, unsigned long, void*);
__declspec(dllimport) int __stdcall CloseHandle(void*);
__declspec(dllimport) void __stdcall RaiseException(unsigned long, unsigned long, unsigned long, const std::uintptr_t*);
}

void WatchWrites(void* = nullptr);  // bad_write.cpp
void BreakLine(const std::string&);
bool LineBroke();
void SlowLine(const std::string&);

// The log, read from its file: the plugin writes it as it does in the game, to another folder.
namespace Told
{
	inline const std::filesystem::path file = "told.log";
	inline std::vector<std::string>    Lines()
	{
		std::vector<std::string> lines;
		std::ifstream            in(file, std::ios::binary);
		for (std::string line; std::getline(in, line);) {
			if (line.ends_with('\r')) {
				line.pop_back();
			}
			const auto at = line.find("] [underfoot] [info] ");
			lines.push_back(at == std::string::npos ? "TORN: " + line : line.substr(at + 21));
		}
		return lines;
	}
	inline std::size_t Count(std::string_view a_text) { const auto lines = Lines(); return static_cast<std::size_t>(std::ranges::count_if(lines, [&](const std::string& a_line) { return a_line.contains(a_text); })); }
	inline bool        Has(std::string_view a_text) { return Count(a_text) != 0; }
	inline std::string Last(std::string_view a_text)
	{
		const auto lines = Lines();
		for (auto at = lines.rbegin(); at != lines.rend(); ++at) {
			if (at->contains(a_text)) {
				return *at;
			}
		}
		return "(no such line)";
	}
}

namespace REX::W32
{
	inline std::uint32_t GetCurrentThreadId() { return ::GetCurrentThreadId(); }
	inline std::uint32_t GetModuleFileNameW(void* a_module, wchar_t* a_name, std::uint32_t a_length) { return ::GetModuleFileNameW(a_module, a_name, a_length); }
}
namespace REL
{
	struct Segment
	{
		enum Name { text, idata, rdata, data };
		std::uintptr_t                at{ 0 };
		std::size_t                   length{ 0 };
		[[nodiscard]] std::uintptr_t  address() const { return at; }
		[[nodiscard]] std::size_t     size() const { return length; }
	};
	struct Module
	{
		std::uintptr_t               from{ 0 };
		std::array<Segment, 4>       segments;
		static Module&               get() { static Module module; return module; }
		[[nodiscard]] std::uintptr_t base() const { return from; }
		[[nodiscard]] Segment        segment(Segment::Name a_name) const { return segments[a_name]; }
	};
	struct Version { std::string words; [[nodiscard]] std::string string(std::string_view) const { return words; } };
	struct Entry { std::uint64_t id, offset; };
	struct Offset2ID  // sorted by offset, as the library's is
	{
		static std::vector<Entry>& All() { static std::vector<Entry> all; return all; }
		[[nodiscard]] auto         begin() const { return All().cbegin(); }
		[[nodiscard]] auto         end() const { return All().cend(); }
	};
}
namespace F4SE
{
	struct ITaskDelegate { virtual ~ITaskDelegate() = default; virtual void Run() = 0; };
	struct MessagingInterface
	{
		enum { kPostLoad, kPostPostLoad, kPreLoadGame, kPostLoadGame, kPreSaveGame, kPostSaveGame, kDeleteGame, kInputLoaded, kNewGame, kGameLoaded, kGameDataReady };
		struct Message { const char* sender; std::uint32_t type; std::uint32_t dataLen; void* data; };
		static inline void (*listener)(Message*) = nullptr;
		static inline bool takes = true;
		bool RegisterListener(void (*a_listener)(Message*)) const { listener = a_listener; return takes; }
	};
	struct TaskInterface { std::uint32_t version{ 2 }; void (*add)(void*){ nullptr }; void (*addUI)(void*){ nullptr }; void (*addPermanent)(void*){ nullptr }; };
	inline ITaskDelegate*            g_task = nullptr;
	inline std::uint32_t             g_taskVersion = 2;
	inline void (*g_taskInstead)(void*) = nullptr;        // what the permanent task's entry leads to, if not to where it should
	inline const MessagingInterface* GetMessagingInterface() { static const MessagingInterface one; return &one; }
	inline const TaskInterface*      GetTaskInterface() { static TaskInterface one{ 2, nullptr, nullptr, [](void* a_task) { g_task = static_cast<ITaskDelegate*>(a_task); } }; one.version = g_taskVersion; static const auto takes = one.addPermanent; one.addPermanent = g_taskInstead ? g_taskInstead : takes; return &one; }
}

// What Windows' own way to put the stack's guard page back says of it here.
inline bool g_resets = true;
inline int  g_resetsAsked = 0;
inline int  ResetStack() { ++g_resetsAsked; return g_resets ? 1 : 0; }
#define _resetstkoflw ResetStack

#include "main_cut.inl"

#undef _resetstkoflw

#include <thread>

// The plugin as it loads, on her and on what's under her.
struct Loaded
{
	Scene   s;
	Address handlerSlot{ s.game.Take(8) };

	Loaded()
	{
		Game::Put(handlerSlot, s.handler);
		g_idle = false; g_quiet = false; g_ready = false; g_loading = false; static_cast<void>(LogFile::Open(Told::file, "underfoot"sv, kLogRoom)); g_stackOpen = false;
		g_order = {}; g_lists.clear(); g_folder.clear(); g_ownList.clear();
		g_sources = {};
		g_sources.mainThread = ::GetCurrentThreadId();
		g_runner.reset();
		auto&      module = REL::Module::get();
		const auto image = s.game.Image();
		module.from = image.base;
		module.segments[REL::Segment::rdata] = { image.readOnly.start, image.readOnly.size };
		module.segments[REL::Segment::data] = { image.data.start, image.data.size };
		F4SE::g_task = nullptr;
		F4SE::g_taskVersion = 2;
		F4SE::g_taskInstead = nullptr;
		F4SE::MessagingInterface::listener = nullptr;
		F4SE::MessagingInterface::takes = true;
		// The two slots, with copies of the pointers in the data section, where the game has them.
		REL::Offset2ID::All() = { { 1, 0x1000 }, { 5, 0x20000 } };
		for (const auto& [id, slot, at] : { std::tuple{ 2690919ULL, s.playerSlot, 0 }, std::tuple{ 2688883ULL, handlerSlot, 8 } }) {
			const auto copy = s.game.DataEnd() - 0x100 + static_cast<Address>(at);
			Game::Put(copy, Game::Get<Address>(slot));
			REL::Offset2ID::All().push_back({ id, copy - module.from });
		}
		s.playerSlot = s.game.DataEnd() - 0x100;
	}
	void Send(std::uint32_t a_type, bool a_data) { F4SE::MessagingInterface::Message message{ "F4SE", a_type, 0, a_data ? reinterpret_cast<void*>(1) : nullptr }; F4SE::MessagingInterface::listener(&message); }
	void Ready() { Send(F4SE::MessagingInterface::kGameDataReady, false); Send(F4SE::MessagingInterface::kGameDataReady, true); }
	// Passes for so long, on the real clock, with the physics' steps going on.
	std::uint32_t steps = 0;
	void          Play(std::chrono::milliseconds a_long) { const auto until = SteadyClock::now() + a_long; do { Game::Put(s.controller + At::kMotionCount, ++steps); F4SE::g_task->Run(); std::this_thread::sleep_for(2ms); } while (SteadyClock::now() < until); }
};

static void TestLoading()
{
	std::printf("TEST 8. How it starts\n");
	{
		Loaded l;
		Start();
		Check(!g_idle && F4SE::g_task && F4SE::MessagingInterface::listener && Told::Has("id: PlayerCharacter's singleton, ID 2690919") && Told::Has("a permanent task is registered"), "the task and the listener are in place: \"" + Told::Last("a permanent task") + "\"");
		l.Play(400ms);
		Check(!g_idle && l.s.Value() == 77.0F, "before the game's data has loaded, nothing");
	}
	const auto without = [](const std::string& a_what, const std::function<void(Loaded&)>& a_break, std::string_view a_says) {
		Loaded l;
		a_break(l);
		Start();
		Check(g_idle && !F4SE::g_task && Told::Has(a_says), a_what + ": \"" + Told::Last("idle for") + "\"");
	};
	without("an ID that's missing", [](Loaded&) { std::erase_if(REL::Offset2ID::All(), [](const REL::Entry& a_entry) { return a_entry.id == 2690919; }); }, "PlayerCharacter's singleton, ID 2690919, isn't in the address database");
	without("an ID that's there twice", [](Loaded&) { REL::Offset2ID::All().push_back({ 2690919, 0x20010 }); }, "PlayerCharacter's singleton, ID 2690919, isn't in the address database, or is there twice");
	without("a slot outside the game's data", [](Loaded&) { REL::Offset2ID::All().back().offset = 0x1100; }, "TESDataHandler's singleton, ID 2688883, isn't in the game's data");
	without("a section that isn't there", [](Loaded&) { REL::Module::get().segments[REL::Segment::rdata] = {}; }, "a section of the game's image wasn't found");
	without("an older Script Extender's tasks", [](Loaded&) { F4SE::g_taskVersion = 1; }, "no permanent tasks");
	without("no listener taken", [](Loaded&) { F4SE::MessagingInterface::takes = false; }, "the Script Extender took no listener");
	for (const auto& [what, instead, code] : { std::tuple{ "nowhere"sv, reinterpret_cast<void (*)(void*)>(0x7FFF00000000ULL), "0xC0000005"sv }, std::tuple{ "code that isn't any"sv, +[](void*) { __asm__ volatile("ud2"); }, "0xC000001D"sv }, std::tuple{ "a breakpoint"sv, +[](void*) { __asm__ volatile("int3"); }, "0x80000003"sv } }) {
		// The table of its tasks isn't what this build takes it for.
		Loaded l;
		F4SE::g_taskInstead = instead;
		Start();
		l.Send(F4SE::MessagingInterface::kPostLoadGame, true);
		Check(g_idle && Told::Has(std::format("idle for the rest of the session: a fault while loading ({})", code)), std::format("the table of tasks leads to {}: ", what) + "it stays loaded, idle, and the messages it still gets do no harm: \"" + Told::Last("idle for") + "\"");
	}
	for (const bool resets : { true, false }) {
		Loaded l;
		F4SE::g_taskInstead = +[](void*) { RaiseException(0xC00000FD, 0, 0, nullptr); };  // told of, and not brought about: Wine doesn't live through one
		g_resets = resets;
		g_resetsAsked = 0;
		Start();
		const auto says = Told::Last("idle for");
		Check(g_idle && g_resetsAsked == 1 && says == std::string{ "idle for the rest of the session: a fault while loading (0xC00000FD)" } + (resets ? "" : "; and the stack's own guard page couldn't be put back"),
			std::format("no stack left while it loads, and its guard page {}: \"{}\"", resets ? "back in place" : "gone for good", says));
		g_resets = true;
	}
	// A line of the log breaks off in the middle, with a bad address, as the plugin loads.
	WatchWrites();
	for (const auto& [line, tasks] : { std::pair{ "id: PlayerCharacter"s, 0U }, std::pair{ "a permanent task is registered"s, 1U }, std::pair{ "idle for the rest"s, 0U } }) {
		Loaded     l;
		const bool last = line.starts_with("idle");  // here the start breaks elsewhere, and then the line that would say so
		F4SE::g_taskInstead = last ? reinterpret_cast<void (*)(void*)>(0x7FFF00000000ULL) : nullptr;
		BreakLine(line);
		Start();
		F4SE::g_taskInstead = nullptr;
		const auto says = Told::Last("");
		if (F4SE::MessagingInterface::listener) {  // and a message comes on a thread that has nothing to do with it
			std::thread([&] { l.Ready(); }).join();
		}
		if (F4SE::g_task) {
			F4SE::g_task->Run();
		}
		const bool goesOn = !F4SE::MessagingInterface::listener || (Told::Has("game data: loading") && Told::Last("game data: ") == "game data: ready");
		Check(g_idle && LineBroke() && goesOn && (F4SE::g_task != nullptr) == (tasks != 0) && !Told::Has("TORN") && !Told::Has(line) && (last || says == "idle for the rest of the session: a fault while loading (0xC0000005)"),
			std::format("\"{}...\" breaks off in the middle: it's gone and no other, on any thread, and {}", line, last ? "it's idle all the same" : "then the log says \"" + says + "\""));
	}
	{  // When something breaks in play: whatever it is, the game goes on, the plugin stops and says so, and the ground says no reading. Nobody waits for the lock it had.
		const auto unlocked = [] { const bool got = g_lock.try_lock(); if (got) { g_lock.unlock(); } return got; };
		const auto stopped = [&](Loaded& l, std::string_view a_says) {
			const bool says = Told::Last("idle for") == a_says && Told::Count("idle for") == 1;
			l.Send(F4SE::MessagingInterface::kPreLoadGame, false);
			l.Send(F4SE::MessagingInterface::kPostLoadGame, true);
			l.Ready();
			l.Play(30ms);
			return g_idle && says && unlocked() && l.s.Value() == -1.0F && Told::Count("idle for") == 1;
		};
		{
			Loaded l;
			Start();
			l.Ready();
			BreakLine("ground: ");
			l.Play(300ms);
			Check(LineBroke() && !Told::Has("ground: ") && stopped(l, "idle for the rest of the session: a fault in a pass (0xC0000005)"), "a line of a pass breaks off in the middle: \"" + Told::Last("idle for") + "\", nobody waits for the lock it had, and the ground says no reading, after a load too");
		}
		{
			Loaded l;
			Start();
			l.Ready();
			l.Play(300ms);
			const bool stood = l.s.Value() == 1.0F;
			BreakLine("a save is loading");
			l.Send(F4SE::MessagingInterface::kPreLoadGame, false);
			Check(stood && LineBroke() && stopped(l, "idle for the rest of the session: a fault in a message from the Script Extender (0xC0000005)"), "and one of a message's: \"" + Told::Last("idle for") + "\"");
		}
	}
	{
		// And it stops after a fault that leaves a page without its guard.
		Loaded l;
		static_cast<void>(TellOfFault(0x80000001, 0x7FFF00000000));
		GoIdle("a test"sv);
		const bool told = Told::Has("idle for the rest of the session: a test; and a page was left without its guard");
		Check(told && !Memory::Unguarded(), "a stop that leaves a page without its guard says so");
	}
	{  // the address file, which the library would end the game over
		namespace fs = std::filesystem;
		const fs::path     folder = "Data/F4SE/Plugins", file = folder / "version-1-10-984-0.bin";
		const REL::Version version{ "1-10-984-0" };
		std::error_code    problem;
		fs::remove(file, problem);
		const bool none = OpenDatabase(version).has_value();
		const auto write = [&](std::uint64_t a_count, std::size_t a_bytes) {
			fs::create_directories(folder);
			std::ofstream     out(file, std::ios::binary);
			const std::string rest(a_bytes, 'x');
			out.write(reinterpret_cast<const char*>(&a_count), 8);
			out.write(rest.data(), static_cast<std::streamsize>(rest.size()));
			out.close();
			return OpenDatabase(version).has_value();
		};
		Check(!none && !write(10, 159) && !write(0, 160) && !write(~0ULL, 160) && write(10, 160) && write(10, 168), "the address database's file: missing, short, empty or nonsense, it's refused; whole, it isn't");
		{
			const auto held = OpenDatabase(version);
			fs::remove(file, problem);
			const bool there = fs::exists(file) && held;
			const auto alone = CreateFileW(file.c_str(), 0x80000000UL, 0, nullptr, 3, 0, nullptr);  // for reading, and nobody else beside
			const bool locked = alone != reinterpret_cast<void*>(~std::uintptr_t{ 0 });
			if (locked) {
				CloseHandle(alone);
			}
			Check(there && !locked && std::ifstream(file, std::ios::binary).good(), "while it's held open, nobody can take it away or lock it, and the library can read it");
		}
		fs::remove(file, problem);
		Check(!fs::exists(file), "and afterwards it's free again");
	}
}

static void TestSession()
{
	std::printf("TEST 9. A session\n");
	using M = F4SE::MessagingInterface;
	Loaded l;
	Start();
	l.Ready();
	Check(!g_idle && g_ready && Told::Has("materials: 159 numbers") == false && Told::Has("the ground's six are there") && l.s.Value() == -1.0F && l.s.Value("_FallSerial") == 40.0F, "the game's data has loaded: \"" + Told::Last("globals: ") + "\"");
	l.Play(400ms);
	Check(l.s.Value() == 1.0F, "she stands on concrete: \"" + Told::Last("ground: 1") + "\"");
	l.Send(M::kPreLoadGame, false);
	l.s.Set("", 3.0F);  // the load brings back what the save had
	l.s.Set("_FallSerial", 12.0F);
	l.s.Set("_FallSeen", 11.0F);
	l.s.Stand("Material_Wood");
	Game::Put(l.s.player + At::kProcess, Address{ 0x7FFF00000000 });
	l.Play(400ms);
	Check(!g_idle && l.s.Value() == 3.0F, "while a save loads, nothing is read and nothing written");
	Game::Put(l.s.player + At::kProcess, l.s.process);
	l.Send(M::kPostLoadGame, true);
	Check(l.s.Value() == -1.0F && l.s.Value("_FallSerial") == 11.0F, "the moment it has loaded: no reading, and no landing from before");
	l.Play(400ms);
	Check(l.s.Value() == 2.0F, "and then what's under her there");
	l.Send(M::kPreLoadGame, false);
	l.Send(M::kPostLoadGame, false);
	l.Play(400ms);
	Check(l.s.Value() == 2.0F && Told::Count("the save has loaded") == 1 && Told::Count("the save didn't load, by the game's own word") == 1, "after a load that failed too, and the log says that it did");
	l.Send(M::kPreLoadGame, false);
	l.s.Set("_FallSerial", 31.0F);
	l.s.Set("_FallSeen", 30.0F);
	l.s.Stand("Material_Stone");
	const auto since = [](std::chrono::seconds a_long) { g_loadingSince = Now() - std::chrono::duration_cast<SteadyClock::duration>(a_long).count(); };
	since(595s);
	l.Play(400ms);
	Check(l.s.Value() == 2.0F && l.s.Value("_FallSerial") == 31.0F, "a load that takes nearly ten minutes is a load");
	since(601s);
	F4SE::g_task->Run();
	Check(l.s.Value() == -1.0F && l.s.Value("_FallSerial") == 30.0F && Told::Count("a load never said it was over") == 1, "one that never says it's over doesn't stop it for good, and nothing from before it counts");
	l.Play(400ms);
	Check(l.s.Value() == 1.0F, "and on it goes");
	l.Send(M::kNewGame, true);
	Check(l.s.Value() == -1.0F, "a new game: no reading");
	l.Play(400ms);
	Check(l.s.Value() == 1.0F, "and one again");
	const auto was = Told::Count("globals: ");
	l.Ready();
	l.Play(400ms);
	Check(Told::Count("globals: ") == was + 1 && l.s.Value() == 1.0F, "the game's data loaded once more: its records are read again, and on it goes");

	// Something breaks: idle, and the ground says so, and again after each load.
	Game::Put(l.s.controller + At::kMotion, 77);
	l.Play(1100ms);
	Check(g_idle && g_quiet && l.s.Value() == -1.0F && Told::Count("idle for the rest of the session") == 1, "what it can't make sense of ends it, and the ground says no reading: \"" + Told::Last("idle for") + "\"");
	l.Send(M::kPreLoadGame, false);
	l.s.Set("", 3.0F);
	l.Send(M::kPostLoadGame, true);
	const bool atOnce = l.s.Value() == -1.0F;
	l.s.Set("", 3.0F);  // should the save's own numbers come in only after that message
	l.Play(30ms);
	Check(atOnce && l.s.Value() == -1.0F && Told::Count("idle for the rest of the session") == 1, "a save loaded after that brings back an old ground, and it's put to no reading again");
	l.s.Set("", 2.0F);
	l.Play(100ms);
	Check(l.s.Value() == 2.0F, "and otherwise idle is idle");
	{  // the game's data loads anew under it, with globals of its own
		const auto old = l.s.ours.at("DMT_GroundUnderfoot1");
		l.s.Global("DMT_GroundUnderfoot1", 0xFE001900, 4.0F);
		std::erase(l.s.globals, old);
		l.s.Fill();
		l.Ready();
		l.Play(30ms);
		const bool first = l.s.Value() == -1.0F && Game::Get<float>(old + Globals::At::kValue) == 2.0F;
		l.Send(M::kPreLoadGame, false);
		l.s.Set("", 3.0F);
		l.s.Set("_FallSerial", 52.0F);
		l.s.Set("_FallSeen", 51.0F);
		l.Send(M::kPostLoadGame, true);
		l.Play(30ms);
		Check(g_idle && first && l.s.Value() == -1.0F && l.s.Value("_FallSerial") == 51.0F && Game::Get<float>(old + Globals::At::kValue) == 2.0F && Told::Count("idle for the rest of the session") == 1, "nor does the game's data loaded anew leave an old ground standing: an idle plugin finds the new globals");
	}
	{
		Loaded busy;
		Start();
		busy.Ready();
		std::atomic<int> done{ 0 };
		bool             waits = true;
		for (const auto type : { M::kPreLoadGame, M::kPostLoadGame, M::kGameDataReady }) {
			std::unique_lock held(g_lock);  // a pass is under way
			const int        before = done;
			std::thread      message([&] { busy.Send(type, false); ++done; });
			std::this_thread::sleep_for(50ms);
			waits = waits && done == before;
			held.unlock();
			message.join();
		}
		Check(waits && done == 3, "a message from the Script Extender waits for a pass that's under way");
	}
	{
		Loaded once;
		Start();
		once.Ready();
		const auto before = Told::Lines().size();
		for (int i = 0; i < 1000; ++i) {
			Write("a busy minute");
		}
		const auto busy = Told::Lines().size() - before;
		for (int i = 0; i < 100; ++i) {
			Write("child guard: a child, by test 2");
		}
		Check(busy <= 110 && busy > 90 && Told::Lines().size() - before == busy + 10, std::format("a thousand lines in a minute: {} written, and room for {} more of the child guard's", busy, Told::Lines().size() - before - busy));
		LogFile::g_counts.minute -= std::chrono::steady_clock::duration{ 2min }.count();
		Write("the next");
		Check(Told::Has("lines left out of that minute"), "\"" + Told::Last("left out") + "\"");
		once.Play(400ms);
		LogFile::g_counts.lines = kLogRoom.session - 2;
		Write("the last but one");
		Check(!g_idle && Told::Has("the last but one") && once.s.Value() == 1.0F, "the last line but one that a session can hold");
		Write("one too many");
		Write("and another");
		Check(g_idle && !Told::Has("one too many") && Told::Count("this is line 10000, the last a session holds") == 1 && LogFile::g_counts.lines == kLogRoom.session, "the last says so, and the plugin is idle");
		once.Play(30ms);
		Check(once.s.Value() == -1.0F, "and the ground says no reading then too");
	}
	{
		Loaded last;
		Start();
		last.Ready();
		LogFile::g_counts.lines = kLogRoom.session - 1;
		GoIdle("there's room for this line and no other");
		Write("one too many");
		Write("one too many", true);
		Check(LogFile::g_counts.lines <= kLogRoom.session + 1 && Told::Has("there's room for this line") && Told::Count("the last a session holds") == 0, "a last line that says why it stops needs no other");
	}
	{
		Loaded wrong;
		Start();
		Game::Put(wrong.s.game.DataEnd() - 0x100 + 8, Address{ 0 });  // TESDataHandler isn't there
		wrong.Ready();
		wrong.Play(30ms);
		Check(g_idle && Told::Has("the game's records don't read as they should: TESDataHandler isn't there"), "no handler: \"" + Told::Last("idle for") + "\"");
	}
}

static void TestThreads()
{
	std::printf("TEST 10. Passes on several threads at once\n");
	using M = F4SE::MessagingInterface;
	Loaded l;
	Start();
	l.Ready();
	std::atomic<bool>        stop{ false };
	std::atomic<std::size_t> queued{ 0 };
	std::vector<std::thread> workers;
	for (int i = 0; i < 4; ++i) {
		workers.emplace_back([&] {
			while (!stop) {
				F4SE::g_task->Run();
				++queued;
				std::this_thread::yield();
			}
		});
	}
	const auto        from = SteadyClock::now();
	std::size_t       frames = 0, right = 0, loads = 0;
	const std::string on[]{ "Material_Stone", "Material_Wood", "Material_Dirt" };
	const float       says[]{ 1.0F, 2.0F, 0.0F };
	while (SteadyClock::now() - from < 4s) {  // the game's own thread: what's under her changes, and now and then a save loads
		const auto which = loads % 3;
		l.s.Stand(on[which]);
		const auto until = SteadyClock::now() + 330ms;
		while (SteadyClock::now() < until) {
			F4SE::g_task->Run();
			std::this_thread::sleep_for(1ms);
			++frames;
		}
		right += l.s.Value() == says[which];
		l.Send(M::kPreLoadGame, false);
		l.Send(M::kPostLoadGame, true);
		++loads;
	}
	stop = true;
	for (auto& worker : workers) {
		worker.join();
	}
	Check(!g_idle && queued > frames && right == loads, std::format("{} loads, {} passes on the game's thread and {} on four others: no fault, nobody stuck, and the ground right {} times", loads, frames, queued.load(), right));
	{
		l.s.Set("", 5.0F);  // someone else's number, which the next pass puts right
		{
			const std::scoped_lock busy(g_lock);
			std::thread([] { for (int i = 0; i < 50; ++i) { F4SE::g_task->Run(); } }).join();
		}
		const bool left = l.s.Value() == 5.0F;
		F4SE::g_task->Run();
		Check(left && l.s.Value() != 5.0F, "a pass that finds another at work leaves it to it, and the next does its own");
	}
	Check(Told::Count("passes come on thread") == 5, std::format("the log names each thread once: {} lines", Told::Count("passes come on thread")));
}

// Saves a file, as a person does it: never twice in one step of the clock that Windows stamps files by.
static void WriteFile(const std::filesystem::path& a_path, std::string_view a_text)
{
	std::error_code anew;
	const auto      was = std::filesystem::last_write_time(a_path, anew);
	std::filesystem::create_directories(a_path.parent_path());
	for (std::ofstream(a_path, std::ios::binary) << a_text; !anew && std::filesystem::last_write_time(a_path) == was; std::ofstream(a_path, std::ios::binary) << a_text) {
		std::this_thread::sleep_for(5ms);
	}
}

static void TestFootwear()
{
	std::printf("TEST 15. The lists of footwear, on a real disk, and a whole session with them\n");
	const auto folder = *PluginsFolder(), lists = folder / "Footwear", own = std::filesystem::current_path() / "own" / "Footwear.txt";
	std::error_code problem;
	std::filesystem::remove_all(lists, problem);
	std::filesystem::remove_all(own.parent_path(), problem);
	WriteFile(lists / "b wedges.txt", "Some.esp | 801 | wedges | 4.34 | Toy-Block Wedge\r\nSome.esp | 802 | loafers\r\nSome.esp | 803 | loafers\r\nSome.esp | F00 | boots\r\n");
	WriteFile(lists / "a barefoot.txt", "Some.esp | 800 | bare | | every outfit without shoes\r\n");
	const auto clothes = [](Loaded& l) {
		l.s.keywords = { l.s.game.Form("BGSKeyword", 0x40, 0x01000800) };
		l.s.Wardrobe();
		return std::array{ l.s.Armor(0x01000801, "Thing"), l.s.Armor(0x01000802, "Thing"), l.s.Armor(0x01000803, "Thing"), l.s.Armor(0x01000804, "Dress", { 0x01000800 }), l.s.Armor(0x0401F000, "Riveted Boot") };
	};
	{
		Loaded     l;
		const auto [wedges, loafers, third, dress, leg] = clothes(l);
		l.s.Fill();
		g_ownList = own;
		Start();
		l.Ready();
		Check(!g_idle && Told::Has("load order: 5 full plugins and 0 light ones; 6 things to wear, 1 keywords") && Told::Has("files: 2 lists, 4 things in this game whose kind they give; 1 of these is a keyword"), "the lists are read: \"" + Told::Last("files: ") + "\"");
		Check(Told::Count("is no kind that this build knows, so it's taken for shoes") == 1 && Told::Has("b wedges.txt, line 2: \"loafers\" is no kind") && Told::Has("b wedges.txt, line 4, does nothing: Some.esp has nothing to wear, and no keyword, by the ID F00"), "a word that it doesn't know is told once, and a line for nothing at all");
		l.s.Wear({ 54 }, wedges);
		l.Play(500ms);
		const bool wedge = l.s.Feet() == 307.0F;
		l.s.Off({ 54 });
		l.s.Wear({ 33 }, dress);
		l.Play(500ms);
		const bool bare = l.s.Feet() == 0.0F;
		l.s.Wear({ 44 }, leg);
		l.Play(500ms);
		Check(wedge && bare && l.s.Feet() == 0.0F && Told::Last("worn: ").contains("the game's own"), "wedges by their line, a dress by its keyword's, and a thing of the game's own by the plugin that it's in: \"" + Told::Last("worn: ") + "\"");
		l.s.Off({ 44 });
		l.s.Wear({ 54 }, third);
		l.Play(500ms);
		const bool shoes = l.s.Feet() == 300.0F;
		WriteFile(own, "# mine\r\nSome.esp | 803 | none | | it's a belt\r\n");
		l.Play(500ms);
		const bool waits = l.s.Feet() == 300.0F;
		l.Send(F4SE::MessagingInterface::kPreLoadGame, false);
		l.Send(F4SE::MessagingInterface::kPostLoadGame, true);
		l.Play(500ms);
		Check(shoes && waits && l.s.Feet() == 0.0F && Told::Has("files: something in the lists has changed") && Told::Has("the player's own Footwear.txt: 1 item, 0 mistakes") && Told::Last("worn: 01000803").contains("by") == false && Told::Last("worn: 01000803").contains("the player's own Footwear.txt, line 2: it's a belt"), "the player's own list is read with the next save that loads, and its lines count over the others: \"" + Told::Last("worn: 01000803") + "\"");
		const auto was = Told::Count("files: ");
		l.Send(F4SE::MessagingInterface::kPreLoadGame, false);
		l.Send(F4SE::MessagingInterface::kPostLoadGame, true);
		Check(Told::Count("files: ") == was, "with nothing changed, they aren't read again");
	}
	{
		Loaded     l;
		const auto all = clothes(l);
		l.s.Fill();
		Game::Put(l.s.handler + Order::At::kLightFiles + 0x10, 99999U);
		Start();
		l.Ready();
		l.s.Wear({ 54 }, all[0]);
		l.Play(500ms);
		Check(Told::Has("load order: no list counts, since it doesn't read as it should") && l.s.Feet() == 900.0F && !g_idle, "a list of light plugins that makes no sense: no list counts, and it goes by the names: \"" + Told::Last("load order: ") + "\"");
	}
	{
		Loaded l;
		l.s.Wardrobe("");
		Start();
		l.Ready();
		l.Play(100ms);
		l.Send(F4SE::MessagingInterface::kPreLoadGame, false);
		l.Send(F4SE::MessagingInterface::kPostLoadGame, true);
		Check(!g_idle && Told::Count("files: ") == 0 && Told::Count("load order: ") == 0, "without the global, no list is even looked for");
	}
	std::filesystem::remove_all(lists, problem);
	std::filesystem::remove_all(own.parent_path(), problem);
}

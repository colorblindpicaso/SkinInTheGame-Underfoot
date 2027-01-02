// Underfoot: the ground plugin of Skin in the Game.
//
// Fallout 4's scripts can't ask what the player is standing on, or how far she has just fallen. This
// plugin reads both from her character controller (Underfoot.h) and tells them through a few globals
// that the mod's own plugin file brings, found by their names (Globals.h). What comes of it is the
// scripts' affair. It says what she has on her feet, too (Feet.h), by what the things are and not by
// their slots, if the mod's plugin file has a global for that. When nobody can tell what a thing is, the
// mod's page asks the player, and his answer goes into a list of his own (Marks.h).
//
// What it changes in the game: those globals, and nothing else. It hooks nothing, patches nothing and
// calls nothing in the game. A save made with it holds the globals as any save does, and nothing of
// the plugin's. On the disk it writes its log, and that one list.
//
// Whom it reads: the player and no one else, and hers only once the child guard has cleared her. If
// the player is a child, or that's in doubt, nothing is read but the race that says so, and the ground
// says "no reading".
//
// Anything unexpected leaves it idle for the session, with one log line that names the check that
// failed. The ground says "no reading" then too, so no script acts on what was there before.

#include "Plugin.h"

#include <excpt.h>
#include <malloc.h>

#include <set>

#include "Guard.h"
#include "Kinds.h"
#include "Lists.h"
#include "LogFile.h"
#include "Marks.h"
#include "Memory.h"
#include "Order.h"
#include "Underfoot.h"

#include "REL/Offset2ID.h"

namespace
{
	// The runtimes this build has been made for. Any other is refused before the library opens the
	// address database or touches any address.
	constexpr REL::Version kVerifiedRuntimes[]{ F4SE::RUNTIME_1_10_984 };
	constexpr REL::Version kMinimumScriptExtender{ 0, 7, 2, 0 };

	struct NamedID
	{
		std::string_view name;
		std::uint64_t    id;
	};

	// Slots in the game's data that hold a pointer.
	constexpr NamedID kPlayerSlot{ "PlayerCharacter's singleton"sv, 2690919 };
	constexpr NamedID kHandlerSlot{ "TESDataHandler's singleton"sv, 2688883 };

	constexpr auto kLongestLoad = 10min;  // after that, a load that never said it was over is taken to be

	// The log: 10,000 lines a session, which is about 3 MB, 120 a minute, and ten of those for the child guard's.
	constexpr LogFile::Room kLogRoom{ 10000, 120, 10, "child guard: "sv, ": the plugin is idle from here on"sv };

	// The lists of footwear, under Data\F4SE\Plugins: a folder for all mods' lists, which the lift reads as well.
	constexpr std::string_view kListFolder = "Footwear"sv;
	constexpr std::uintmax_t   kLongestFile = 1U << 20;
	constexpr std::uintmax_t   kLongestLists = 4U << 20;  // all of them together
	constexpr std::size_t      kMostLists = 256;
	constexpr std::size_t      kMostEntries = 1000;  // things in the folder that it looks at, whatever they are
	constexpr std::size_t      kMostStrange = 10;    // words for a kind that it doesn't know, each told once
	constexpr std::uintmax_t   kRoomForLine = 2000;  // that the player's own list has to have left for one more
	constexpr std::string_view kGames[]{ "fallout4.esm"sv, "dlcrobot.esm"sv, "dlccoast.esm"sv, "dlcnukaworld.esm"sv, "dlcworkshop01.esm"sv, "dlcworkshop02.esm"sv, "dlcworkshop03.esm"sv };

	using SteadyClock = std::chrono::steady_clock;

	// Set while the plugin loads, and only read after.
	Underfoot::Sources    g_sources;
	std::uintptr_t        g_handlerSlot{ 0 };
	std::filesystem::path g_folder;   // the game's own folder for plugins
	std::filesystem::path g_ownList;  // the player's own list, beside the log

	std::atomic<bool>         g_idle{ false };
	std::atomic<bool>         g_quiet{ false };    // it's idle, and the ground says "no reading"
	std::atomic<bool>         g_ready{ false };    // the game's data has loaded
	std::atomic<bool>         g_loading{ false };  // a save is loading
	std::atomic<std::int64_t> g_loadingSince{ 0 };

	// The passes may come on more than one thread: one that finds another at work leaves it to it. And a
	// message from the Script Extender waits for a pass that's under way, so that none goes on reading
	// while the game takes down what it reads.
	std::mutex                       g_lock;
	std::optional<Underfoot::Runner> g_runner;
	Order::Loaded                    g_order;
	std::string                      g_lists;  // the lists as they were last read: their names, sizes and times. Empty: one of them couldn't be

	// --- The log.

	// Every line goes through here. The last one a session can hold stops the plugin.
	void Write(std::string_view a_line, bool a_always = false) noexcept
	{
		if (LogFile::Write(a_line, a_always)) {
			g_idle.store(true, std::memory_order_release);
		}
	}

	// Stops the plugin for the rest of the session, with one line that names the check that failed.
	void GoIdle(std::string_view a_why) noexcept
	{
		if (g_idle.exchange(true, std::memory_order_acq_rel)) {
			return;
		}
		try {
			Write(std::format("idle for the rest of the session: {}{}", a_why, Memory::Unguarded() ? "; and a page was left without its guard" : ""), true);
		} catch (...) {
		}
	}

	[[nodiscard]] std::optional<std::filesystem::path> DocumentsFolder()
	{
		wchar_t*                                                             buffer = nullptr;
		const auto                                                           result = REX::W32::SHGetKnownFolderPath(REX::W32::FOLDERID_Documents, REX::W32::KF_FLAG_DEFAULT, nullptr, std::addressof(buffer));
		const std::unique_ptr<wchar_t[], decltype(&REX::W32::CoTaskMemFree)> owned(buffer, REX::W32::CoTaskMemFree);
		if (result != 0 || !owned) {
			return std::nullopt;
		}
		return std::filesystem::path{ owned.get() };
	}

	// What the library has to say goes into the log as well: above all its last word, before it ends the game.
	class FromLibrary final : public spdlog::sinks::base_sink<spdlog::details::null_mutex>
	{
	protected:
		void sink_it_(const spdlog::details::log_msg& a_message) override { Write(std::format("the library: {}", std::string_view{ a_message.payload.data(), a_message.payload.size() }), a_message.level >= spdlog::level::err); }
		void flush_() override {}
	};

	// Opens Documents\My Games\Fallout4\F4SE\<plugin name>.log, fresh at each launch. The file is opened by its
	// path as Windows has it, so a folder's name may have any letters in it. "Fallout4" is what the Script Extender's
	// own source has for the one runtime this build accepts (f4se_version.h): on another shop's game it refuses.
	[[nodiscard]] bool OpenLog() noexcept
	{
		try {
			auto path = DocumentsFolder();
			if (!path) {
				return false;
			}
			*path /= "My Games";
			*path /= "Fallout4";
			*path /= "F4SE";
			g_ownList = *path / "Footwear.txt";
			*path /= std::string{ Plugin::NAME } + ".log";

			if (!LogFile::Open(*path, "underfoot"sv, kLogRoom)) {
				return false;
			}
			auto log = std::make_shared<spdlog::logger>("library", std::make_shared<FromLibrary>());
			log->set_level(spdlog::level::info);
			spdlog::set_default_logger(std::move(log));
			return true;
		} catch (...) {
			return false;
		}
	}

	// --- When something breaks.

	// Every fault in the plugin's own work is caught, whatever its kind: a bad address, code that isn't any, a
	// breakpoint. Only an error of our own (a C++ exception) goes on, to Safely, which catches it.
	[[nodiscard]] int AnyFault(const void* a_pointers, unsigned long a_code, unsigned long& a_fault) noexcept
	{
		constexpr unsigned long kThrown = 0xE06D7363;  // how Microsoft's compiler throws
		if (a_code == kThrown) {
			return EXCEPTION_CONTINUE_SEARCH;
		}
		if (Memory::Filter(a_pointers, a_fault) != EXCEPTION_EXECUTE_HANDLER) {
			a_fault = a_code;
		}
		return EXCEPTION_EXECUTE_HANDLER;
	}

	bool g_stackOpen = false;  // whether a fault has left the stack without its own guard page

	// Does a piece of work, and gives the number of a fault in it, as Windows numbers them, or 0.
	[[nodiscard]] unsigned long FaultIn(void (*a_work)(const void*), const void* a_with)
	{
		constexpr unsigned long kStackOverflow = 0xC00000FD;
		unsigned long           fault = 0;
		__try {
			a_work(a_with);
		} __except (AnyFault(GetExceptionInformation(), GetExceptionCode(), fault)) {
			if (fault == kStackOverflow && _resetstkoflw() == 0) {  // which alone puts that page back
				g_stackOpen = true;
			}
			return fault;
		}
		return 0;
	}

	template <class Work>
	[[nodiscard]] unsigned long FaultIn(const Work& a_work)
	{
		return FaultIn([](const void* a_it) { (*static_cast<const Work*>(a_it))(); }, std::addressof(a_work));
	}

	// Does a piece of the plugin's own work. Whatever goes wrong in it, the game goes on, and the plugin stops, with a
	// line that says where it was. A fault runs no destructor on its way out here, so nobody who calls this may leave
	// a lock to one.
	template <class Work>
	void Safely(std::string_view a_where, const Work& a_work) noexcept
	{
		unsigned long fault = 0;
		try {
			fault = FaultIn(a_work);
			if (fault == 0) {
				return;
			}
		} catch (...) {
		}
		try {
			// The line has a net of its own: what broke the work may break that too.
			static_cast<void>(FaultIn([&] {
				GoIdle(fault == 0 ? std::format("an error {} (a C++ exception)", a_where) : std::format("a fault {} (0x{:08X}){}", a_where, fault, g_stackOpen ? "; and the stack's own guard page couldn't be put back" : ""));
			}));
		} catch (...) {
		}
		g_idle.store(true, std::memory_order_release);
	}

	// --- The lists of footwear.

	// The folder the game runs from, and its own plugins folder in there.
	[[nodiscard]] std::optional<std::filesystem::path> PluginsFolder()
	{
		std::array<wchar_t, 1024> path{};
		const auto                length = REX::W32::GetModuleFileNameW(nullptr, path.data(), static_cast<std::uint32_t>(path.size()));
		if (length == 0 || length >= path.size()) {
			return std::nullopt;
		}
		return std::filesystem::path{ path.data() }.parent_path() / "Data" / "F4SE" / "Plugins";
	}

	struct TextFile
	{
		std::filesystem::path path;
		std::string           name;  // for the log
	};

	// In UTF-8, since the system's own letters may lack one that's in a name. Empty if it isn't text.
	[[nodiscard]] std::string NameOfFile(const std::filesystem::path& a_path)
	{
		try {
			const auto name = a_path.filename().u8string();
			return { name.begin(), name.end() };
		} catch (const std::exception&) {
			return {};
		}
	}

	// The lists as they are now, from the folder that other mods put theirs in, and the player's own.
	struct Files
	{
		std::vector<TextFile> lists;         // in the order of their names
		std::size_t           more{ 0 };     // and how many come after the most it reads
		bool                  cut{ false };  // the folder holds more than it looks at
	};

	[[nodiscard]] Files FindLists()
	{
		Files           files;
		std::error_code problem;
		std::size_t     entries = 0;
		for (std::filesystem::directory_iterator at(g_folder / kListFolder, problem), end; !problem && at != end; at.increment(problem)) {
			if (++entries > kMostEntries) {
				files.cut = true;
				break;
			}
			std::error_code unread;
			auto            name = NameOfFile(at->path());
			if (Lists::Small(name).ends_with(".txt") && at->is_regular_file(unread)) {
				files.lists.push_back({ at->path(), std::move(name) });
			}
		}
		std::ranges::sort(files.lists, {}, [](const TextFile& a_file) { return Lists::Small(a_file.name); });
		if (files.lists.size() > kMostLists) {
			files.more = files.lists.size() - kMostLists;
			files.lists.resize(kMostLists);
		}
		std::error_code unread;
		if (!g_ownList.empty() && std::filesystem::is_regular_file(g_ownList, unread)) {
			files.lists.push_back({ g_ownList, "the player's own " + NameOfFile(g_ownList) });  // read last, so its lines count over the others
		}
		return files;
	}

	// Their names, sizes and times, to tell when one has changed: one question to Windows for each file.
	[[nodiscard]] std::string LooksOf(const Files& a_files)
	{
		std::string looks = "lists: ";
		for (const auto& file : a_files.lists) {
			std::error_code                        problem;
			const std::filesystem::directory_entry now(file.path, problem);
			const auto                             size = now.file_size(problem);
			const auto                             time = now.last_write_time(problem);
			looks += std::format("{}|{}|{};", file.name, size, time.time_since_epoch().count());
		}
		return looks;
	}

	// A whole file, if it's no longer than it may be, or why there's none. One that nobody can read just now,
	// or that has grown since its size was read, may be read the next time.
	struct Text
	{
		std::optional<std::string> whole;
		std::string_view           why;
		bool                       later{ false };
	};
	[[nodiscard]] Text TextOf(const TextFile& a_file, std::uintmax_t a_most)
	{
		std::error_code problem;
		const auto      size = std::filesystem::file_size(a_file.path, problem);
		if (problem) {
			return { std::nullopt, "it can't be just now"sv, true };
		}
		if (size > a_most) {
			return { std::nullopt, size > kLongestFile ? "it's over a megabyte"sv : "the lists before it have used up the four megabytes there are for all of them"sv, false };
		}
		std::ifstream stream(a_file.path, std::ios::binary);
		std::string   text(static_cast<std::size_t>(size) + 1, '\0');
		const bool    opened = stream.is_open();
		stream.read(text.data(), static_cast<std::streamsize>(text.size()));
		const auto    count = static_cast<std::size_t>(stream.gcount());
		if (!opened || stream.bad()) {
			return { std::nullopt, "it can't be just now"sv, true };
		}
		if (count > size) {
			return { std::nullopt, "it's being written"sv, true };
		}
		text.resize(count);
		return { std::move(text), {}, false };
	}

	// Reads every list, and hands the lines to the runner, with the game's own plugins. Under g_lock.
	void ReadLists()
	{
		const Lists::Teller       tell = [](std::string_view a_line) { Write(a_line); };
		const auto                files = FindLists();
		std::vector<Lists::Entry> entries;
		auto                      room = kLongestLists;
		auto                      looks = LooksOf(files);  // before any of them is read, so that nothing that changes meanwhile is missed
		for (const auto& file : files.lists) {
			const auto text = TextOf(file, std::min(kLongestFile, room));
			if (text.whole) {
				room -= text.whole->size();
				Lists::ReadList(file.name, *text.whole, entries, tell);
				continue;
			}
			Write(std::format("files: {} isn't read: {}{}", file.name, text.why, text.later ? ". It's tried again when a save loads" : ""));
			if (text.later) {
				looks.clear();
			}
		}
		g_lists = std::move(looks);
		if (files.more != 0) {
			Write(std::format("files: {} lists are the most it reads, and there are {} more", kMostLists, files.more));
		}
		if (files.cut) {
			Write(std::format("files: the folder {} holds more than {} things, and it looks at no more than that", kListFolder, kMostEntries));
		}
		// A word for a kind that this build doesn't know. The lift takes any, so its list may have one.
		std::set<std::string> strange;
		for (const auto& entry : entries) {
			if (!entry.item.kind.empty() && !Kinds::ByWord(entry.item.kind) && strange.insert(entry.item.kind).second && strange.size() <= kMostStrange) {
				Write(std::format("list: {}: \"{}\" is no kind that this build knows, so it's taken for shoes", entry.Where(), entry.item.kind));
			}
		}
		auto lines = Lists::Gather(entries, g_order.files, [](std::uint32_t a_id) { return g_order.armors.contains(a_id) ? Lists::What::kArmor : g_order.keywords.contains(a_id) ? Lists::What::kKeyword : Lists::What::kNothing; }, tell);
		const auto kinds = std::ranges::count_if(lines, [](const auto& a_one) { return a_one.second.bare.has_value(); });
		const auto words = std::ranges::count_if(lines, [](const auto& a_one) { return a_one.second.keyword; });
		Write(std::format("files: {} list{}, {} thing{} in this game whose kind they give; {} of these {} a keyword", files.lists.size(), files.lists.size() == 1 ? "" : "s", kinds, kinds == 1 ? "" : "s", words, words == 1 ? "is" : "are"));
		std::unordered_set<std::uint32_t> games;
		for (const auto name : kGames) {
			if (const auto file = g_order.files.find(std::string{ name }); file != g_order.files.end() && !file->second.light) {
				games.insert(file->second.index);
			}
		}
		g_runner->Give(std::move(lines), std::move(games));
	}

	// What she has on her feet goes by the load order and the lists. Without the first no list counts, and the ground goes
	// on all the same. Under g_lock.
	void ReadFootwear(std::uintptr_t a_handler)
	{
		if (!g_runner->ReadsFeet()) {
			return;
		}
		Memory::Reader reader;
		g_order = {};
		if (const auto problem = Order::Read(reader, g_sources.image, a_handler, g_order); !problem.empty()) {
			Write(std::format("load order: no list counts, since it doesn't read as it should: {}", problem));
			g_order = {};
		} else {
			Write(std::format("load order: {} full plugins and {} light ones; {} things to wear, {} keywords", g_order.full, g_order.light, g_order.armors.size(), g_order.keywords.size()));
		}
		ReadLists();
	}

	// With each save that has loaded the lists are looked at once more, and read again if one has changed, or couldn't be
	// read the last time. While the game runs nobody looks at them. Under g_lock.
	void LookAtLists()
	{
		if (!g_idle.load(std::memory_order_acquire) && g_runner->ReadsFeet() && LooksOf(FindLists()) != g_lists) {
			Write("files: something in the lists has changed, or one couldn't be read the last time, so they're read again"sv);
			ReadLists();
		}
	}

	// Puts a text in a file's place. It's written beside the old one first, so a game that ends in the middle of it leaves
	// the old one whole. False if Windows wouldn't have it, and then nothing has changed.
	[[nodiscard]] bool Replace(const std::filesystem::path& a_path, std::string_view a_text)
	{
		auto fresh = a_path;
		fresh += ".new";
		std::ofstream stream(fresh, std::ios::binary | std::ios::trunc);
		stream.write(a_text.data(), static_cast<std::streamsize>(a_text.size()));
		stream.close();
		std::error_code problem;
		if (stream) {
			std::filesystem::rename(fresh, a_path, problem);
			if (!problem) {
				return true;
			}
		}
		std::filesystem::remove(fresh, problem);
		return false;
	}

	// The player's answer from the page goes into his own list, and then all lists are read again: so it counts at once,
	// and by the same rules as any other line. False if nothing came of it, and the log says why. Under g_lock.
	[[nodiscard]] bool WriteMark(const Marks::Mark& a_mark)
	{
		const auto      name = NameOfFile(g_ownList);
		std::string     list;
		std::string     line;
		std::error_code problem;
		// A list that Windows only won't show is there all the same, and must never be written over.
		if (std::filesystem::status(g_ownList, problem).type() != std::filesystem::file_type::not_found) {
			auto text = TextOf({ g_ownList, name }, kLongestFile - kRoomForLine);
			if (!text.whole || !Marks::IsPlain(*text.whole)) {
				Write(std::format("mark: nothing is written. {} is there, and {}", name, text.whole ? "it isn't plain text"sv : text.why));
				return false;
			}
			list = std::move(*text.whole);
		}
		const bool back = a_mark.answer == Marks::Answer::kBack;
		if (back) {
			auto without = Marks::WithoutLast(list);
			if (!without) {
				Write(std::format("mark: nothing is taken back. No line in {} has come from the page", name));
				return false;
			}
			list = std::move(without->list);
			line = std::move(without->line);
		} else {
			auto made = Marks::LineFor(a_mark, g_order.files);
			if (!made.text) {
				Write(std::format("mark: nothing is written about {:08X} \"{}\": {}", a_mark.id, a_mark.name, made.why));
				return false;
			}
			list = Marks::With(list, *made.text);
			line = std::move(*made.text);
		}
		if (!Replace(g_ownList, list)) {
			Write(std::format("mark: nothing is {}. Windows won't let {} be written", back ? "taken back" : "written", name));
			return false;
		}
		Write(std::format("mark: {} {}: {}", back ? "taken back from" : "written into", name, line));
		ReadLists();
		return true;
	}

	// --- The passes.

	[[nodiscard]] std::int64_t Now() noexcept { return SteadyClock::now().time_since_epoch().count(); }

	// Whether a save is loading; only for one who holds the lock. A load that began and never said it was
	// over doesn't stop the plugin for good: in the end she's read again, from the beginning.
	[[nodiscard]] bool Loading()
	{
		if (!g_loading.load(std::memory_order_acquire)) {
			return false;
		}
		if (SteadyClock::duration{ Now() - g_loadingSince.load(std::memory_order_acquire) } < kLongestLoad) {
			return true;
		}
		g_loading.store(false, std::memory_order_release);
		Write("a load never said it was over: taken to be"sv);
		g_runner->Restart();
		g_quiet.store(false, std::memory_order_release);
		return false;
	}

	// What a pass does. Under g_lock.
	void PassNow()
	{
		if (!g_ready.load(std::memory_order_acquire) || !g_runner) {
			return;
		}
		if (Loading()) {
			g_runner->Paused();
		} else if (g_idle.load(std::memory_order_acquire)) {
			if (!g_quiet.exchange(true, std::memory_order_acq_rel)) {  // once after each load, whatever comes of it
				g_runner->Quiet();
			}
		} else if (const auto stopped = g_runner->Pass(SteadyClock::now(), REX::W32::GetCurrentThreadId()); !stopped.empty()) {
			GoIdle(stopped);
		} else if (const auto mark = g_runner->TakeMark(); mark && !WriteMark(*mark)) {
			g_runner->RefuseMark();
		}
	}

	// Every pass of the Script Extender's task queue comes through here.
	void OnPass() noexcept
	{
		if (!g_ready.load(std::memory_order_acquire) || (g_idle.load(std::memory_order_acquire) && g_quiet.load(std::memory_order_acquire)) || !g_lock.try_lock()) {
			return;
		}
		Safely("in a pass"sv, [] { PassNow(); });
		g_lock.unlock();
	}

	class FrameTask final : public F4SE::ITaskDelegate
	{
	public:
		void Run() override { OnPass(); }
	};
	FrameTask g_frameTask;

	// F4SE's task interface, version 2 (f4se 0.7.2, PluginAPI.h): the library's wrapper stops at
	// AddUITask, so the permanent task is reached through F4SE's own layout. The version number can't
	// tell this layout from 0.6's, which ended at AddUITask; the Script Extender's version, checked at
	// load, can.
	struct TaskInterfaceV2
	{
		std::uint32_t interfaceVersion;
		void (*AddTask)(void*);
		void (*AddUITask)(void*);
		void (*AddTaskPermanent)(void*);
	};

	// --- Loading.

	// The address database's file, if it's there and whole: how many entries it says it has, and then that
	// many, sixteen bytes each. The library would sooner end the game than say that it isn't. While it's held
	// open here, nobody can lock it, change its name or take it away before the library has opened it too.
	[[nodiscard]] std::optional<std::ifstream> OpenDatabase(const REL::Version& a_runtime)
	{
		const std::filesystem::path path = std::format("Data/F4SE/Plugins/version-{}.bin", a_runtime.string("-"sv));
		std::ifstream               file(path, std::ios::binary);
		std::error_code             problem;
		const auto                  size = std::filesystem::file_size(path, problem);
		std::uint64_t               count = 0;
		const bool                  whole = !problem && file.read(reinterpret_cast<char*>(std::addressof(count)), sizeof(count)) && count != 0 && size >= sizeof(count) && (size - sizeof(count)) / 16 >= count;
		return whole ? std::optional{ std::move(file) } : std::nullopt;
	}

	// A slot in the game's data by its exact ID. 0, and the plugin idle, if the database lacks it or has
	// it twice, or it isn't in the data section.
	[[nodiscard]] std::uintptr_t FindSlot(const REL::Offset2ID& a_database, const NamedID& a_wanted)
	{
		const auto is = [&](const auto& a_entry) { return a_entry.id == a_wanted.id; };
		const auto entry = std::ranges::find_if(a_database, is);
		const bool found = entry != a_database.end() && std::find_if(std::next(entry), a_database.end(), is) == a_database.end();
		const auto offset = found ? static_cast<std::uintptr_t>(entry->offset) : 0;
		if (!found || !g_sources.image.data.Holds(g_sources.image.base + offset, sizeof(void*))) {
			GoIdle(std::format("{}, ID {}, {}", a_wanted.name, a_wanted.id, found ? "isn't in the game's data" : "isn't in the address database, or is there twice"));
			return 0;
		}
		Write(std::format("id: {}, ID {}, offset 0x{:X}", a_wanted.name, a_wanted.id, offset));
		return g_sources.image.base + offset;
	}

	// The game's data is there: the records are read, and the passes begin. An idle plugin only looks up
	// its globals, which a save is about to fill.
	void OnDataReady()
	{
		std::uintptr_t handler = 0;
		if (!Memory::Copy(g_handlerSlot, std::addressof(handler), sizeof(handler))) {
			GoIdle("a read of TESDataHandler's slot faulted"sv);
			return;
		}
		if (g_idle.load(std::memory_order_acquire)) {
			g_runner->FindGlobals(handler);
			g_quiet.store(false, std::memory_order_release);
		} else {
			g_runner->Learn(handler);
			ReadFootwear(handler);
		}
		g_ready.store(true, std::memory_order_release);
	}

	// F4SE's messages: when the game's data is there, and while a save loads, when nothing is read. An
	// idle plugin still listens, since a load brings back the ground as the save had it. Under g_lock.
	void Take(const F4SE::MessagingInterface::Message& a_message)
	{
		switch (a_message.type) {
		case F4SE::MessagingInterface::kGameDataReady:
			// It comes with every change of the game's own flag: false when loading starts, true when it's done.
			g_ready.store(false, std::memory_order_release);
			Write(a_message.data ? "game data: ready"sv : "game data: loading"sv);
			if (a_message.data) {
				OnDataReady();
			}
			break;
		case F4SE::MessagingInterface::kPreLoadGame:
			g_loadingSince.store(Now(), std::memory_order_release);
			g_loading.store(true, std::memory_order_release);
			Write("a save is loading: nothing's read until it has"sv);
			break;
		case F4SE::MessagingInterface::kPostLoadGame:
		case F4SE::MessagingInterface::kNewGame:
			if (g_ready.load(std::memory_order_acquire)) {
				LookAtLists();
				g_runner->Restart();
			}
			g_quiet.store(false, std::memory_order_release);
			g_loading.store(false, std::memory_order_release);
			Write(a_message.type == F4SE::MessagingInterface::kNewGame ? "a new game"sv : a_message.data ? "the save has loaded"sv : "the save didn't load, by the game's own word"sv);
			break;
		default:
			break;
		}
	}

	void F4SEAPI OnMessage(F4SE::MessagingInterface::Message* a_message)
	{
		constexpr auto kWhere = "in a message from the Script Extender"sv;
		if (!a_message) {
			return;
		}
		// A pass that's under way ends first, so that none goes on reading while the game takes down what it reads.
		bool mine = false;
		Safely(kWhere, [&] { g_lock.lock(); mine = true; });
		if (!mine) {
			return;
		}
		Safely(kWhere, [&] { Take(*a_message); });
		g_lock.unlock();
	}

	// Everything the passes will need, and then the listener and the task, once nothing is left that could
	// go wrong.
	void Install()
	{
		const auto& game = REL::Module::get();
		const auto  section = [&](REL::Segment::Name a_name) { const auto& found = game.segment(a_name); return Memory::Section{ found.address(), found.size() }; };
		g_sources.image = { game.base(), section(REL::Segment::rdata), section(REL::Segment::data) };
		if (g_sources.image.readOnly.size == 0 || g_sources.image.data.size == 0) {
			GoIdle("a section of the game's image wasn't found"sv);
			return;
		}
		const REL::Offset2ID database;
		g_sources.playerSlot = FindSlot(database, kPlayerSlot);
		g_handlerSlot = FindSlot(database, kHandlerSlot);
		if (g_idle.load()) {
			return;
		}
		const auto messaging = F4SE::GetMessagingInterface();
		const auto tasks = reinterpret_cast<const TaskInterfaceV2*>(F4SE::GetTaskInterface());
		if (!messaging || !tasks || tasks->interfaceVersion < 2 || !tasks->AddTaskPermanent) {
			GoIdle("the Script Extender has no messaging interface, or no permanent tasks"sv);
			return;
		}
		if (const auto folder = PluginsFolder()) {
			g_folder = *folder;
		} else {
			Write("files: the game's own folder wasn't found, so there are no lists of footwear"sv);
		}
		g_runner.emplace(g_sources, [](std::string_view a_line) { Write(a_line); });
		if (!messaging->RegisterListener(OnMessage)) {
			GoIdle("the Script Extender took no listener"sv);
			return;
		}
		tasks->AddTaskPermanent(static_cast<F4SE::ITaskDelegate*>(std::addressof(g_frameTask)));
		Write("a permanent task is registered: it reads her on each pass of the Script Extender's queue"sv);
	}

	// Installs, whatever comes of it: a fault or an error leaves the plugin loaded and idle. If the Script
	// Extender caught the fault, it would unload the plugin, and its task and its listener can't point at
	// code that's gone.
	void Start() noexcept
	{
		Safely("while loading"sv, [] { Install(); });
	}
}

// Read by the Script Extender before any of the plugin's code runs.
F4SE_EXPORT constinit auto F4SEPlugin_Version = []() noexcept {
	F4SE::PluginVersionData data{};

	data.PluginName(Plugin::NAME);
	data.PluginVersion(Plugin::VERSION);
	data.AuthorName(Plugin::AUTHOR);
	data.UsesAddressLibrary(true);
	data.UsesSigScanning(false);
	data.IsLayoutDependent(true);
	data.HasNoStructUse(false);
	data.CompatibleVersions({ F4SE::RUNTIME_1_10_984 });
	data.MinimumRequiredXSEVersion(kMinimumScriptExtender);

	return data;
}();

extern "C" DLLEXPORT bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* a_f4se)
{
	// No log, no plugin: a test build that can't write has nothing to show. Without it the scripts read
	// "no reading" and stay quiet.
	if (!OpenLog()) {
		return false;
	}
	bool started = false;
	try {
		if (!a_f4se) {
			Write("refused: no load interface; nothing changed"sv);
			return false;
		}
		g_sources.mainThread = REX::W32::GetCurrentThreadId();
		const auto runtime = a_f4se->RuntimeVersion();
		const auto scriptExtender = a_f4se->F4SEVersion();
		Write(std::format("{} {} loading, built from {}: game runtime {}, Script Extender {}", Plugin::NAME, Plugin::VERSION.string(), Plugin::COMMIT, runtime.string(), scriptExtender.string()));
		if (a_f4se->IsEditor()) {
			Write("refused: the Creation Kit; nothing changed"sv);
			return false;
		}
		if (!std::ranges::any_of(kVerifiedRuntimes, [&](const REL::Version& a_verified) { return a_verified == runtime; })) {
			Write(std::format("refused: this build wasn't made for runtime {}; nothing changed", runtime.string()));
			return false;
		}
		if (scriptExtender < kMinimumScriptExtender) {
			Write(std::format("refused: Script Extender {} is older than {}; nothing changed", scriptExtender.string(), kMinimumScriptExtender.string()));
			return false;
		}
		const auto database = OpenDatabase(runtime);
		if (!database) {
			Write(std::format("refused: Address Library's file for {} isn't there, or isn't whole; nothing changed", runtime.string()));
			return false;
		}

		// From here on the plugin never refuses: the Script Extender would unload it, and its task and its
		// listener can't point at code that's gone. If need be it stays loaded, and idle.
		started = true;
		F4SE::Init(a_f4se, false);
		Start();
		return true;
	} catch (...) {
		if (!started) {
			Write("refused: an error at load (a C++ exception); nothing changed"sv);
			return false;
		}
		GoIdle("an error at load (a C++ exception)"sv);
		return true;
	}
}

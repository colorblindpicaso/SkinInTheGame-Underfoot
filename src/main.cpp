// Skin in the Game: Underfoot, stage A: the log only.
//
// What this build does (the hub's spec, revised by its entry 136, fixed by its 177 and 184 after
// Proctor's two reviews, 28 and 29 November 2026): it declares itself to the Script Extender and
// checks that the game and the Script Extender are builds it has been verified on. When the game's
// data has finished loading, it peeks at the two candidate functions' bytes, takes the addresses of
// the two singletons it reads from IDs matched exactly in the database, and builds a map from each
// material's havok ID to the material form. Then, on each pass of the Script Extender's task queue,
// it reads the ground under the player from her character controller and logs each change. It hooks
// nothing, patches nothing, and writes nothing to the game or to any global.
//
// The three conditions it answers (adopted 26 November 2026): fail safe; the IDs checked against
// 1.10.984 first; read-only and minimal. Anything unexpected leaves it idle, with one log line
// that names the check that failed.

#include "MaterialTable.h"
#include "Plugin.h"

#include "REL/Offset2ID.h"

namespace
{
	// The runtimes whose addresses have been checked against the player's own Address Library
	// database (the hub's entry 122, 27 November 2026). Any other runtime is refused before the
	// library opens the database or touches any address.
	constexpr REL::Version kVerifiedRuntimes[]{ F4SE::RUNTIME_1_10_984 };

	// The Script Extender build that runtime needs, declared as the minimum below and checked again
	// at load. 0.7.2's task interface has the permanent task (its PluginAPI.h, F4SETaskInterface).
	constexpr REL::Version kMinimumScriptExtender{ 0, 7, 2, 0 };

	struct NamedID
	{
		std::string_view name;
		std::uint64_t    id;
	};

	// The peek's two candidates (the hub's entries 122 and 128): their next-gen IDs and these names
	// come from Footstep Material Fix's source. Stage A doesn't call or hook them; the bytes are
	// kept for the fallback.
	constexpr NamedID kPeekTargets[]{
		{ "BGSFootstepSet::GetFootstep"sv, 2203170 },
		{ "BGSMaterialType::GetByID"sv, 2203310 },
	};

	// The two singletons this build reads, by their slots in the game's data section. The plugin
	// takes each slot's address from its own exact match in the database, never from the library's
	// lookup, so the ID it checks is the ID it uses (Proctor's 4.7). The library at 15f504e uses the
	// same two IDs on next-gen: PlayerCharacter.h line 268 (a slot holding an NiPointer, whose only
	// member is the pointer) and TESDataHandler.h line 97 (a slot holding the pointer).
	constexpr NamedID kPlayerSlot{ "PlayerCharacter's singleton"sv, 2690919 };
	constexpr NamedID kHandlerSlot{ "TESDataHandler's singleton"sv, 2688883 };

	constexpr std::size_t   kPeekBefore = 16;
	constexpr std::size_t   kPeekAt = 32;
	constexpr std::size_t   kParentWalkLimit = 16;                // parents above the material itself
	constexpr std::size_t   kChainLength = 1 + kParentWalkLimit;  // the material and its parents
	constexpr std::size_t   kNameLength = 64;                     // a material's name, with its end
	constexpr int           kShallowLimit = 8;                    // string-pool entries that point on
	constexpr std::uint32_t kMaterialLimit = 4096;                // more forms than this: a misread
	constexpr std::size_t   kFileLimit = 8192;                    // more files than this: a misread
	constexpr std::int32_t  kGroupOther = 5;

	// The log's ceilings (Proctor's 4.5): lines a pass can write, per minute, and lines of any kind,
	// per session. A ground line is about 300 bytes, so the session's log stays under about 3 MB.
	constexpr std::uint32_t kLinesPerMinute = 120;
	constexpr std::uint64_t kLinesPerSession = 10000;

	// The two structured exceptions a read here may catch (FaultFilter): an access violation
	// (STATUS_ACCESS_VIOLATION) and an in-page error (STATUS_IN_PAGE_ERROR).
	constexpr unsigned long kAccessViolation = 0xC0000005UL;
	constexpr unsigned long kInPageError = 0xC0000006UL;

	// The classes, by the decorated names in their RTTI.
	constexpr std::string_view kPlayerClasses[]{
		".?AVPlayerCharacter@@"sv,
	};
	constexpr std::string_view kControllerClasses[]{
		".?AVbhkCharProxyController@@"sv,
		".?AVbhkCharRigidBodyController@@"sv,
	};

	enum class ReadResult
	{
		kRead,
		kNoChain,
		kFault,
		kTooMany
	};

	// Which part of a class check failed: one value for each way out (Proctor's 4.11).
	enum class TypeRead
	{
		kRead,
		kVtable,
		kLocator,
		kLocatorCheck,
		kDescriptor,
		kFault
	};

	// The link of the chain to her controller that a read was on.
	enum class ChainStep : std::uint32_t
	{
		kProcess,
		kMiddleHigh,
		kController
	};

	struct MaterialInfo
	{
		std::uint32_t    formID{ 0 };
		std::string      name;
		std::int32_t     group{ kGroupOther };
		std::string_view editorID;
		std::uint32_t    tabledFormID{ 0 };  // the form the table matched: itself or a parent; 0 if none
	};

	// One file the table names, with the compile index the game gave it. Plain values only, so a
	// structured-exception block can fill it.
	struct FileIndex
	{
		std::string_view name;
		std::uint8_t     index{ 0xFF };
		bool             found{ false };
	};

	// One material form, read into plain values inside a structured-exception block: its IDs, its
	// name, and its own form ID followed by its parents'.
	struct MaterialRaw
	{
		bool          present{ false };
		std::uint32_t formID{ 0 };
		std::uint32_t materialID{ 0 };
		char          name[kNameLength]{};
		std::uint32_t chain[kChainLength]{};
		std::size_t   chainLength{ 0 };
		bool          chainCut{ false };  // a parent remained past the limit
	};

	// One pass's reading of her controller's support fields. Plain values only.
	struct Sample
	{
		std::uint32_t material{ 0 };
		std::int32_t  layer{ 0 };
		std::int32_t  supportCount{ 0 };
		std::uint8_t  state{ 0 };
		float         waterHeight{ 0.0F };
		float         height{ 0.0F };
	};

	// The game image's base and the three sections every read is bounded by.
	struct ImageView
	{
		std::uintptr_t base{ 0 };
		REL::Segment   text;
		REL::Segment   rdata;
		REL::Segment   data;
	};

	// Set at data ready, before the frame task is registered, and only read after it: F4SE takes
	// its task lock both to register a permanent task and to run each pass (f4se 0.7.2,
	// Hooks_Threads.cpp), which orders the two.
	std::unordered_map<std::uint32_t, MaterialInfo> g_materials;  // by havok material ID
	ImageView                                       g_image;
	std::uintptr_t                                  g_playerSlot{ 0 };

	// Shared by the frame task and the Script Extender's messages, which can come on another thread.
	std::atomic<bool>          g_idle{ false };
	std::atomic<bool>          g_dataDone{ false };    // the data-ready work has run, once
	std::atomic<bool>          g_dataPaused{ false };  // the data went from ready to not ready
	std::atomic<bool>          g_loading{ false };     // a save is loading
	std::atomic<std::uint32_t> g_restarts{ 0 };        // loads and new games so far
	std::atomic<std::uint64_t> g_sessionLines{ 0 };

	// The frame task's own state: touched by the task alone.
	struct Reading
	{
		bool           runningLogged{ false };
		std::uint32_t  restartsSeen{ 0 };
		std::uintptr_t checkedPlayer{ 0 };
		std::uintptr_t checkedPlayerVtable{ 0 };
		std::uintptr_t checkedController{ 0 };
		std::uintptr_t checkedControllerVtable{ 0 };
		bool           haveLast{ false };
		std::uint32_t  lastMaterial{ 0 };
		std::int32_t   lastLayer{ 0 };
		bool           lastBelowWater{ false };
		std::uint64_t  passesOnLast{ 0 };

		// the minute's counts
		bool                                  minuteStarted{ false };
		std::chrono::steady_clock::time_point minuteStarts{};
		std::uint64_t                         passes{ 0 };
		std::uint64_t                         paused{ 0 };
		std::uint64_t                         noChain{ 0 };
		std::uint64_t                         offGround{ 0 };
		std::uint64_t                         changes{ 0 };
		std::uint64_t                         unwritten{ 0 };
		std::uint32_t                         minuteLines{ 0 };
	};
	Reading g_reading;

	// Every line the plugin writes goes through here, so the session's ceiling holds for all of
	// them. The line that reaches the ceiling is written, then one more says so, and the plugin
	// goes idle (Proctor's 4.18). The idle line, which comes once a session, is written whatever
	// the count, so a reason is never lost.
	void Write(std::string_view a_line, bool a_idleLine = false) noexcept
	{
		const auto count = g_sessionLines.fetch_add(1, std::memory_order_relaxed) + 1;
		if (count <= kLinesPerSession || a_idleLine) {
			spdlog::info("{}", a_line);
		}
		if (count == kLinesPerSession) {
			g_idle.store(true, std::memory_order_release);
			spdlog::info("log: that was line {}, the session's ceiling: nothing more is written, and the plugin is idle for the rest of the session", kLinesPerSession);
		}
	}

	// Stops the plugin for the rest of the session, with one line that names the check that failed.
	void GoIdle(std::string_view a_why) noexcept
	{
		if (g_idle.exchange(true, std::memory_order_acq_rel)) {
			return;
		}
		try {
			Write(std::format("idle for the rest of the session: {}", a_why), true);
		} catch (...) {
		}
	}

	[[nodiscard]] bool IsVerified(const REL::Version& a_runtime) noexcept
	{
		for (const auto& verified : kVerifiedRuntimes) {
			if (a_runtime == verified) {
				return true;
			}
		}
		return false;
	}

	// The player's Documents folder, through the shell call the library itself uses.
	[[nodiscard]] std::optional<std::filesystem::path> DocumentsFolder()
	{
		wchar_t*   buffer = nullptr;
		const auto result = REX::W32::SHGetKnownFolderPath(REX::W32::FOLDERID_Documents, REX::W32::KF_FLAG_DEFAULT, nullptr, std::addressof(buffer));
		const std::unique_ptr<wchar_t[], decltype(&REX::W32::CoTaskMemFree)> owned(buffer, REX::W32::CoTaskMemFree);
		if (result != 0 || !owned) {
			return std::nullopt;
		}
		return std::filesystem::path{ owned.get() };
	}

	// Opens Documents\My Games\Fallout4\F4SE\<plugin name>.log, fresh at each launch. Every line
	// carries the tag [underfoot]. False if the file can't be opened (Proctor's 4.9): then the
	// plugin refuses to load, because a stage A build that can't log has nothing to show.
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
			*path /= std::string{ Plugin::NAME } + ".log";

			auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
			auto log = std::make_shared<spdlog::logger>("underfoot", std::move(sink));
			log->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%n] [%l] %v");
			log->set_level(spdlog::level::info);
			log->flush_on(spdlog::level::info);
			spdlog::set_default_logger(std::move(log));
			return true;
		} catch (...) {
			return false;
		}
	}

	[[nodiscard]] std::string HexBytes(const std::uint8_t* a_bytes, std::size_t a_count)
	{
		std::string text;
		text.reserve(a_count * 3);
		for (std::size_t i = 0; i < a_count; ++i) {
			if (i != 0) {
				text += ' ';
			}
			text += std::format("{:02X}", a_bytes[i]);
		}
		return text;
	}

	// True if a_length bytes from a_address lie inside the section, with no sum that can wrap.
	[[nodiscard]] bool InSegment(const REL::Segment& a_segment, std::uintptr_t a_address, std::size_t a_length) noexcept
	{
		const auto start = a_segment.address();
		const auto size = a_segment.size();
		return size != 0 && a_length <= size && a_address >= start && a_address - start <= size - a_length;
	}

	[[nodiscard]] ImageView ViewImage()
	{
		const auto& game = REL::Module::get();
		return { game.base(), game.segment(REL::Segment::text), game.segment(REL::Segment::rdata), game.segment(REL::Segment::data) };
	}

	// --- The readers. Every read of the game's memory happens in one of these, inside a
	// structured-exception block whose filter is FaultFilter. They hold plain values only, as such
	// a block requires.

	// The one layout this build reads by hand. A BSFixedString is its string-pool entry's pointer
	// and nothing else: its only member is "BSStringPool::Entry* _data; // 0" (the library at
	// 15f504e, RE/Bethesda/BSFixedString.h, line 204), and its accessor for that pointer,
	// hash_accessor, is protected (line 164). A standard-layout class's first member sits at its
	// start, so the material's name (BGSMaterialType::materialName, TESForms.h line 2333) is read as
	// one pointer. If the library's layout ever changes, these stop the build.
	static_assert(std::is_standard_layout_v<RE::BSFixedString>);
	static_assert(sizeof(RE::BSFixedString) == sizeof(RE::BSStringPool::Entry*));

	// The code of the last exception a reader caught, for the idle line that follows it.
	std::atomic<unsigned long> g_faultCode{ 0 };

	// Which exception codes count as a bad read: the hub's ruling of 29 November 2026 (its 184), on
	// Proctor's 4.15. An access violation (0xC0000005) and an in-page error (0xC0000006, a page that
	// can't be read in) both count: the reader returns a fault, and the plugin idles with a line
	// that names the code. A guard-page violation (0x80000001) and every other code go on to the
	// game's own handlers, as they would without the plugin: swallowing a guard page would break
	// another thread's stack later anyway.
	[[nodiscard]] int FaultFilter(unsigned long a_code) noexcept
	{
		if (a_code == kAccessViolation || a_code == kInPageError) {
			g_faultCode.store(a_code, std::memory_order_relaxed);
			return EXCEPTION_EXECUTE_HANDLER;
		}
		return EXCEPTION_CONTINUE_SEARCH;
	}

	// The caught code, in words, for an idle line.
	[[nodiscard]] std::string FaultText()
	{
		const auto code = g_faultCode.load(std::memory_order_relaxed);
		return std::format("{} (0x{:08X})", code == kInPageError ? "an in-page error" : "an access violation", code);
	}

	// One pointer-sized word.
	[[nodiscard]] ReadResult ReadWord(std::uintptr_t a_address, std::uintptr_t& a_value) noexcept
	{
		__try {
			a_value = *reinterpret_cast<const volatile std::uintptr_t*>(a_address);
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// A run of bytes, for the peek.
	[[nodiscard]] ReadResult CopyBytes(std::uintptr_t a_from, std::uint8_t* a_to, std::size_t a_count) noexcept
	{
		__try {
			const auto from = reinterpret_cast<const volatile std::uint8_t*>(a_from);
			for (std::size_t i = 0; i < a_count; ++i) {
				a_to[i] = from[i];
			}
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// The compile index of each file the table names, by one walk of the game's file list, which
	// stops at a fixed length. a_walked is the number of files reached. Not noexcept: the library's
	// list iterator can throw in principle, and that goes on to the caller's catch.
	[[nodiscard]] ReadResult ReadFileIndices(std::uintptr_t a_handler, FileIndex* a_files, std::size_t a_count, std::size_t& a_walked)
	{
		volatile std::size_t walked = 0;
		__try {
			auto& list = reinterpret_cast<RE::TESDataHandler*>(a_handler)->files;
			for (auto it = list.begin(); it != list.end(); ++it) {
				walked = walked + 1;
				if (walked > kFileLimit) {
					a_walked = walked;
					return ReadResult::kTooMany;
				}
				const RE::TESFile* file = *it;
				if (!file) {
					continue;
				}
				const auto length = ::strnlen(file->filename, std::size(file->filename));
				for (std::size_t i = 0; i < a_count; ++i) {
					auto& wanted = a_files[i];
					if (!wanted.found && wanted.name.size() == length && ::_strnicmp(file->filename, wanted.name.data(), length) == 0) {
						wanted.found = true;
						wanted.index = file->compileIndex;
					}
				}
			}
			a_walked = walked;
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			a_walked = walked;
			return ReadResult::kFault;
		}
	}

	[[nodiscard]] ReadResult ReadMaterialCount(std::uintptr_t a_handler, std::uint32_t& a_count) noexcept
	{
		__try {
			a_count = reinterpret_cast<RE::TESDataHandler*>(a_handler)->GetFormArray<RE::BGSMaterialType>().size();
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// One material form. Its name is read through its string-pool entry: a shallow entry points on
	// to another, and that walk stops at a fixed length, as the walk up its parents does.
	[[nodiscard]] ReadResult ReadMaterial(std::uintptr_t a_handler, std::uint32_t a_index, MaterialRaw& a_raw) noexcept
	{
		__try {
			auto& forms = reinterpret_cast<RE::TESDataHandler*>(a_handler)->GetFormArray<RE::BGSMaterialType>();
			if (a_index >= forms.size()) {
				return ReadResult::kNoChain;
			}
			const RE::BGSMaterialType* material = forms[a_index];
			if (!material) {
				a_raw.present = false;
				return ReadResult::kRead;
			}
			a_raw.present = true;
			a_raw.formID = material->GetFormID();
			a_raw.materialID = material->materialID;

			// The name's one field, read raw: the library's accessor for it is protected (see the
			// layout checks above the readers).
			const RE::BSStringPool::Entry* entry = *reinterpret_cast<RE::BSStringPool::Entry* const*>(std::addressof(material->materialName));
			for (int hop = 0; entry && entry->shallow() && hop < kShallowLimit; ++hop) {
				entry = entry->_right;
			}
			std::size_t length = 0;
			if (entry && !entry->shallow() && !entry->wide()) {
				const auto text = reinterpret_cast<const char*>(entry + 1);
				for (; length + 1 < kNameLength && text[length] != '\0'; ++length) {
					a_raw.name[length] = text[length];
				}
			}
			a_raw.name[length] = '\0';

			const RE::BGSMaterialType* step = material;
			std::size_t                depth = 0;
			for (; step && depth < kChainLength; ++depth, step = step->parentType) {
				a_raw.chain[depth] = step->GetFormID();
			}
			a_raw.chainLength = depth;
			a_raw.chainCut = step != nullptr;
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// Copies the decorated type name of a polymorphic object into a_name, read through its vtable
	// in Microsoft's x64 layout: the slot before the vtable's first entry points at the complete
	// object locator, which holds its own offset in the image and its type descriptor's, and the
	// descriptor holds the name. Every pointer on the way must lie in the game's own sections, and
	// each way out has its own value.
	[[nodiscard]] TypeRead ReadTypeName(const ImageView& a_image, std::uintptr_t a_object, char* a_name, std::size_t a_size) noexcept
	{
		__try {
			const auto vtable = *reinterpret_cast<const std::uintptr_t*>(a_object);
			if (vtable < sizeof(std::uintptr_t) || !InSegment(a_image.rdata, vtable - sizeof(std::uintptr_t), sizeof(std::uintptr_t))) {
				return TypeRead::kVtable;
			}
			const auto locator = *reinterpret_cast<const std::uintptr_t*>(vtable - sizeof(std::uintptr_t));
			if (!InSegment(a_image.rdata, locator, 24)) {
				return TypeRead::kLocator;
			}
			const auto signature = *reinterpret_cast<const std::uint32_t*>(locator);
			const auto descriptorOffset = *reinterpret_cast<const std::uint32_t*>(locator + 12);
			const auto selfOffset = *reinterpret_cast<const std::uint32_t*>(locator + 20);
			if (signature != 1 || a_image.base + selfOffset != locator) {
				return TypeRead::kLocatorCheck;
			}
			const auto descriptor = a_image.base + descriptorOffset;
			if (!InSegment(a_image.data, descriptor, 16 + a_size)) {
				return TypeRead::kDescriptor;
			}
			const auto name = reinterpret_cast<const char*>(descriptor + 16);
			std::size_t i = 0;
			for (; i + 1 < a_size && name[i] != '\0'; ++i) {
				a_name[i] = name[i];
			}
			a_name[i] = '\0';
			return TypeRead::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return TypeRead::kFault;
		}
	}

	// The chain from the player to her controller: her process, its middle-high data, and the
	// controller's pointer. Each link is checked for empty; a_step names the link a read was on.
	[[nodiscard]] ReadResult ReadChain(std::uintptr_t a_player, std::uintptr_t& a_controller, ChainStep& a_step) noexcept
	{
		volatile std::uint32_t step = 0;
		__try {
			const auto player = reinterpret_cast<const RE::PlayerCharacter*>(a_player);
			const auto process = player->currentProcess;
			if (!process) {
				return ReadResult::kNoChain;
			}
			step = 1;
			const auto middle = process->middleHigh;
			if (!middle) {
				return ReadResult::kNoChain;
			}
			step = 2;
			const auto controller = middle->charController.get();
			if (!controller) {
				return ReadResult::kNoChain;
			}
			a_controller = reinterpret_cast<std::uintptr_t>(controller);
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			a_step = static_cast<ChainStep>(step);
			return ReadResult::kFault;
		}
	}

	// Her controller's support fields, and her height. Read only after the controller's class has
	// passed its check.
	[[nodiscard]] ReadResult ReadSupport(std::uintptr_t a_player, std::uintptr_t a_controller, Sample& a_sample) noexcept
	{
		__try {
			const auto controller = reinterpret_cast<const RE::bhkCharacterController*>(a_controller);
			a_sample.material = controller->supportMaterial;
			a_sample.layer = controller->supportLayer.underlying();
			a_sample.supportCount = controller->supportCount;
			a_sample.state = controller->surfaceInfo.supportedState.underlying();
			a_sample.waterHeight = controller->waterHeight;
			a_sample.height = reinterpret_cast<const RE::PlayerCharacter*>(a_player)->data.location.z;
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// --- The work around them.

	[[nodiscard]] std::string_view TypeReadText(TypeRead a_read) noexcept
	{
		switch (a_read) {
		case TypeRead::kVtable:
			return "its vtable isn't inside the game's read-only data"sv;
		case TypeRead::kLocator:
			return "its type record isn't inside the game's read-only data"sv;
		case TypeRead::kLocatorCheck:
			return "its type record fails its own signature or self-reference"sv;
		case TypeRead::kDescriptor:
			return "its type name isn't inside the game's data"sv;
		case TypeRead::kFault:
			return "a read of its type record faulted"sv;
		default:
			return "its type record was read"sv;
		}
	}

	[[nodiscard]] std::string_view ChainStepText(ChainStep a_step) noexcept
	{
		switch (a_step) {
		case ChainStep::kProcess:
			return "the player's process pointer"sv;
		case ChainStep::kMiddleHigh:
			return "her process's middle-high data pointer"sv;
		default:
			return "her character controller's pointer"sv;
		}
	}

	// Checks an object's class by its RTTI name. True if it's one of a_classes; otherwise the
	// plugin goes idle, with a line that names the object and which part of the check failed.
	[[nodiscard]] bool CheckClass(std::uintptr_t a_object, std::span<const std::string_view> a_classes, std::string_view a_what, std::string_view a_expected, std::string& a_class)
	{
		char       name[96]{};
		const auto read = ReadTypeName(g_image, a_object, name, sizeof(name));
		if (read == TypeRead::kFault) {
			GoIdle(std::format("{}'s class check failed: {}: {}", a_what, TypeReadText(read), FaultText()));
			return false;
		}
		if (read != TypeRead::kRead) {
			GoIdle(std::format("{}'s class check failed: {}", a_what, TypeReadText(read)));
			return false;
		}
		const std::string_view found{ name };
		if (std::ranges::find(a_classes, found) == a_classes.end()) {
			GoIdle(std::format("{}'s class reads \"{}\", not {}", a_what, found, a_expected));
			return false;
		}
		a_class = found;
		return true;
	}

	// An ID's offset by an exact match. For an ID its database lacks, the library's own lookup
	// hands back the next ID's offset without a word (REL::IDDB::id2offset checks only for the
	// end on these runtimes), so every ID is found here.
	[[nodiscard]] std::optional<std::uint64_t> FindExact(const REL::Offset2ID& a_database, std::uint64_t a_id)
	{
		const auto entry = std::ranges::find_if(a_database, [&](const auto& a_entry) { return a_entry.id == a_id; });
		if (entry == a_database.end()) {
			return std::nullopt;
		}
		return entry->offset;
	}

	// A singleton's slot: in the database exactly, and inside the game's data section. On a
	// failure, a_problem says which.
	[[nodiscard]] std::optional<std::uintptr_t> ResolveSlot(const REL::Offset2ID& a_database, const NamedID& a_slot, std::string& a_problem)
	{
		const auto found = FindExact(a_database, a_slot.id);
		if (!found) {
			a_problem = std::format("{}, ID {}, isn't in the database", a_slot.name, a_slot.id);
			Write(std::format("id: {}", a_problem));
			return std::nullopt;
		}
		const auto address = g_image.base + static_cast<std::uintptr_t>(*found);
		if (!InSegment(g_image.data, address, sizeof(std::uintptr_t))) {
			a_problem = std::format("{}, ID {}, offset 0x{:X}, lies outside the game's data section", a_slot.name, a_slot.id, *found);
			Write(std::format("id: {}", a_problem));
			return std::nullopt;
		}
		Write(std::format("id: {}, ID {}, is in the database at offset 0x{:X}, inside the game's data section", a_slot.name, a_slot.id, *found));
		return address;
	}

	// The peek: it reads, and never writes, the bytes around each candidate's address, keeping
	// every read inside the game's code section. False if a read faulted (the plugin is then idle).
	[[nodiscard]] bool PeekTargets(const REL::Offset2ID& a_database)
	{
		for (const auto& target : kPeekTargets) {
			const auto found = FindExact(a_database, target.id);
			if (!found) {
				Write(std::format("peek: {}, ID {}: not in the database; nothing read", target.name, target.id));
				continue;
			}

			const auto offset = static_cast<std::uintptr_t>(*found);
			const auto address = g_image.base + offset;
			if (address < kPeekBefore || !InSegment(g_image.text, address - kPeekBefore, kPeekBefore + kPeekAt)) {
				Write(std::format("peek: {}, ID {}, offset 0x{:X}: outside the code section; nothing read", target.name, target.id, offset));
				continue;
			}

			std::array<std::uint8_t, kPeekBefore + kPeekAt> bytes{};
			if (CopyBytes(address - kPeekBefore, bytes.data(), bytes.size()) == ReadResult::kFault) {
				GoIdle(std::format("the peek's read at {}, offset 0x{:X}, faulted: {}", target.name, offset, FaultText()));
				return false;
			}
			Write(std::format("peek: {}, ID {}, offset 0x{:X}: the {} bytes before: {} | the {} bytes at: {}", target.name, target.id, offset, kPeekBefore, HexBytes(bytes.data(), kPeekBefore), kPeekAt, HexBytes(bytes.data() + kPeekBefore, kPeekAt)));
		}
		return true;
	}

	// The material map: every material form, by its havok ID, with its group from the hub's table
	// (appendix A). A material the table lacks takes the group of its nearest parent that the table
	// has, up to 16 parents up, or 5 if none. Every read of the game's memory goes through the
	// readers, so a bad pointer idles the plugin with a line that says where. False if the plugin
	// is idle.
	[[nodiscard]] bool BuildMaterialMap(std::uintptr_t a_handler)
	{
		// 1. The compile index of each file the table names.
		std::vector<FileIndex> files;
		for (const auto& entry : MaterialTable::kEntries) {
			if (std::ranges::find(files, entry.file, &FileIndex::name) == files.end()) {
				files.push_back(FileIndex{ entry.file });
			}
		}
		std::size_t walked = 0;
		switch (ReadFileIndices(a_handler, files.data(), files.size(), walked)) {
		case ReadResult::kFault:
			GoIdle(std::format("materials: a read faulted in the game's file list, at file {}: {}", walked, FaultText()));
			return false;
		case ReadResult::kTooMany:
			GoIdle(std::format("materials: the game's file list runs past {} files, so it was misread", kFileLimit));
			return false;
		default:
			break;
		}

		std::string filesText;
		for (const auto& file : files) {
			if (!filesText.empty()) {
				filesText += "; ";
			}
			if (file.found && file.index != 0xFF) {
				filesText += std::format("{} at index 0x{:02X}", file.name, file.index);
			} else {
				filesText += std::format("{} not loaded", file.name);
			}
		}
		Write(std::format("materials: the game's file list holds {} files; the table's files: {}", walked, filesText));

		std::unordered_map<std::uint32_t, const MaterialTable::Entry*> table;
		for (const auto& entry : MaterialTable::kEntries) {
			const auto file = std::ranges::find(files, entry.file, &FileIndex::name);
			if (file == files.end() || !file->found || file->index == 0xFF) {
				continue;
			}
			// A full plugin's form ID: its compile index, then the local ID. All four files are full.
			table.emplace((static_cast<std::uint32_t>(file->index) << 24) | entry.localID, &entry);
		}

		// 2. Each material form, read into plain values.
		std::uint32_t count = 0;
		if (ReadMaterialCount(a_handler, count) == ReadResult::kFault) {
			GoIdle(std::format("materials: a read of the material form list's size faulted: {}", FaultText()));
			return false;
		}
		if (count > kMaterialLimit) {
			GoIdle(std::format("materials: the material form list claims {} forms, more than {}, so it was misread", count, kMaterialLimit));
			return false;
		}
		std::vector<MaterialRaw> raws(count);
		for (std::uint32_t i = 0; i < count; ++i) {
			switch (ReadMaterial(a_handler, i, raws[i])) {
			case ReadResult::kFault:
				GoIdle(std::format("materials: a read faulted at material form {} of {}: {}", i + 1, count, FaultText()));
				return false;
			case ReadResult::kNoChain:
				GoIdle(std::format("materials: the material form list shrank below {} forms while it was read", i + 1));
				return false;
			default:
				break;
			}
		}

		// 3. The map, from the plain values.
		std::size_t forms = 0;
		std::size_t byTable = 0;
		std::size_t byParent = 0;
		std::size_t byNeither = 0;
		std::size_t cut = 0;
		std::size_t shared = 0;
		std::unordered_map<std::uint32_t, bool> matched;  // the table's form IDs that a material form has
		for (const auto& raw : raws) {
			if (!raw.present) {
				continue;
			}
			++forms;
			if (raw.chainCut) {
				++cut;
			}
			if (table.contains(raw.formID)) {
				matched.emplace(raw.formID, true);
			}

			MaterialInfo info;
			info.formID = raw.formID;
			info.name = raw.name;
			for (std::size_t depth = 0; depth < raw.chainLength; ++depth) {
				if (const auto it = table.find(raw.chain[depth]); it != table.end()) {
					info.group = it->second->group;
					info.editorID = it->second->editorID;
					info.tabledFormID = raw.chain[depth];
					break;
				}
			}
			if (info.tabledFormID == 0) {
				++byNeither;
			} else if (info.tabledFormID == info.formID) {
				++byTable;
			} else {
				++byParent;
			}

			const auto [it, inserted] = g_materials.try_emplace(raw.materialID, info);
			if (!inserted) {
				++shared;
				Write(std::format("materials: havok ID 0x{:08X} is shared by 0x{:08X} \"{}\" (group {}) and 0x{:08X} \"{}\" (group {}); the first is kept", raw.materialID, it->second.formID, it->second.name, it->second.group, info.formID, info.name, info.group));
			}
		}

		Write(std::format("materials: {} forms; the table resolved {} of its {} entries; {} took their group from the table, {} from a parent, {} from neither (group 5); {} walks stopped at 16 parents; the map holds {} havok IDs, {} shared",
			forms, table.size(), std::size(MaterialTable::kEntries), byTable, byParent, byNeither, cut, g_materials.size(), shared));

		// The table's rows whose file is loaded but which no material form matched (Proctor's 8.3).
		std::string unmatched;
		std::size_t unmatchedCount = 0;
		for (const auto& [formID, entry] : table) {
			if (matched.contains(formID)) {
				continue;
			}
			if (++unmatchedCount <= 12) {
				unmatched += std::format("{}{} 0x{:06X} {}", unmatched.empty() ? "" : "; ", entry->file, entry->localID, entry->editorID);
			}
		}
		if (table.empty()) {
			Write("materials: no table row resolved, since none of the table's files is loaded"sv);
		} else if (unmatchedCount == 0) {
			Write("materials: every resolved table row matched a material form"sv);
		} else {
			Write(std::format("materials: {} resolved table rows matched no material form: {}{}", unmatchedCount, unmatched, unmatchedCount > 12 ? std::format("; and {} more", unmatchedCount - 12) : std::string{}));
		}

		if (g_materials.empty()) {
			GoIdle("the material map is empty: no material form was read"sv);
			return false;
		}
		return true;
	}

	// The budget for the lines a pass can write, ground changes and class checks: past it, they are
	// counted, and not written, until the next minute's line.
	[[nodiscard]] bool MinuteAllows()
	{
		auto& r = g_reading;
		if (r.minuteLines < kLinesPerMinute) {
			++r.minuteLines;
			return true;
		}
		if (r.minuteLines == kLinesPerMinute) {
			++r.minuteLines;
			Write(std::format("log: {} lines this minute, its ceiling: the rest of this minute's lines are counted, not written", kLinesPerMinute));
		}
		++r.unwritten;
		return false;
	}

	// One line a minute with the minute's counts, and how long the minute really was.
	void LogMinute(std::chrono::steady_clock::time_point a_now)
	{
		auto& r = g_reading;
		if (!r.minuteStarted) {
			r.minuteStarted = true;
			r.minuteStarts = a_now;
			return;
		}
		if (a_now - r.minuteStarts < std::chrono::minutes(1)) {
			return;
		}
		const std::chrono::duration<double> seconds = a_now - r.minuteStarts;
		Write(std::format("minute: {:.1f} seconds, {} passes: {} paused for a load or for game data, {} without the chain to her controller, {} off the ground, {} changes, {} lines not written",
			seconds.count(), r.passes, r.paused, r.noChain, r.offGround, r.changes, r.unwritten));
		r.minuteStarts = a_now;
		r.passes = 0;
		r.paused = 0;
		r.noChain = 0;
		r.offGround = 0;
		r.changes = 0;
		r.unwritten = 0;
		r.minuteLines = 0;
	}

	void LogChange(const Sample& a_sample, bool a_belowWater)
	{
		const auto found = g_materials.find(a_sample.material);
		std::string mapped = "no match";
		if (found != g_materials.end()) {
			const auto& info = found->second;
			std::string how = "from neither";
			if (info.tabledFormID == info.formID) {
				how = std::format("from the table, {}", info.editorID);
			} else if (info.tabledFormID != 0) {
				how = std::format("from its parent 0x{:08X}, {}", info.tabledFormID, info.editorID);
			}
			mapped = std::format("form 0x{:08X} \"{}\", group {} ({})", info.formID, info.name, info.group, how);
		}

		Write(std::format("ground: material 0x{:08X} -> {} | layer {} | support state {}, count {} | water height {:.2f}, her height {:.2f}, below water {} | {} passes on the one before",
			a_sample.material, mapped, a_sample.layer, static_cast<unsigned>(a_sample.state), a_sample.supportCount, a_sample.waterHeight, a_sample.height, a_belowWater, g_reading.haveLast ? g_reading.passesOnLast : 0));
	}

	// Each pass of the Script Extender's task queue, on the thread that runs it. The common path
	// reads, compares and counts: it doesn't allocate, lock or format. Formatting happens only on a
	// change, a check, a fault or the minute's line.
	void Poll() noexcept
	{
		if (g_idle.load(std::memory_order_acquire)) {
			return;
		}
		try {
			auto&      r = g_reading;
			const auto now = std::chrono::steady_clock::now();
			if (!r.runningLogged) {
				r.runningLogged = true;
				Write("frame task: running; it reads once each pass of the Script Extender's task queue"sv);
			}
			LogMinute(now);
			++r.passes;

			// A load in progress, or game data gone from ready: nothing is read until it ends.
			if (g_loading.load(std::memory_order_acquire) || g_dataPaused.load(std::memory_order_acquire)) {
				++r.paused;
				return;
			}
			// After a load or a new game, everything is checked again.
			if (const auto restarts = g_restarts.load(std::memory_order_acquire); restarts != r.restartsSeen) {
				r.restartsSeen = restarts;
				r.haveLast = false;
				r.checkedPlayer = 0;
				r.checkedPlayerVtable = 0;
				r.checkedController = 0;
				r.checkedControllerVtable = 0;
			}

			// The player, from the slot whose ID matched exactly.
			std::uintptr_t player = 0;
			if (ReadWord(g_playerSlot, player) == ReadResult::kFault) {
				GoIdle(std::format("a read of PlayerCharacter's singleton slot faulted: {}", FaultText()));
				return;
			}
			if (player == 0) {
				++r.noChain;
				return;
			}

			// Her class, checked before anything is read through her but her vtable. A check is
			// remembered by the object's address and its vtable together, and both are read again
			// on every pass (Proctor's 4.3).
			std::uintptr_t playerVtable = 0;
			if (ReadWord(player, playerVtable) == ReadResult::kFault) {
				GoIdle(std::format("a read of the player's vtable faulted: {}", FaultText()));
				return;
			}
			if (player != r.checkedPlayer || playerVtable != r.checkedPlayerVtable) {
				std::string name;
				if (!CheckClass(player, kPlayerClasses, "the player"sv, ".?AVPlayerCharacter@@"sv, name)) {
					return;
				}
				r.checkedPlayer = player;
				r.checkedPlayerVtable = playerVtable;
				if (MinuteAllows()) {
					Write(std::format("player: checked, class {}", name));
				}
			}

			std::uintptr_t controller = 0;
			auto           step = ChainStep::kProcess;
			switch (ReadChain(player, controller, step)) {
			case ReadResult::kFault:
				GoIdle(std::format("a read faulted at {}: {}", ChainStepText(step), FaultText()));
				return;
			case ReadResult::kRead:
				break;
			default:
				++r.noChain;
				return;
			}

			// Her controller's class, checked before any of its fields is read (Proctor's 4.2).
			std::uintptr_t controllerVtable = 0;
			if (ReadWord(controller, controllerVtable) == ReadResult::kFault) {
				GoIdle(std::format("a read of her controller's vtable faulted: {}", FaultText()));
				return;
			}
			if (controller != r.checkedController || controllerVtable != r.checkedControllerVtable) {
				std::string name;
				if (!CheckClass(controller, kControllerClasses, "her controller"sv, "a character controller's (.?AVbhkCharProxyController@@ or .?AVbhkCharRigidBodyController@@)"sv, name)) {
					return;
				}
				r.checkedController = controller;
				r.checkedControllerVtable = controllerVtable;
				if (MinuteAllows()) {
					Write(std::format("controller: checked, class {}, at 0x{:X}", name, controller));
				}
			}

			Sample sample;
			if (ReadSupport(player, controller, sample) == ReadResult::kFault) {
				GoIdle(std::format("a read of her controller's support fields faulted: {}", FaultText()));
				return;
			}

			if (sample.state != static_cast<std::uint8_t>(RE::hknpCharacterSurfaceInfo::SupportedState::kSupported)) {
				++r.offGround;
				return;
			}

			const bool belowWater = sample.waterHeight > sample.height;
			if (r.haveLast && sample.material == r.lastMaterial && sample.layer == r.lastLayer && belowWater == r.lastBelowWater) {
				++r.passesOnLast;
				return;
			}

			++r.changes;
			if (MinuteAllows()) {
				LogChange(sample, belowWater);
			}
			r.haveLast = true;
			r.lastMaterial = sample.material;
			r.lastLayer = sample.layer;
			r.lastBelowWater = belowWater;
			r.passesOnLast = 0;
		} catch (...) {
			GoIdle("an error in the frame task (a C++ exception)"sv);
		}
	}

	class FrameTask final : public F4SE::ITaskDelegate
	{
	public:
		void Run() override { Poll(); }
	};

	FrameTask g_frameTask;

	// F4SE's task interface, version 2 (f4se 0.7.2, PluginAPI.h): alandtse's wrapper stops at
	// AddUITask, so the permanent task is reached through F4SE's own layout. The version number
	// can't tell this layout from 0.6's, which ended at AddUITask; the Script Extender's version,
	// checked at load, can.
	struct TaskInterfaceV2
	{
		std::uint32_t interfaceVersion;
		void (*AddTask)(void*);
		void (*AddUITask)(void*);
		void (*AddTaskPermanent)(void*);
	};

	// Called once: F4SE keeps every permanent task and runs each on every pass, so a second call
	// would run the task twice a pass (Hooks_Threads.cpp).
	[[nodiscard]] bool RegisterFrameTask() noexcept
	{
		const auto task = reinterpret_cast<const TaskInterfaceV2*>(F4SE::GetTaskInterface());
		if (!task || task->interfaceVersion < 2 || !task->AddTaskPermanent) {
			return false;
		}
		task->AddTaskPermanent(static_cast<F4SE::ITaskDelegate*>(std::addressof(g_frameTask)));
		return true;
	}

	// The data-ready work, once: the image's sections, the peek, the two slots, the material map,
	// and the frame task.
	void OnDataReady() noexcept
	{
		try {
			Write("game data ready: the peek reads the two candidates' bytes and writes nothing"sv);
			g_image = ViewImage();
			Write(std::format("image: code at offset 0x{:X}, 0x{:X} bytes; read-only data at offset 0x{:X}, 0x{:X} bytes; data at offset 0x{:X}, 0x{:X} bytes",
				g_image.text.offset(), g_image.text.size(), g_image.rdata.offset(), g_image.rdata.size(), g_image.data.offset(), g_image.data.size()));
			if (g_image.text.size() == 0 || g_image.rdata.size() == 0 || g_image.data.size() == 0) {
				GoIdle("a section of the game's image wasn't found, so no read can be bounded"sv);
				return;
			}

			const REL::Offset2ID database;
			Write(std::format("peek: the database holds {} entries", database.size()));
			if (!PeekTargets(database)) {
				return;
			}
			Write("peek done"sv);

			std::string playerProblem;
			std::string handlerProblem;
			const auto  playerSlot = ResolveSlot(database, kPlayerSlot, playerProblem);
			const auto  handlerSlot = ResolveSlot(database, kHandlerSlot, handlerProblem);
			if (!playerSlot) {
				GoIdle(playerProblem);
				return;
			}
			if (!handlerSlot) {
				GoIdle(handlerProblem);
				return;
			}

			std::uintptr_t handler = 0;
			if (ReadWord(*handlerSlot, handler) == ReadResult::kFault) {
				GoIdle(std::format("a read of TESDataHandler's singleton slot faulted: {}", FaultText()));
				return;
			}
			if (handler == 0) {
				GoIdle("TESDataHandler's singleton is empty at data ready"sv);
				return;
			}
			if (!BuildMaterialMap(handler)) {
				return;
			}

			g_playerSlot = *playerSlot;
			if (!RegisterFrameTask()) {
				GoIdle("the Script Extender's task interface has no permanent task"sv);
				return;
			}
			Write("frame task: registered once; this build hooks nothing and writes no global"sv);
		} catch (...) {
			GoIdle("an error at data ready (a C++ exception)"sv);
		}
	}

	// F4SE sends the data-ready flag itself as the message's data, every time the game sets it:
	// null when loading starts and not null when it has finished (f4se 0.7.2, Hooks_GameData.cpp,
	// GameDataReady_Hook). The work runs on the first "finished" alone (Proctor's 4.1).
	void OnDataReadyMessage(bool a_ready)
	{
		if (!a_ready) {
			if (g_dataDone.load(std::memory_order_acquire)) {
				g_dataPaused.store(true, std::memory_order_release);
				Write("game data: not ready again; the reading pauses until it is"sv);
			} else {
				Write("game data: loading has started; nothing is done until it has finished"sv);
			}
			return;
		}
		if (g_dataDone.exchange(true, std::memory_order_acq_rel)) {
			if (g_dataPaused.exchange(false, std::memory_order_acq_rel)) {
				Write("game data: ready again; the reading resumes, with the map it has"sv);
			}
			return;
		}
		OnDataReady();
	}

	void F4SEAPI OnMessage(F4SE::MessagingInterface::Message* a_message)
	{
		if (!a_message) {
			return;
		}
		try {
			const bool idle = g_idle.load(std::memory_order_acquire);
			switch (a_message->type) {
			case F4SE::MessagingInterface::kGameDataReady:
				if (!idle) {
					OnDataReadyMessage(a_message->data != nullptr);
				}
				break;
			case F4SE::MessagingInterface::kPreLoadGame:
				g_loading.store(true, std::memory_order_release);
				if (!idle) {
					Write("loading a save: the reading pauses until it has loaded"sv);
				}
				break;
			case F4SE::MessagingInterface::kPostLoadGame:
				// The load's result comes the same way as the data-ready flag (Hooks_SaveLoad.cpp,
				// LoadGame_Hook). The restart is counted before the pause ends, so the frame task
				// that sees the pause over sees the restart too.
				g_restarts.fetch_add(1, std::memory_order_acq_rel);
				g_loading.store(false, std::memory_order_release);
				if (idle) {
					Write("game loaded: the plugin is idle, so nothing is read"sv);
				} else if (a_message->data != nullptr) {
					Write("game loaded: the reading restarts"sv);
				} else {
					Write("a load failed: the reading restarts on whatever the game kept"sv);
				}
				break;
			case F4SE::MessagingInterface::kNewGame:
				g_restarts.fetch_add(1, std::memory_order_acq_rel);
				if (idle) {
					Write("new game: the plugin is idle, so nothing is read"sv);
				} else {
					Write("new game: the reading restarts"sv);
				}
				break;
			default:
				break;
			}
		} catch (...) {
			GoIdle("an error in the Script Extender's message handler (a C++ exception)"sv);
		}
	}
}

// Read by the Script Extender before any of the plugin's code runs.
F4SE_EXPORT constinit auto F4SEPlugin_Version = []() noexcept {
	F4SE::PluginVersionData data{};

	data.PluginName(Plugin::NAME);
	data.PluginVersion(Plugin::VERSION);
	data.AuthorName(Plugin::AUTHOR);
	data.UsesAddressLibrary(true);  // F4SE's 1.10.980 address bit: next-gen Address Library IDs
	data.UsesSigScanning(false);
	data.IsLayoutDependent(true);  // F4SE's 1.10.980 layout bit
	data.HasNoStructUse(false);
	data.CompatibleVersions({ F4SE::RUNTIME_1_10_984 });
	data.MinimumRequiredXSEVersion(kMinimumScriptExtender);

	return data;
}();

extern "C" DLLEXPORT bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* a_f4se)
{
	// No log, no plugin. F4SE unloads a plugin that refuses and says so in f4se.log ("reported as
	// incompatible during load"; f4se 0.7.2, PluginManager.cpp).
	if (!OpenLog()) {
		return false;
	}

	bool initialised = false;
	try {
		if (!a_f4se) {
			Write("refused: no load interface; nothing installed"sv);
			return false;
		}

		const auto runtime = a_f4se->RuntimeVersion();
		const auto scriptExtender = a_f4se->F4SEVersion();
		Write(std::format("{} {} loading: game runtime {}, Script Extender {}", Plugin::NAME, Plugin::VERSION.string(), runtime.string(), scriptExtender.string()));

		if (a_f4se->IsEditor()) {
			Write("refused: the Creation Kit; nothing installed"sv);
			return false;
		}
		if (!IsVerified(runtime)) {
			Write(std::format("refused: runtime {} isn't verified for this build; nothing installed", runtime.string()));
			return false;
		}
		if (scriptExtender < kMinimumScriptExtender) {
			Write(std::format("refused: Script Extender {} is older than {}, whose task interface this build needs; nothing installed", scriptExtender.string(), kMinimumScriptExtender.string()));
			return false;
		}

		// Only now does the library open the Address Library database. From here on the plugin
		// never refuses: F4SE would unload it, and it stays loaded, idle if need be, instead.
		F4SE::Init(a_f4se, false);
		initialised = true;

		const auto messaging = F4SE::GetMessagingInterface();
		if (!messaging || !messaging->RegisterListener(OnMessage)) {
			GoIdle("the Script Extender's messaging interface took no listener, so the peek and the ground reading can't come"sv);
			return true;
		}

		Write("ready: nothing installed in this build; the reading waits for the game's data"sv);
		return true;
	} catch (...) {
		if (!initialised) {
			Write("refused: an error at load (a C++ exception) before the library was set up; nothing installed"sv);
			return false;
		}
		GoIdle("an error at load (a C++ exception)"sv);
		return true;
	}
}

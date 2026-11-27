// Skin in the Game: Underfoot, stage A: the log only.
//
// What this build does (the hub's spec, revised by its entry 136): it declares itself to the
// Script Extender and checks that the game is a runtime it has been verified on. When the game's
// data is ready, it peeks at the two candidate functions' bytes, checks every ID it will resolve,
// and builds a map from each material's havok ID to the material form. Then, once a frame on the
// main thread, it reads the ground under the player from her character controller and logs each
// change. It hooks nothing, patches nothing, and writes nothing to the game or to any global.
//
// The three conditions it answers (adopted 26 November 2026): fail safe; the IDs checked against
// 1.10.984 first; read-only and minimal. Anything unexpected leaves it idle, with one log line.

#include "MaterialTable.h"
#include "Plugin.h"

#include "REL/Offset2ID.h"

namespace
{
	// The runtimes whose addresses have been checked against the player's own Address Library
	// database (the hub's entry 122, 27 November 2026). Any other runtime is refused before the
	// library opens the database or touches any address.
	constexpr REL::Version kVerifiedRuntimes[]{ F4SE::RUNTIME_1_10_984 };

	// The Script Extender build that runtime needs, declared as the minimum below.
	constexpr REL::Version kMinimumScriptExtender{ 0, 7, 2, 0 };

	struct NamedID
	{
		std::string_view name;
		std::uint64_t    id;
	};

	// The peek's two candidates (the hub's entries 122 and 128): their next-gen IDs come from
	// Footstep Material Fix's source. Stage A doesn't call or hook them; the bytes are kept for
	// the fallback.
	constexpr NamedID kPeekTargets[]{
		{ "BGSFootstepSet::GetFootstep"sv, 2203170 },
		{ "BGSMaterialType::GetByID"sv, 2203310 },
	};

	// Every ID this build resolves, through the library's headers: each must be in the database
	// exactly, or the plugin stays idle.
	constexpr NamedID kRequiredIDs[]{
		{ "PlayerCharacter's singleton"sv, 2690919 },
		{ "TESDataHandler's singleton"sv, 2688883 },
	};

	constexpr std::size_t kPeekBefore = 16;
	constexpr std::size_t kPeekAt = 32;
	constexpr int         kParentWalkLimit = 16;
	constexpr std::int32_t kGroupOther = 5;

	// The character-controller classes, by the decorated names in their RTTI.
	constexpr std::string_view kControllerClasses[]{
		".?AVbhkCharProxyController@@"sv,
		".?AVbhkCharRigidBodyController@@"sv,
	};
	constexpr std::string_view kPlayerClass = ".?AVPlayerCharacter@@"sv;

	struct MaterialInfo
	{
		std::uint32_t    formID{ 0 };
		std::string      name;
		std::int32_t     group{ kGroupOther };
		std::string_view editorID;
		std::uint32_t    tabledFormID{ 0 };  // the form the table matched: itself or a parent; 0 if none
	};

	// One frame's reading. Plain values only, so the read can sit inside a structured-exception
	// block.
	struct Sample
	{
		std::uintptr_t player{ 0 };
		std::uintptr_t controller{ 0 };
		std::uint32_t  material{ 0 };
		std::int32_t   layer{ 0 };
		std::int32_t   supportCount{ 0 };
		std::uint8_t   state{ 0 };
		float          waterHeight{ 0.0F };
		float          height{ 0.0F };
	};

	enum class ReadResult
	{
		kRead,
		kNoChain,
		kFault
	};

	// The state below is touched only on the main thread: by the frame task and by the Script
	// Extender's messages.
	std::unordered_map<std::uint32_t, MaterialInfo> g_materials;  // by havok material ID
	bool                                            g_idle{ false };
	bool                                            g_runningLogged{ false };
	std::uintptr_t                                  g_checkedController{ 0 };
	bool                                            g_haveLast{ false };
	std::uint32_t                                   g_lastMaterial{ 0 };
	std::int32_t                                    g_lastLayer{ 0 };
	bool                                            g_lastBelowWater{ false };
	std::uint64_t                                   g_framesOnLast{ 0 };
	std::chrono::steady_clock::time_point           g_minuteEnds{};
	std::uint64_t                                   g_minuteFrames{ 0 };
	std::uint64_t                                   g_minuteNoChain{ 0 };
	std::uint64_t                                   g_minuteOffGround{ 0 };
	std::uint64_t                                   g_minuteChanges{ 0 };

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
	// carries the tag [underfoot]. Fail safe: if the file can't be opened, the plugin logs into
	// nothing and carries on.
	void OpenLog() noexcept
	{
		try {
			if (auto path = DocumentsFolder()) {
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
				return;
			}
		} catch (...) {
		}

		try {
			spdlog::set_default_logger(std::make_shared<spdlog::logger>("underfoot"));
		} catch (...) {
		}
	}

	// Stops the plugin for the rest of the session, with one log line saying why.
	void GoIdle(std::string_view a_why) noexcept
	{
		if (!g_idle) {
			g_idle = true;
			spdlog::info("idle for the rest of the session: {}", a_why);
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

	// An ID's offset by an exact match. For an ID its database lacks, the library's own lookup
	// hands back the next ID's offset without a word (REL::IDDB::id2offset checks only for the
	// end on these runtimes), so every ID is found here first.
	[[nodiscard]] std::optional<std::uint64_t> FindExact(const REL::Offset2ID& a_database, std::uint64_t a_id)
	{
		const auto entry = std::ranges::find_if(a_database, [&](const auto& a_entry) { return a_entry.id == a_id; });
		if (entry == a_database.end()) {
			return std::nullopt;
		}
		return entry->offset;
	}

	// The peek: it reads, and never writes, the bytes around each candidate's address, keeping
	// every read inside the game's code section.
	void PeekTargets(const REL::Offset2ID& a_database)
	{
		const auto& game = REL::Module::get();
		const auto  code = game.segment(REL::Segment::text);
		spdlog::info("peek: the database holds {} entries; the code section starts at offset 0x{:X} and runs 0x{:X} bytes", a_database.size(), code.offset(), code.size());

		for (const auto& target : kPeekTargets) {
			const auto found = FindExact(a_database, target.id);
			if (!found) {
				spdlog::info("peek: {}, ID {}: not in the database; nothing read", target.name, target.id);
				continue;
			}

			const auto offset = static_cast<std::uintptr_t>(*found);
			const auto address = game.base() + offset;
			if (address < code.address() + kPeekBefore || address + kPeekAt > code.address() + code.size()) {
				spdlog::info("peek: {}, ID {}, offset 0x{:X}: outside the code section; nothing read", target.name, target.id, offset);
				continue;
			}

			std::array<std::uint8_t, kPeekBefore + kPeekAt> bytes{};
			std::memcpy(bytes.data(), reinterpret_cast<const void*>(address - kPeekBefore), bytes.size());
			spdlog::info("peek: {}, ID {}, offset 0x{:X}: the {} bytes before: {} | the {} bytes at: {}", target.name, target.id, offset, kPeekBefore, HexBytes(bytes.data(), kPeekBefore), kPeekAt, HexBytes(bytes.data() + kPeekBefore, kPeekAt));
		}
	}

	[[nodiscard]] bool CheckRequiredIDs(const REL::Offset2ID& a_database)
	{
		bool all = true;
		for (const auto& required : kRequiredIDs) {
			if (const auto found = FindExact(a_database, required.id)) {
				spdlog::info("id: {}, ID {}, is in the database at offset 0x{:X}", required.name, required.id, *found);
			} else {
				spdlog::info("id: {}, ID {}, is not in the database", required.name, required.id);
				all = false;
			}
		}
		return all;
	}

	// The material map: every material form, by its havok ID, with its group from the hub's table
	// (appendix A). A material the table lacks takes the group of its nearest parent that the table
	// has, within a fixed number of steps, or 5 if none.
	[[nodiscard]] bool BuildMaterialMap()
	{
		const auto handler = RE::TESDataHandler::GetSingleton();
		if (!handler) {
			spdlog::info("materials: no data handler");
			return false;
		}

		std::unordered_map<std::uint32_t, const MaterialTable::Entry*> table;
		for (const auto& entry : MaterialTable::kEntries) {
			const auto file = handler->LookupModByName(entry.file);
			if (!file || file->GetCompileIndex() == 0xFF) {
				continue;
			}
			const auto formID = (static_cast<std::uint32_t>(file->GetCompileIndex()) << 24) | entry.localID;
			table.emplace(formID, &entry);
		}

		std::size_t forms = 0;
		std::size_t byTable = 0;
		std::size_t byParent = 0;
		std::size_t byNeither = 0;
		std::size_t shared = 0;
		for (const auto material : handler->GetFormArray<RE::BGSMaterialType>()) {
			if (!material) {
				continue;
			}
			++forms;

			MaterialInfo info;
			info.formID = material->GetFormID();
			const auto name = material->materialName.c_str();
			info.name = name ? name : "";

			const RE::BGSMaterialType* step = material;
			for (int depth = 0; step && depth < kParentWalkLimit; ++depth, step = step->parentType) {
				if (const auto it = table.find(step->GetFormID()); it != table.end()) {
					info.group = it->second->group;
					info.editorID = it->second->editorID;
					info.tabledFormID = step->GetFormID();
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

			const auto materialID = material->materialID;
			const auto formID = info.formID;
			const auto [it, inserted] = g_materials.try_emplace(materialID, std::move(info));
			if (!inserted) {
				++shared;
				spdlog::info("materials: havok ID 0x{:08X} is shared by 0x{:08X} ({}) and 0x{:08X}; the first is kept", materialID, it->second.formID, it->second.name, formID);
			}
		}

		spdlog::info("materials: {} forms; the table resolved {} of its {} entries; {} took their group from the table, {} from a parent, {} from neither (group 5); the map holds {} havok IDs, {} shared",
			forms, table.size(), std::size(MaterialTable::kEntries), byTable, byParent, byNeither, g_materials.size(), shared);
		return !g_materials.empty();
	}

	[[nodiscard]] bool InSegment(const REL::Segment& a_segment, std::uintptr_t a_address, std::size_t a_length) noexcept
	{
		return a_segment.size() != 0 && a_address >= a_segment.address() && a_address + a_length <= a_segment.address() + a_segment.size();
	}

	// The game image's base and the two sections that hold RTTI, read outside any structured-
	// exception block.
	struct ImageView
	{
		std::uintptr_t base{ 0 };
		REL::Segment   rdata;
		REL::Segment   data;
	};

	[[nodiscard]] ImageView ViewImage()
	{
		const auto& game = REL::Module::get();
		return { game.base(), game.segment(REL::Segment::rdata), game.segment(REL::Segment::data) };
	}

	// Copies the decorated type name of a polymorphic object into a_name, read through its vtable
	// in Microsoft's x64 layout: the slot before the vtable's first entry points at the complete
	// object locator, which holds its own offset in the image and its type descriptor's, and the
	// descriptor holds the name. Every pointer on the way must lie in the game's own sections, and
	// a fault on the way returns false.
	[[nodiscard]] bool ReadTypeName(const ImageView& a_image, std::uintptr_t a_object, char* a_name, std::size_t a_size) noexcept
	{
		__try {
			const auto vtable = *reinterpret_cast<const std::uintptr_t*>(a_object);
			if (!InSegment(a_image.rdata, vtable - sizeof(std::uintptr_t), sizeof(std::uintptr_t))) {
				return false;
			}
			const auto locator = *reinterpret_cast<const std::uintptr_t*>(vtable - sizeof(std::uintptr_t));
			if (!InSegment(a_image.rdata, locator, 24)) {
				return false;
			}
			const auto signature = *reinterpret_cast<const std::uint32_t*>(locator);
			const auto descriptorOffset = *reinterpret_cast<const std::int32_t*>(locator + 12);
			const auto selfOffset = *reinterpret_cast<const std::int32_t*>(locator + 20);
			if (signature != 1 || a_image.base + static_cast<std::uintptr_t>(selfOffset) != locator) {
				return false;
			}
			const auto descriptor = a_image.base + static_cast<std::uintptr_t>(descriptorOffset);
			if (!InSegment(a_image.data, descriptor, 16 + a_size)) {
				return false;
			}
			const auto name = reinterpret_cast<const char*>(descriptor + 16);
			std::size_t i = 0;
			for (; i + 1 < a_size && name[i] != '\0'; ++i) {
				a_name[i] = name[i];
			}
			a_name[i] = '\0';
			return true;
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			return false;
		}
	}

	// One frame's reading, from the player down: her process, its middle-high data, her character
	// controller, and the controller's support fields. Every link is null-checked, and a fault on
	// the way returns kFault rather than crash.
	[[nodiscard]] ReadResult ReadSample(std::uintptr_t a_player, Sample& a_sample) noexcept
	{
		__try {
			const auto player = reinterpret_cast<const RE::PlayerCharacter*>(a_player);
			const auto process = player->currentProcess;
			if (!process) {
				return ReadResult::kNoChain;
			}
			const auto middle = process->middleHigh;
			if (!middle) {
				return ReadResult::kNoChain;
			}
			const auto controller = middle->charController.get();
			if (!controller) {
				return ReadResult::kNoChain;
			}

			a_sample.player = reinterpret_cast<std::uintptr_t>(player);
			a_sample.controller = reinterpret_cast<std::uintptr_t>(controller);
			a_sample.material = controller->supportMaterial;
			a_sample.layer = controller->supportLayer.underlying();
			a_sample.supportCount = controller->supportCount;
			a_sample.state = static_cast<std::uint8_t>(controller->surfaceInfo.supportedState.get());
			a_sample.waterHeight = controller->waterHeight;
			a_sample.height = player->data.location.z;
			return ReadResult::kRead;
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			return ReadResult::kFault;
		}
	}

	// Checks a new controller, and the player it hangs from, by their classes' RTTI names.
	[[nodiscard]] bool CheckClasses(const Sample& a_sample)
	{
		const auto image = ViewImage();

		char playerName[96]{};
		if (!ReadTypeName(image, a_sample.player, playerName, sizeof(playerName)) || std::string_view{ playerName } != kPlayerClass) {
			GoIdle(std::format("the player's class reads \"{}\", not {}", playerName, kPlayerClass));
			return false;
		}

		char controllerName[96]{};
		if (!ReadTypeName(image, a_sample.controller, controllerName, sizeof(controllerName)) ||
			std::ranges::find(kControllerClasses, std::string_view{ controllerName }) == std::end(kControllerClasses)) {
			GoIdle(std::format("her controller's class reads \"{}\", which isn't a character controller's", controllerName));
			return false;
		}

		spdlog::info("controller: checked, class {}, at 0x{:X}", controllerName, a_sample.controller);
		return true;
	}

	void LogMinute(std::chrono::steady_clock::time_point a_now)
	{
		if (g_minuteEnds.time_since_epoch().count() == 0) {
			g_minuteEnds = a_now + std::chrono::minutes(1);
			return;
		}
		if (a_now < g_minuteEnds) {
			return;
		}
		spdlog::info("minute: {} frames read, {} without the chain to her controller, {} off the ground, {} changes", g_minuteFrames, g_minuteNoChain, g_minuteOffGround, g_minuteChanges);
		g_minuteFrames = 0;
		g_minuteNoChain = 0;
		g_minuteOffGround = 0;
		g_minuteChanges = 0;
		g_minuteEnds = a_now + std::chrono::minutes(1);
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

		spdlog::info("ground: material 0x{:08X} -> {} | layer {} | support state {}, count {} | water height {:.2f}, her height {:.2f}, below water {} | {} frames on the one before",
			a_sample.material, mapped, a_sample.layer, a_sample.state, a_sample.supportCount, a_sample.waterHeight, a_sample.height, a_belowWater, g_haveLast ? g_framesOnLast : 0);
	}

	// Once a frame, on the main thread. The common path reads, compares and counts: it doesn't
	// allocate, lock or format. Formatting happens only on a change, a check or the minute's count.
	void Poll() noexcept
	{
		if (g_idle) {
			return;
		}
		try {
			if (!g_runningLogged) {
				g_runningLogged = true;
				spdlog::info("frame task: running");
			}

			LogMinute(std::chrono::steady_clock::now());
			++g_minuteFrames;

			const auto player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				++g_minuteNoChain;
				return;
			}

			Sample sample;
			switch (ReadSample(reinterpret_cast<std::uintptr_t>(player), sample)) {
			case ReadResult::kFault:
				GoIdle("a read along the chain to her controller faulted");
				return;
			case ReadResult::kNoChain:
				++g_minuteNoChain;
				return;
			case ReadResult::kRead:
				break;
			}

			if (sample.controller != g_checkedController) {
				if (!CheckClasses(sample)) {
					return;
				}
				g_checkedController = sample.controller;
			}

			if (sample.state != static_cast<std::uint8_t>(RE::hknpCharacterSurfaceInfo::SupportedState::kSupported)) {
				++g_minuteOffGround;
				return;
			}

			const bool belowWater = sample.waterHeight > sample.height;
			if (g_haveLast && sample.material == g_lastMaterial && sample.layer == g_lastLayer && belowWater == g_lastBelowWater) {
				++g_framesOnLast;
				return;
			}

			LogChange(sample, belowWater);
			++g_minuteChanges;
			g_haveLast = true;
			g_lastMaterial = sample.material;
			g_lastLayer = sample.layer;
			g_lastBelowWater = belowWater;
			g_framesOnLast = 0;
		} catch (...) {
			GoIdle("an error in the frame task");
		}
	}

	class FrameTask final : public F4SE::ITaskDelegate
	{
	public:
		void Run() override { Poll(); }
	};

	FrameTask g_frameTask;

	// F4SE's task interface, version 2 (f4se 0.7.2, PluginAPI.h): alandtse's wrapper stops at
	// AddUITask, so the permanent task is reached through F4SE's own layout.
	struct TaskInterfaceV2
	{
		std::uint32_t interfaceVersion;
		void (*AddTask)(void*);
		void (*AddUITask)(void*);
		void (*AddTaskPermanent)(void*);
	};

	[[nodiscard]] bool RegisterFrameTask() noexcept
	{
		const auto task = reinterpret_cast<const TaskInterfaceV2*>(F4SE::GetTaskInterface());
		if (!task || task->interfaceVersion < 2 || !task->AddTaskPermanent) {
			return false;
		}
		task->AddTaskPermanent(static_cast<F4SE::ITaskDelegate*>(std::addressof(g_frameTask)));
		return true;
	}

	void OnDataReady() noexcept
	{
		try {
			spdlog::info("game data ready; the peek reads the two candidates' bytes and writes nothing");
			const REL::Offset2ID database;
			PeekTargets(database);
			spdlog::info("peek done");

			if (!CheckRequiredIDs(database)) {
				GoIdle("an ID this build resolves isn't in the database");
				return;
			}
			if (!BuildMaterialMap()) {
				GoIdle("the material map is empty");
				return;
			}
			if (!RegisterFrameTask()) {
				GoIdle("the Script Extender's task interface has no permanent task (version 2)");
				return;
			}
			spdlog::info("frame task: registered; this build hooks nothing and writes no global");
		} catch (...) {
			GoIdle("an error at data ready");
		}
	}

	void F4SEAPI OnMessage(F4SE::MessagingInterface::Message* a_message)
	{
		if (!a_message) {
			return;
		}
		switch (a_message->type) {
		case F4SE::MessagingInterface::kGameDataReady:
			OnDataReady();
			break;
		case F4SE::MessagingInterface::kPostLoadGame:
		case F4SE::MessagingInterface::kNewGame:
			g_haveLast = false;
			g_checkedController = 0;
			spdlog::info("{}: the reading restarts", a_message->type == F4SE::MessagingInterface::kNewGame ? "new game" : "game loaded");
			break;
		default:
			break;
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
	OpenLog();

	if (!a_f4se) {
		spdlog::info("refused: no load interface; nothing installed");
		return false;
	}

	const auto runtime = a_f4se->RuntimeVersion();
	spdlog::info("{} {} loading: game runtime {}, Script Extender {}", Plugin::NAME, Plugin::VERSION.string(), runtime.string(), a_f4se->F4SEVersion().string());

	if (a_f4se->IsEditor()) {
		spdlog::info("refused: the Creation Kit; nothing installed");
		return false;
	}

	if (!IsVerified(runtime)) {
		spdlog::info("refused: runtime {} isn't verified for this build; nothing installed", runtime.string());
		return false;
	}

	// Only now does the library open the Address Library database.
	F4SE::Init(a_f4se, false);

	if (const auto messaging = F4SE::GetMessagingInterface(); !messaging || !messaging->RegisterListener(OnMessage)) {
		spdlog::info("no message listener; the peek and the ground reading won't come");
	}

	spdlog::info("ready: nothing installed in this build");
	return true;
}

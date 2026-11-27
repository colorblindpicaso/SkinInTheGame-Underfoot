// Skin in the Game: Underfoot, the skeleton, with the peek.
//
// What this build does: it declares itself to the Script Extender, checks that the game is a
// runtime it has been verified on, and opens its log. When the game's data is ready, it reads
// the bytes at the two candidate addresses and logs them: the peek (the hub's entry 130). It
// installs nothing, patches nothing and writes nothing to the game. The footstep hooks come with
// the spec's stage A.
//
// The three conditions it answers (adopted 26 November 2026): fail safe; the IDs checked
// against 1.10.984 first; read-only and minimal.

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

	// The two candidate functions (the hub's entries 122 and 128): their next-gen IDs come from
	// Footstep Material Fix's source, and his database holds both, at that file's own offsets.
	struct PeekTarget
	{
		std::string_view name;
		std::uint64_t    id;
	};

	constexpr PeekTarget kPeekTargets[]{
		{ "BGSFootstepSet::GetFootstep"sv, 2203170 },
		{ "BGSMaterialType::GetByID"sv, 2203310 },
	};

	constexpr std::size_t kPeekBefore = 16;
	constexpr std::size_t kPeekAt = 32;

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

	// Opens Documents\My Games\Fallout4\F4SE\<plugin name>.log, fresh at each launch. Fail safe:
	// if the file can't be opened, the plugin logs into nothing and carries on.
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
				log->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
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

	// The peek: it reads, and never writes, the bytes around each candidate's address. For an ID
	// its database lacks, the library's own lookup hands back the next ID's offset without a word
	// (REL::IDDB::id2offset checks only for the end on these runtimes), so each ID is found here
	// by an exact match first, and each read is kept inside the game's code section.
	void PeekTargets() noexcept
	{
		try {
			const REL::Offset2ID database;
			const auto&          game = REL::Module::get();
			const auto           code = game.segment(REL::Segment::text);
			spdlog::info("peek: the database holds {} entries; the code section starts at offset 0x{:X} and runs 0x{:X} bytes", database.size(), code.offset(), code.size());

			for (const auto& target : kPeekTargets) {
				const auto entry = std::ranges::find_if(database, [&](const auto& a_entry) { return a_entry.id == target.id; });
				if (entry == database.end()) {
					spdlog::info("peek: {}, ID {}: not in the database; nothing read", target.name, target.id);
					continue;
				}

				const auto offset = static_cast<std::uintptr_t>(entry->offset);
				const auto address = game.base() + offset;
				if (address < code.address() + kPeekBefore || address + kPeekAt > code.address() + code.size()) {
					spdlog::info("peek: {}, ID {}, offset 0x{:X}: outside the code section; nothing read", target.name, target.id, offset);
					continue;
				}

				std::array<std::uint8_t, kPeekBefore + kPeekAt> bytes{};
				std::memcpy(bytes.data(), reinterpret_cast<const void*>(address - kPeekBefore), bytes.size());
				spdlog::info("peek: {}, ID {}, offset 0x{:X}: the {} bytes before: {} | the {} bytes at: {}", target.name, target.id, offset, kPeekBefore, HexBytes(bytes.data(), kPeekBefore), kPeekAt, HexBytes(bytes.data() + kPeekBefore, kPeekAt));
			}
		} catch (...) {
			spdlog::info("peek: stopped by an error; nothing written");
		}
	}

	void F4SEAPI OnMessage(F4SE::MessagingInterface::Message* a_message)
	{
		if (a_message && a_message->type == F4SE::MessagingInterface::kGameDataReady) {
			spdlog::info("game data ready; the peek reads the two candidates' bytes and writes nothing");
			PeekTargets();
			spdlog::info("peek done; nothing installed in this build");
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
		spdlog::info("no message listener; the peek and the data-ready line won't come");
	}

	spdlog::info("ready: nothing installed in this build");
	return true;
}

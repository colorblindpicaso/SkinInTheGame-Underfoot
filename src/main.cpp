// Skin in the Game: Underfoot, stage A: the log only, with the lift test (0.3.3, folded in 0.3.4
// and 0.3.5), lift test 2a's reads (0.3.6; 0.3.7 walks her 3D deeper, to reach her toes), and
// lift test 2's narrower shifts (0.3.8).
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
// 0.3.3 adds the lift test (the hub's 393 and 394, 17 December 2026), driven from the console by
// three globals in DM Test Slot. While they're 0 or not loaded, it reads only them and writes
// nothing, and the build is 0.3.2. Armed, it writes to the game in two ways only, both to her own
// 3D: a node's local height (mode 1), or the world translations below a node (mode 2). It still
// hooks nothing, calls nothing in the game, and writes no global. Its section is above the frame
// task.
//
// 0.3.4 folds the Proctor's review of 0.3.3 (18 December 2026) by the hub's 397 and 398: the eight
// items of 397, each marked in the lift's section by the Proctor's number (F-1 to F-8, F-10, S-1).
// 0.3.5 folds six items of its second review by the hub's 406 and 409: F-12, F-13, F-14, F-16(d),
// F-17 and F-20, each marked the same way.
//
// 0.3.6 is lift test 2a's read-only build (the hub's 424, 425 and 427, 21 December 2026), after
// lift test 1's answer: no hook-free lift held through her nodes. It adds three reads and no
// write. One is her controller's center offset, the member the library names "center", with
// her scale, her actor height and the capsule's radius and height beside it: read on every pass,
// and logged after each controller check, in the minute's line, and in the lift test's second's
// line while it's armed. Another is the flattened bone tree's own entries for Root and COM, read
// on each pass of the lift test's watch once the tree's layout has been checked against the
// nodes the walk found. The third, by the hub's 427, is her foot and toe bones' lowest heights
// above her position, each second of the watch. It still hooks nothing and calls nothing in the
// game; its only writes are 0.3.5's two, unchanged.
//
// 0.3.8 (22 December 2026) follows the control run (Glenn's 2): the world shift of Root by -10
// makes the game hold her 10 units higher. That shift moves all 239 objects below Root, so while
// the world is frozen (the console, the frozen camera) it shows, and hides the lift. Two new modes
// shift less, to find out what the game reads: mode 3 the chosen node alone, and mode 4 the node
// and everything below it but COM's branch, which is her drawn body. Both write what mode 2
// writes, a world translation in her own 3D, to fewer objects, with its checks, its records and
// its undo. The second's line also gives the lowest and highest her position stood that second,
// her camera's state and her movement bits, so that a log says by itself whether she was in first
// person or sprinting. Those are plain reads, and it still hooks nothing and calls nothing in the
// game.
//
// The three conditions it answers (adopted 26 November 2026): fail safe; the IDs checked against
// 1.10.984 first; read-only and minimal. The lift test departs from the third only while it's
// armed, and only for her own 3D. Anything unexpected leaves it idle, with one log line that names
// the check that failed; a 3D the lift test can't make sense of turns the test off instead, with
// its own line, and the ground's reading goes on.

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
	// 0.3.8: PlayerCamera's singleton (TESCamera.h line 195, a slot holding the pointer), for the
	// lift test's log alone: if it can't be resolved or read, the log says the camera isn't read,
	// and nothing goes idle.
	constexpr NamedID kCameraSlot{ "PlayerCamera's singleton"sv, 2688801 };
	constexpr char    kCameraClass[] = ".?AVPlayerCamera@@";
	constexpr std::array<std::string_view, 13> kCameraStates{ "first person"sv, "auto vanity"sv, "VATS"sv, "free"sv, "iron sights"sv, "a transition"sv, "tween"sv, "animated"sv, "third person"sv, "furniture"sv, "mount"sv, "bleedout"sv, "dialogue"sv };  // the library's CameraState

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
	constexpr std::uint32_t kLiftReserve = 60;  // F-20: kept for the lift test's line while it's armed
	constexpr std::uint64_t kLinesPerSession = 10000;

	// The lift test's three globals, by their editor IDs, and its limits: a height past kLiftLimit
	// is refused as a slip; a walk of her 3D reaches kTreeObjectLimit objects at most, and
	// kTreeDepthLimit levels below its root (the world shift, kShiftDepthLimit below its node); the
	// tree's lines show kDumpDepth levels, kDumpLineLimit lines a walk, kMaxDumps walks a session.
	constexpr std::string_view kLiftNodeGlobal = "DMT_Lift1_Node"sv;
	constexpr std::string_view kLiftHeightGlobal = "DMT_Lift1_Height"sv;
	constexpr std::string_view kLiftModeGlobal = "DMT_Lift1_Mode"sv;
	constexpr std::uint32_t    kGlobalLimit = 262144;     // more globals than this: a misread
	constexpr std::size_t      kEditorIDLength = 64;      // a global's editor ID, with its end
	constexpr std::size_t      kClassNameLength = 96;     // a class's decorated name, with its end
	constexpr std::uint32_t    kBaseLimit = 64;           // a class's bases in its type record
	constexpr float            kLiftLimit = 20.0F;        // units, either way
	constexpr std::size_t      kTreeObjectLimit = 1024;
	constexpr std::uint32_t    kTreeDepthLimit = 32;      // 0.3.7: 8 stopped short of her toes
	constexpr std::uint32_t    kShiftDepthLimit = 32;
	constexpr std::uint32_t    kChildLimit = 1024;        // a node's child slots: more is a misread
	constexpr std::uint32_t    kDumpDepth = 4;
	constexpr std::size_t      kDumpLineLimit = 160;
	constexpr std::uint32_t    kMaxDumps = 4;
	constexpr float            kWorldTolerance = 0.02F;   // units: the world "carried" the lift
	constexpr char             kNodeClass[] = ".?AVNiNode@@";
	constexpr char             kObjectClass[] = ".?AVNiAVObject@@";
	// F-6: a base taken again is refused if it climbs by the lift (within kClimbShare of it) for
	// kClimbPasses passes running, or wanders more than kBaseWander units from the first one seen.
	constexpr float            kBaseWander = 100.0F;
	constexpr float            kClimbShare = 0.25F;
	constexpr std::uint32_t    kClimbPasses = 3;

	// 0.3.6: the flattened bone tree's own layout, read by hand. The library at 15f504e doesn't
	// describe the class, and a GPL-3.0 fork of it does, so these offsets are facts to be checked
	// against the game, and no code is taken from that fork. The tree's members follow an NiNode's
	// 0x140 bytes (the library's NiNode.h, its size without the virtual-reality runtime). Each
	// entry is 0xA0 bytes: two NiTransforms, the local and the world, then its parent's index,
	// the bone's node and its name. TreeCheck trusts none of it until the entries' nodes and names
	// match the nodes the walk found.
	constexpr char          kTreeClass[] = ".?AVBSFlattenedBoneTree@@";
	constexpr std::size_t   kTreeCountOffset = 0x140;     // std::int32_t: the bones
	constexpr std::size_t   kTreeExpandedOffset = 0x144;  // std::int32_t: logged, not used
	constexpr std::size_t   kTreeBonesOffset = 0x148;     // the entries' array
	constexpr std::size_t   kBoneSize = 0xA0;
	constexpr std::size_t   kBoneLocalOffset = 0x00;   // an NiTransform
	constexpr std::size_t   kBoneWorldOffset = 0x40;   // an NiTransform
	constexpr std::size_t   kBoneParentOffset = 0x80;  // std::int16_t
	constexpr std::size_t   kBoneNodeOffset = 0x88;    // an NiPointer to the bone's node
	constexpr std::size_t   kBoneNameOffset = 0x90;    // a BSFixedString
	constexpr std::int32_t  kTreeBoneLimit = 1024;     // more bones than this: a misread
	constexpr std::int32_t  kTreeListed = 8;           // entries listed in the check's line
	constexpr std::uint32_t kTreeLineLimit = 16;       // the check's lines a session

	// 0.3.6, by the hub's 427 (Michelangelo's 716, part b): her foot and toe bones, by the
	// skeleton's names, found by the same walk as the candidates. While the lift test is armed,
	// the second's line gives each one's lowest height above her position. If a name isn't found,
	// the find's line lists the walk's names with "foot" or "toe" in them, so the next build can
	// use the right ones.
	constexpr std::array<std::string_view, 4> kFootNames{ "LLeg_Foot"sv, "RLeg_Foot"sv, "LLeg_Toe1"sv, "RLeg_Toe1"sv };
	constexpr std::size_t                     kFootHintLimit = 12;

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
		kHierarchy,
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
	std::atomic<std::uint32_t> g_dataReadies{ 0 };     // times the game's data was ready again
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
		bool                                  ceilingLogged{ false };
		bool                                  liftArmed{ false };  // F-20: set by the lift test
	};
	Reading g_reading;

	// 0.3.6: her controller's center offset and four of its neighbours, read through the library's
	// members (RE/Bethesda/bhkCharacterController.h at 15f504e: center at 0x31C, beside
	// waterHeight at 0x320, which ReadSupport reads; scale at 0x340, actorHeight at 0x348, radius
	// at 0x370, height at 0x374). Plain values only.
	struct CenterRaw
	{
		float center{ 0.0F };
		float scale{ 0.0F };
		float actorHeight{ 0.0F };
		float radius{ 0.0F };
		float height{ 0.0F };
	};

	// What a stretch of passes saw of the center offset: its lowest and highest finite values,
	// the passes that found it changed from the pass before, and any that read it not finite.
	struct CenterSpan
	{
		bool          have{ false };
		float         low{ 0.0F };
		float         high{ 0.0F };
		std::uint64_t changes{ 0 };
		std::uint64_t notFinite{ 0 };
	};

	// The frame task's own: touched by the task alone.
	struct CenterWatch
	{
		bool          have{ false };    // a value read since the controller was last checked
		bool          logDue{ false };  // a line with the first values after each check
		std::uint32_t lastBits{ 0 };
		CenterRaw     last;
		CenterSpan    second;  // the lift test's second, while it's armed
		CenterSpan    minute;
	};
	CenterWatch g_center;

	[[nodiscard]] std::string SpanText(const CenterSpan& a_span)
	{
		const auto notFinite = a_span.notFinite != 0 ? std::format(", {} passes not finite", a_span.notFinite) : std::string{};
		if (!a_span.have) {
			return a_span.notFinite != 0 ? std::format("no finite value{}", notFinite) : std::string{ "not read" };
		}
		return std::format("{:.4f} to {:.4f}, {} changes{}", a_span.low, a_span.high, a_span.changes, notFinite);
	}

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

	// The lift test reads a node's child slots one pointer apiece: an NiPointer holds its pointer
	// and nothing else (the library at 15f504e, RE/NetImmerse/NiSmartPointer.h). It reads a
	// global's value and an object's transforms through the library's members.
	static_assert(sizeof(RE::NiPointer<RE::NiAVObject>) == sizeof(std::uintptr_t));
	// 0.3.6: a tree's entry holds two of the library's NiTransforms, and its members follow an
	// NiNode's; if the library's layout ever changes, these stop the build.
	static_assert(sizeof(RE::NiTransform) == kBoneWorldOffset - kBoneLocalOffset);
	static_assert(kBoneParentOffset == kBoneWorldOffset + sizeof(RE::NiTransform));
	static_assert(sizeof(RE::NiNode) == kTreeCountOffset);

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

	// 0.3.6: her controller's center offset and its four neighbours. Read only after the
	// controller's class has passed its check, as the support fields are.
	[[nodiscard]] ReadResult ReadCenter(std::uintptr_t a_controller, CenterRaw& a_raw) noexcept
	{
		__try {
			const auto controller = reinterpret_cast<const RE::bhkCharacterController*>(a_controller);
			a_raw.center = controller->center;
			a_raw.scale = controller->scale;
			a_raw.actorHeight = controller->actorHeight;
			a_raw.radius = controller->radius;
			a_raw.height = controller->height;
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
		case TypeRead::kHierarchy:
			return "its list of bases isn't inside the game's read-only data, or is empty or too long"sv;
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
	// counted, and not written, until the next minute's line. F-20: while the lift test is armed,
	// its second's line (a_lift) keeps kLiftReserve of the minute's lines that the ground's lines
	// can't spend, so the line the lift's verdict is read from can't be crowded out.
	[[nodiscard]] bool MinuteAllows(bool a_lift = false)
	{
		auto&      r = g_reading;
		const auto ceiling = a_lift || !r.liftArmed ? kLinesPerMinute : kLinesPerMinute - kLiftReserve;
		if (r.minuteLines < ceiling) {
			++r.minuteLines;
			return true;
		}
		if (!r.ceilingLogged) {
			r.ceilingLogged = true;
			Write(std::format("log: {} lines this minute, its ceiling{}: the rest of this minute's lines are counted, not written", ceiling, ceiling < kLinesPerMinute ? " for the ground's lines while the lift test is armed" : ""));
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
		Write(std::format("minute: {:.1f} seconds, {} passes: {} paused for a load or for game data, {} without the chain to her controller, {} off the ground, {} changes, {} lines not written | her controller's center offset: {}",
			seconds.count(), r.passes, r.paused, r.noChain, r.offGround, r.changes, r.unwritten, SpanText(g_center.minute)));
		g_center.minute = CenterSpan{};  // 0.3.6
		r.minuteStarts = a_now;
		r.passes = 0;
		r.paused = 0;
		r.noChain = 0;
		r.offGround = 0;
		r.changes = 0;
		r.unwritten = 0;
		r.minuteLines = 0;
		r.ceilingLogged = false;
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

	// --- The lift test (0.3.3): the hub's 393 and 394, 17 December 2026.
	//
	// A yes-or-no test, run from the console: can this plugin raise her body by a sole's height,
	// with no hook, from its pass of the task queue? Three globals in DM Test Slot drive it, found
	// by their editor IDs at data ready. While the three aren't loaded, the test does nothing;
	// while DMT_Lift1_Node is 0, it reads the three globals on each pass and nothing else, and
	// writes nothing, so the plugin is the 0.3.2 build with three reads a pass. Set to 1, 2 or 3,
	// it walks her third-person 3D (its top four levels logged once a 3D), finds three candidate
	// nodes, "Root", "COM" and the 3D's own root, and watches them on every pass. With a height, it
	// lifts the chosen node by one of two means (DMT_Lift1_Mode): 1 writes the node's local height,
	// and writes it again on any pass that finds it rewritten; 2 leaves the local height alone and
	// shifts the world translations of the node and everything below it, on every pass that finds
	// them set again. Either way it logs once a second what held and what was undone.
	// The only writes this build makes to the game are those two, to her own 3D, and only while
	// the globals say so. It calls nothing in the game and writes no global.
	//
	// 0.3.4, the Proctor's findings as the hub's 397 folds them: F-1, the class before any write;
	// F-2, the filled slots counted against size(); F-8, no write on a pass that walks, and the
	// path walked again just before each write; F-3 and F-4, any lift taken off when the test or
	// the plugin stops, the second's line under the minute's ceiling, a forgotten lift looked for
	// again armed or not, mode 2's records kept; F-5, the globals found again when the game's data
	// is ready again; F-6, a wandering base refused; F-10, a fault in the test turns off the test
	// alone; S-1, a load holds the test disarmed until a kit sets a global. F-7: no change (see
	// the carry check in PollLift).
	//
	// 0.3.5, six items of the second review (the hub's 406): F-12, every value checked finite and
	// in range before it's written; F-13, no take-off while a load or a data reload is under way,
	// and the player's class checked first on the idle path; F-14, a fault told from a count
	// mismatch by what ReadFilled returns; F-16(d), the lift marked off only once its undo has
	// worked; F-17, a refused mode takes the lift off; F-20, the second's line keeps a reserve.
	//
	// 0.3.6, lift test 2a's read-only part (the hub's 424, 425 and 427): while the test is armed,
	// the watch also reads the flattened tree's own entries for Root and COM (TreeCheck and
	// TreeWatch) and her foot and toe bones' heights, and the second's line carries her
	// controller's center offset, which the ground's pass reads (WatchCenter). None of it writes
	// anything.

	enum class LiftChoice : std::uint32_t
	{
		kOff = 0,
		kRoot = 1,
		kCom = 2,
		kScene = 3
	};

	// One object of her 3D, read into plain values: its vtable, its name's pool entry and text,
	// and its local translation.
	struct ObjectRaw
	{
		std::uintptr_t vtable{ 0 };
		std::uintptr_t nameEntry{ 0 };
		char           name[kNameLength]{};
		float          x{ 0.0F };
		float          y{ 0.0F };
		float          z{ 0.0F };
	};

	// A class, read from its type record: its decorated name, and whether NiAVObject and NiNode
	// are among its bases (the record's list of bases names the class itself first).
	struct ClassRaw
	{
		char          name[kClassNameLength]{};
		bool          isObject{ false };
		bool          isNode{ false };
		std::uint32_t bases{ 0 };
	};

	// A node at a pass: its local translation, its world translation, and its parent's world
	// rotation, height and scale, which give the height its local translation puts it above its
	// parent. Plain values only.
	struct NodeRaw
	{
		float localX{ 0.0F };
		float localY{ 0.0F };
		float localZ{ 0.0F };
		float worldX{ 0.0F };
		float worldY{ 0.0F };
		float worldZ{ 0.0F };
		bool  hasParent{ false };
		float parentRow2[3]{};    // the third row of the parent's world rotation
		float parentColumn2[3]{}; // its third column
		float parentWorldZ{ 0.0F };
		float parentScale{ 1.0F };
	};

	// 0.3.6: one entry of the flattened tree, read into plain values: its node, its parent's
	// index, its name, and its local and world translations.
	struct BoneRaw
	{
		std::uintptr_t node{ 0 };
		std::int16_t   parent{ 0 };
		char           name[kNameLength]{};
		float          local[3]{};
		float          world[3]{};
	};

	// One candidate node, found by name in her 3D: the slots that lead to it from the 3D's root,
	// each hop's pointer, and its vtable and name's pool entry, all checked again on each pass
	// before anything is read through it. Plus what the watch counts.
	struct LiftPath
	{
		bool                                        found{ false };
		std::uint32_t                               depth{ 0 };  // 0: the 3D's root itself
		std::array<std::uint32_t, kTreeDepthLimit>  slots{};
		std::array<std::uintptr_t, kTreeDepthLimit> hops{};  // hops[depth - 1] is the node
		std::uintptr_t                              node{ 0 };
		std::uintptr_t                              vtable{ 0 };
		std::uintptr_t                              nameEntry{ 0 };
		std::uint32_t                               number{ 0 };  // its number in the tree's lines
		bool                                        haveLast{ false };
		std::uint32_t                               lastBits{ 0 };
		float                                       lastZ{ 0.0F };
		std::uint32_t                               changes{ 0 };  // this second's
	};

	// One entry of a walk of her 3D, breadth first, so the shallowest match of a name wins.
	struct WalkEntry
	{
		std::uintptr_t object{ 0 };
		std::uint32_t  parent{ 0 };  // its parent's entry; the root's is itself
		std::uint32_t  slot{ 0 };
		std::uint32_t  depth{ 0 };
		std::uint32_t  slotCount{ 0 };
		bool           isNode{ false };
		ObjectRaw      raw;
		std::string    className;
	};

	[[nodiscard]] WalkEntry MakeEntry(std::uintptr_t a_object, std::uint32_t a_parent, std::uint32_t a_slot, std::uint32_t a_depth)
	{
		WalkEntry entry;
		entry.object = a_object;
		entry.parent = a_parent;
		entry.slot = a_slot;
		entry.depth = a_depth;
		return entry;
	}

	// One object the world shift moved, with the bits of the world translation it left there.
	struct ShiftRecord
	{
		std::uintptr_t                object{ 0 };
		std::array<std::uint32_t, 3>  bits{};
	};

	// One object waiting in the world shift's walk, with the slot it was found in (0 for the node
	// the walk starts at), read again just before a write (F-8).
	struct ShiftEntry
	{
		std::uintptr_t object{ 0 };
		std::uintptr_t slot{ 0 };
		std::uint32_t  depth{ 0 };
	};

	// What a class read gave, kept by vtable for the session: a vtable is the class's.
	struct ClassInfo
	{
		std::string name;
		bool        isObject{ false };
		bool        isNode{ false };
		TypeRead    read{ TypeRead::kRead };
	};

	// Set at data ready, before the frame task is registered (as g_materials is), and only read
	// after it: the three globals, or nothing.
	std::array<std::uintptr_t, 3> g_liftGlobals{};  // node, height, mode
	bool                          g_liftReady{ false };
	std::uintptr_t                g_handlerSlot{ 0 };  // F-5: for finding the globals again

	// The lift test's own state: touched by the frame task alone.
	struct Lift
	{
		bool          off{ false };  // a check failed: the test is off for the session
		bool          undoDue{ false };        // F-10: and any lift comes off on the next pass
		bool          stopping{ false };       // inside that undo: a further failure only logs
		bool          stopFailed{ false };
		bool          stoppedAtIdle{ false };  // F-3: the undo when the plugin went idle, once
		bool          forceLines{ false };     // F-3: that undo's lines pass the session's ceiling
		std::uint32_t restartsSeen{ 0 };
		std::uint32_t readiesSeen{ 0 };        // F-5
		bool          armed{ false };
		LiftChoice    choice{ LiftChoice::kOff };
		float         height{ 0.0F };
		std::uint32_t mode{ 1 };
		float         refusedNode{ 0.0F };
		float         refusedHeight{ 0.0F };
		float         refusedMode{ 0.0F };

		// S-1: after a load, disarmed until a kit sets a global
		bool                         held{ false };
		bool                         heldCaptured{ false };
		std::array<std::uint32_t, 3> heldBits{};
		// F-6: a base refused, disarmed until a kit sets a global
		bool                         refusedBase{ false };
		std::array<std::uint32_t, 3> refusedBits{};
		std::uint32_t                climbs{ 0 };

		std::uintptr_t root{ 0 };
		bool           rootChecked{ false };
		std::uint32_t  dumps{ 0 };
		bool           dumpDue{ true };
		bool           findDue{ true };
		std::string    lastFound;  // the last find's line, so a walk repeated each second while a
		                           // candidate is missing logs only a change
		std::chrono::steady_clock::time_point lastFind{};
		std::array<LiftPath, 3> paths{};  // Root, COM, the 3D's root
		// 0.3.6, by the hub's 427: her foot and toe bones (kFootNames), found by the walk
		std::array<LiftPath, 4> feet{};
		std::string             lastFeet;  // the last find's line for them, written on a change
		std::array<float, 4>    footNow{};
		std::array<float, 4>    footLow{};      // this second's lowest, above her position
		std::array<bool, 4>     footHave{};     // this second's
		std::uint64_t           footLost{ 0 };  // this second's passes that lost a foot's path

		// the lift as applied: by the local write (mode 1) or a world shift (modes 2 to 4)
		bool          applied{ false };
		LiftChoice    appliedChoice{ LiftChoice::kOff };
		std::uint32_t appliedMode{ 1 };
		std::uintptr_t appliedNode{ 0 };  // the node lifted: its address, vtable and name's entry
		std::uintptr_t appliedVtable{ 0 };
		std::uintptr_t appliedNameEntry{ 0 };
		float         base{ 0.0F };
		float         firstBase{ 0.0F };  // F-6
		float         written{ 0.0F };
		std::uint32_t writtenBits{ 0 };
		float         appliedHeight{ 0.0F };
		std::array<float, 3>     shift{};  // the world shift last applied
		bool                     shiftCut{ false };  // the last shift stopped at kTreeObjectLimit
		std::vector<ShiftRecord> shifted;  // kept when a mode 2 lift is forgotten (F-4)
		std::vector<ShiftRecord> shiftedNow;
		std::vector<ShiftEntry>  stack;  // the shift's walk
		std::vector<std::pair<std::uint32_t, std::uintptr_t>> filledSlots;  // F-2: slot, object

		// a lift forgotten without its undo, kept to be taken up again (ResumeStale)
		bool           staleValid{ false };
		std::uint32_t  staleMode{ 1 };
		std::uintptr_t staleNode{ 0 };
		std::uintptr_t staleVtable{ 0 };
		std::uintptr_t staleNameEntry{ 0 };
		float          staleBase{ 0.0F };
		float          staleFirstBase{ 0.0F };
		float          staleHeight{ 0.0F };
		std::uint32_t  staleBits{ 0 };

		std::unordered_map<std::uintptr_t, ClassInfo> classes;  // by vtable
		std::vector<WalkEntry>                         walk;

		// this second's counts
		bool                                  secondStarted{ false };
		std::chrono::steady_clock::time_point secondStarts{};
		std::uint64_t passes{ 0 };
		std::uint64_t noScene{ 0 };
		std::uint64_t writes{ 0 };
		std::uint64_t overwritten{ 0 };
		std::uint64_t carried{ 0 };
		std::uint64_t checkedCarry{ 0 };
		std::uint64_t shifts{ 0 };
		std::uint64_t standing{ 0 };
		std::uint64_t skipped{ 0 };        // F-1: objects not of a scene class, left alone
		std::uint64_t moved{ 0 };          // F-8: objects gone from their slot before the write
		std::uint64_t arraysSkipped{ 0 };  // F-2: nodes whose filled slots didn't match size()
		std::uint64_t notFinite{ 0 };      // F-12: objects whose world wouldn't be finite, left alone
		std::uint64_t subtree{ 0 };
		float         position{ 0.0F };

		// 0.3.6: the flattened tree, checked once a walk (TreeCheck) and read on each pass of the
		// watch while its layout is trusted (TreeWatch)
		bool                 treeChecked{ false };
		bool                 treeTrusted{ false };
		std::int32_t         treeCount{ 0 };
		std::uintptr_t       treeBones{ 0 };
		std::int32_t         treeRootEntry{ -1 };
		std::int32_t         treeComEntry{ -1 };
		std::string          treeKey;          // what the last check's line found
		std::uint32_t        treeLines{ 0 };   // the check's lines this session
		bool                 treeHaveLast{ false };
		std::uint32_t        treeRootBits{ 0 };
		std::uint32_t        treeComBits{ 0 };
		std::array<float, 5> treeLast{};  // Root's entry's local and world heights, COM's, COM's node's world
		std::uint64_t        treeRootChanges{ 0 };  // this second's
		std::uint64_t        treeComChanges{ 0 };
		std::uint64_t        treeMismatches{ 0 };

		// 0.3.8: this second's lowest and highest position, her camera and her movement bits
		bool           stanceHave{ false };
		float          positionLow{ 0.0F };
		float          positionHigh{ 0.0F };
		std::uintptr_t camera{ 0 };          // the camera whose class was checked last
		bool           cameraGood{ false };  // and whether it was PlayerCamera's
		bool           cameraOff{ false };   // a read of it faulted: not read again this session
		bool           cameraHave{ false };
		std::uint32_t  cameraState{ 0 };
		bool           movesHave{ false };
		std::uint32_t  movesNow{ 0 };
		std::uint32_t  movesSeen{ 0 };  // every bit seen this second
	};
	Lift g_lift;
	std::uintptr_t g_cameraSlot{ 0 };  // 0.3.8: 0 when the camera's slot couldn't be resolved

	constexpr std::array<std::string_view, 3> kLiftNames{ "Root"sv, "COM"sv, "the 3D's root"sv };

	[[nodiscard]] std::string_view ModeText(std::uint32_t a_mode) noexcept
	{
		switch (a_mode) {
		case 2:
			return "mode 2 (the world shift)"sv;
		case 3:
			return "mode 3 (the node's own world alone)"sv;
		case 4:
			return "mode 4 (the world shift without COM's branch)"sv;
		default:
			return "mode 1 (the local write)"sv;
		}
	}

	[[nodiscard]] std::uint32_t Bits(float a_value) noexcept
	{
		return std::bit_cast<std::uint32_t>(a_value);
	}

	// --- The lift test's readers and its two writers. Like every reader above, each sits in a
	// structured-exception block whose filter is FaultFilter, and holds plain values only.

	[[nodiscard]] ReadResult ReadGlobalCount(std::uintptr_t a_handler, std::uint32_t& a_count) noexcept
	{
		__try {
			a_count = reinterpret_cast<RE::TESDataHandler*>(a_handler)->GetFormArray<RE::TESGlobal>().size();
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// One global: its address, form ID and editor ID, the last cut at a_size - 1 characters.
	[[nodiscard]] ReadResult ReadGlobal(std::uintptr_t a_handler, std::uint32_t a_index, std::uintptr_t& a_global, std::uint32_t& a_formID, char* a_editorID, std::size_t a_size) noexcept
	{
		__try {
			auto& forms = reinterpret_cast<RE::TESDataHandler*>(a_handler)->GetFormArray<RE::TESGlobal>();
			if (a_index >= forms.size()) {
				return ReadResult::kNoChain;
			}
			const RE::TESGlobal* global = forms[a_index];
			a_global = reinterpret_cast<std::uintptr_t>(global);
			a_editorID[0] = '\0';
			if (!global) {
				return ReadResult::kRead;
			}
			a_formID = global->GetFormID();
			const char* text = global->formEditorID.c_str();
			std::size_t length = 0;
			if (text) {
				for (; length + 1 < a_size && text[length] != '\0'; ++length) {
					a_editorID[length] = text[length];
				}
			}
			a_editorID[length] = '\0';
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// The three globals' values, read through volatile so each pass reads them fresh.
	[[nodiscard]] ReadResult ReadLiftGlobals(float& a_node, float& a_height, float& a_mode) noexcept
	{
		__try {
			a_node = *static_cast<const volatile float*>(std::addressof(reinterpret_cast<const RE::TESGlobal*>(g_liftGlobals[0])->value));
			a_height = *static_cast<const volatile float*>(std::addressof(reinterpret_cast<const RE::TESGlobal*>(g_liftGlobals[1])->value));
			a_mode = *static_cast<const volatile float*>(std::addressof(reinterpret_cast<const RE::TESGlobal*>(g_liftGlobals[2])->value));
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// Her third-person 3D's root, through her loaded data; and her position's height. kNoChain
	// while she has no 3D.
	[[nodiscard]] ReadResult ReadScene(std::uintptr_t a_player, std::uintptr_t& a_root, float& a_position) noexcept
	{
		__try {
			const auto reference = reinterpret_cast<const RE::TESObjectREFR*>(a_player);
			a_position = reference->data.location.z;
			const auto loaded = reference->loadedData;
			if (!loaded) {
				a_root = 0;
				return ReadResult::kNoChain;
			}
			a_root = reinterpret_cast<std::uintptr_t>(loaded->data3D.get());
			return a_root != 0 ? ReadResult::kRead : ReadResult::kNoChain;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// A type descriptor's name, copied inside the caller's structured-exception block. False if
	// the descriptor isn't inside the game's data.
	[[nodiscard]] bool CopyTypeName(const ImageView& a_image, std::uintptr_t a_descriptor, char* a_name, std::size_t a_size)
	{
		if (!InSegment(a_image.data, a_descriptor, 16 + a_size)) {
			return false;
		}
		const auto  name = reinterpret_cast<const char*>(a_descriptor + 16);
		std::size_t i = 0;
		for (; i + 1 < a_size && name[i] != '\0'; ++i) {
			a_name[i] = name[i];
		}
		a_name[i] = '\0';
		return true;
	}

	// A class by its type record, as ReadTypeName reads it, and then its list of bases: the
	// complete object locator holds the class hierarchy descriptor's offset at 16; that holds its
	// count of bases at 8 and its array's offset at 12; each entry of the array is a base class
	// descriptor's offset, and each of those holds its type descriptor's offset at 0. Every
	// pointer on the way must lie in the game's own sections.
	[[nodiscard]] TypeRead ReadClass(const ImageView& a_image, std::uintptr_t a_object, ClassRaw& a_raw) noexcept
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
			const auto hierarchyOffset = *reinterpret_cast<const std::uint32_t*>(locator + 16);
			const auto selfOffset = *reinterpret_cast<const std::uint32_t*>(locator + 20);
			if (signature != 1 || a_image.base + selfOffset != locator) {
				return TypeRead::kLocatorCheck;
			}
			if (!CopyTypeName(a_image, a_image.base + descriptorOffset, a_raw.name, sizeof(a_raw.name))) {
				return TypeRead::kDescriptor;
			}
			const auto hierarchy = a_image.base + hierarchyOffset;
			if (!InSegment(a_image.rdata, hierarchy, 16)) {
				return TypeRead::kHierarchy;
			}
			const auto count = *reinterpret_cast<const std::uint32_t*>(hierarchy + 8);
			const auto array = a_image.base + *reinterpret_cast<const std::uint32_t*>(hierarchy + 12);
			if (count == 0 || count > kBaseLimit || !InSegment(a_image.rdata, array, count * sizeof(std::uint32_t))) {
				return TypeRead::kHierarchy;
			}
			a_raw.bases = count;
			a_raw.isObject = false;
			a_raw.isNode = false;
			for (std::uint32_t i = 0; i < count; ++i) {
				const auto baseDescriptor = a_image.base + *reinterpret_cast<const std::uint32_t*>(array + i * sizeof(std::uint32_t));
				if (!InSegment(a_image.rdata, baseDescriptor, sizeof(std::uint32_t))) {
					return TypeRead::kHierarchy;
				}
				char baseName[kClassNameLength]{};
				if (!CopyTypeName(a_image, a_image.base + *reinterpret_cast<const std::uint32_t*>(baseDescriptor), baseName, sizeof(baseName))) {
					return TypeRead::kDescriptor;
				}
				if (std::strcmp(baseName, kObjectClass) == 0) {
					a_raw.isObject = true;
				}
				if (std::strcmp(baseName, kNodeClass) == 0) {
					a_raw.isNode = true;
				}
			}
			return TypeRead::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return TypeRead::kFault;
		}
	}

	// One object: its vtable, its name (read as ReadMaterial reads a material's), and its local
	// translation. Every object of the scene graph is an NiAVObject: a walk reaches objects only
	// through a node's child slots.
	[[nodiscard]] ReadResult ReadObject(std::uintptr_t a_object, ObjectRaw& a_raw) noexcept
	{
		__try {
			const auto object = reinterpret_cast<const RE::NiAVObject*>(a_object);
			a_raw.vtable = *reinterpret_cast<const std::uintptr_t*>(a_object);
			const RE::BSStringPool::Entry* entry = *reinterpret_cast<RE::BSStringPool::Entry* const*>(std::addressof(object->name));
			a_raw.nameEntry = reinterpret_cast<std::uintptr_t>(entry);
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
			a_raw.x = object->local.translate.x;
			a_raw.y = object->local.translate.y;
			a_raw.z = object->local.translate.z;
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// A node's child slots: where they start, how many there are (capacity()), and how many are
	// filled (size(), a count and not a length: RE/NetImmerse/NiTArray.h at 15f504e, the hub's
	// 399). Read only for an object whose class has NiNode among its bases.
	[[nodiscard]] ReadResult ReadChildSlots(std::uintptr_t a_node, std::uintptr_t& a_slots, std::uint32_t& a_count, std::uint32_t& a_filled) noexcept
	{
		__try {
			const auto& children = reinterpret_cast<RE::NiNode*>(a_node)->GetRuntimeData().children;
			a_slots = reinterpret_cast<std::uintptr_t>(children.data());
			a_count = children.capacity();
			a_filled = children.size();
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// Walks a path from the 3D's root again: each hop must still sit in its slot, and the node at
	// its end must keep its vtable and its name's pool entry. kNoChain if anything moved.
	[[nodiscard]] ReadResult VerifyPath(std::uintptr_t a_root, const LiftPath& a_path) noexcept
	{
		__try {
			std::uintptr_t parent = a_root;
			for (std::uint32_t i = 0; i < a_path.depth; ++i) {
				const auto& children = reinterpret_cast<RE::NiNode*>(parent)->GetRuntimeData().children;
				if (a_path.slots[i] >= children.capacity()) {
					return ReadResult::kNoChain;
				}
				const auto child = reinterpret_cast<std::uintptr_t>(children.data()[a_path.slots[i]].get());
				if (child != a_path.hops[i]) {
					return ReadResult::kNoChain;
				}
				parent = child;
			}
			if (*reinterpret_cast<const std::uintptr_t*>(parent) != a_path.vtable) {
				return ReadResult::kNoChain;
			}
			const auto object = reinterpret_cast<const RE::NiAVObject*>(parent);
			if (*reinterpret_cast<const std::uintptr_t*>(std::addressof(object->name)) != a_path.nameEntry) {
				return ReadResult::kNoChain;
			}
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// A node's state at a pass, its parent's world transform included. Read only through a path
	// that has just passed VerifyPath.
	[[nodiscard]] ReadResult ReadNode(std::uintptr_t a_node, NodeRaw& a_raw) noexcept
	{
		__try {
			const auto node = reinterpret_cast<const RE::NiAVObject*>(a_node);
			a_raw.localX = node->local.translate.x;
			a_raw.localY = node->local.translate.y;
			a_raw.localZ = node->local.translate.z;
			a_raw.worldX = node->world.translate.x;
			a_raw.worldY = node->world.translate.y;
			a_raw.worldZ = node->world.translate.z;
			const RE::NiAVObject* parent = node->parent;
			a_raw.hasParent = parent != nullptr;
			if (parent) {
				const auto& rotate = parent->world.rotate;
				a_raw.parentRow2[0] = rotate.entry[2].x;
				a_raw.parentRow2[1] = rotate.entry[2].y;
				a_raw.parentRow2[2] = rotate.entry[2].z;
				a_raw.parentColumn2[0] = rotate.entry[0].z;
				a_raw.parentColumn2[1] = rotate.entry[1].z;
				a_raw.parentColumn2[2] = rotate.entry[2].z;
				a_raw.parentWorldZ = parent->world.translate.z;
				a_raw.parentScale = parent->world.scale;
			}
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// An object's vtable and world translation, for the world shift.
	[[nodiscard]] ReadResult ReadWorld(std::uintptr_t a_object, std::uintptr_t& a_vtable, std::array<float, 3>& a_world) noexcept
	{
		__try {
			const auto object = reinterpret_cast<const RE::NiAVObject*>(a_object);
			a_vtable = *reinterpret_cast<const std::uintptr_t*>(a_object);
			a_world[0] = object->world.translate.x;
			a_world[1] = object->world.translate.y;
			a_world[2] = object->world.translate.z;
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// 0.3.6: the flattened tree's header, at the offsets above: its bone count, its expanded
	// count and its entries' array. Read only for a node whose class is BSFlattenedBoneTree.
	[[nodiscard]] ReadResult ReadTreeHeader(std::uintptr_t a_tree, std::int32_t& a_count, std::int32_t& a_expanded, std::uintptr_t& a_bones) noexcept
	{
		__try {
			a_count = *reinterpret_cast<const volatile std::int32_t*>(a_tree + kTreeCountOffset);
			a_expanded = *reinterpret_cast<const volatile std::int32_t*>(a_tree + kTreeExpandedOffset);
			a_bones = *reinterpret_cast<const volatile std::uintptr_t*>(a_tree + kTreeBonesOffset);
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// 0.3.6: one of the tree's entries, a_index below the count its header gave. Its name is read
	// as ReadObject reads a node's.
	[[nodiscard]] ReadResult ReadBone(std::uintptr_t a_bones, std::uint32_t a_index, BoneRaw& a_raw) noexcept
	{
		__try {
			const auto entry = a_bones + static_cast<std::uintptr_t>(a_index) * kBoneSize;
			a_raw.node = *reinterpret_cast<const volatile std::uintptr_t*>(entry + kBoneNodeOffset);
			a_raw.parent = *reinterpret_cast<const volatile std::int16_t*>(entry + kBoneParentOffset);
			const auto local = reinterpret_cast<const RE::NiTransform*>(entry + kBoneLocalOffset);
			const auto world = reinterpret_cast<const RE::NiTransform*>(entry + kBoneWorldOffset);
			a_raw.local[0] = local->translate.x;
			a_raw.local[1] = local->translate.y;
			a_raw.local[2] = local->translate.z;
			a_raw.world[0] = world->translate.x;
			a_raw.world[1] = world->translate.y;
			a_raw.world[2] = world->translate.z;
			const RE::BSStringPool::Entry* name = *reinterpret_cast<RE::BSStringPool::Entry* const*>(entry + kBoneNameOffset);
			for (int hop = 0; name && name->shallow() && hop < kShallowLimit; ++hop) {
				name = name->_right;
			}
			std::size_t length = 0;
			if (name && !name->shallow() && !name->wide()) {
				const auto text = reinterpret_cast<const char*>(name + 1);
				for (; length + 1 < kNameLength && text[length] != '\0'; ++length) {
					a_raw.name[length] = text[length];
				}
			}
			a_raw.name[length] = '\0';
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// 0.3.8: her camera's state, a CameraState of the library's (TESCamera.h). Read only after the
	// camera's class has passed its check. kNoChain with no state set.
	[[nodiscard]] ReadResult ReadCameraState(std::uintptr_t a_camera, std::uint32_t& a_state) noexcept
	{
		__try {
			const auto state = reinterpret_cast<const RE::TESCamera*>(a_camera)->currentState.get();
			if (!state) {
				return ReadResult::kNoChain;
			}
			a_state = state->id.underlying();
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// 0.3.8: her movement bits, ActorState's 14 (the library's Actor.h, moveMode). The library
	// doesn't name them, so they're logged as a number.
	[[nodiscard]] ReadResult ReadMoves(std::uintptr_t a_player, std::uint32_t& a_moves) noexcept
	{
		__try {
			const RE::ActorState* state = reinterpret_cast<const RE::PlayerCharacter*>(a_player);
			a_moves = state->moveMode;
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// Mode 1's write: a node's local height.
	[[nodiscard]] ReadResult WriteLocalZ(std::uintptr_t a_node, float a_z) noexcept
	{
		__try {
			auto node = reinterpret_cast<RE::NiAVObject*>(a_node);
			*static_cast<volatile float*>(std::addressof(node->local.translate.z)) = a_z;
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// Mode 2's write: an object's world translation.
	[[nodiscard]] ReadResult WriteWorld(std::uintptr_t a_object, const std::array<float, 3>& a_world) noexcept
	{
		__try {
			auto object = reinterpret_cast<RE::NiAVObject*>(a_object);
			*static_cast<volatile float*>(std::addressof(object->world.translate.x)) = a_world[0];
			*static_cast<volatile float*>(std::addressof(object->world.translate.y)) = a_world[1];
			*static_cast<volatile float*>(std::addressof(object->world.translate.z)) = a_world[2];
			return ReadResult::kRead;
		} __except (FaultFilter(GetExceptionCode())) {
			return ReadResult::kFault;
		}
	}

	// --- The lift test's work.

	// The globals, by one walk of the game's GLOB forms: at data ready, and on the frame task each
	// time the game's data is ready again (F-5). All three or none: if any is missing, or a read
	// faults, the test is off for the session, with one line, and the ground's reading goes on
	// (F-10).
	void FindLiftGlobals(std::uintptr_t a_handler)
	{
		g_liftReady = false;
		g_liftGlobals = {};
		std::uint32_t count = 0;
		if (ReadGlobalCount(a_handler, count) == ReadResult::kFault) {
			Write(std::format("lift test: off for the session: a read of the game's globals' count faulted: {}", FaultText()));
			return;
		}
		if (count > kGlobalLimit) {
			Write(std::format("lift test: off for the session: the game's globals number {}, past {}, so they were misread", count, kGlobalLimit));
			return;
		}

		constexpr std::array<std::string_view, 3> names{ kLiftNodeGlobal, kLiftHeightGlobal, kLiftModeGlobal };
		std::array<std::uintptr_t, 3> found{};
		std::array<std::uint32_t, 3>  formIDs{};
		for (std::uint32_t i = 0; i < count; ++i) {
			std::uintptr_t global = 0;
			std::uint32_t  formID = 0;
			char           editorID[kEditorIDLength]{};
			const auto     read = ReadGlobal(a_handler, i, global, formID, editorID, sizeof(editorID));
			if (read == ReadResult::kFault) {
				Write(std::format("lift test: off for the session: a read of global {} of {} faulted: {}", i, count, FaultText()));
				return;
			}
			if (read != ReadResult::kRead || global == 0) {
				continue;
			}
			for (std::size_t n = 0; n < names.size(); ++n) {
				if (found[n] == 0 && names[n].size() == std::strlen(editorID) && ::_strnicmp(editorID, names[n].data(), names[n].size()) == 0) {
					found[n] = global;
					formIDs[n] = formID;
				}
			}
		}

		std::string   missing;
		std::uint32_t missingCount = 0;
		for (std::size_t n = 0; n < names.size(); ++n) {
			if (found[n] == 0) {
				missing += std::format("{}{}", missing.empty() ? "" : ", ", names[n]);
				++missingCount;
			}
		}
		if (missingCount != 0) {
			Write(std::format("lift test: off for the session: {} of its {} globals not loaded ({}); DM Test Slot is off, or holds no lift records", missingCount, names.size(), missing));
			return;
		}
		g_liftGlobals = found;
		g_liftReady = true;
		Write(std::format("lift test: ready: {} is form 0x{:08X}, {} 0x{:08X}, {} 0x{:08X}; while {} is 0, only these three are read, and nothing is written", names[0], formIDs[0], names[1], formIDs[1], names[2], formIDs[2], names[0]));
	}

	// The test off for the session, with one line: after a misread, and after any fault in the
	// test (F-10), which no longer idles the plugin. Any lift comes off on the next pass (StopLift),
	// and the plugin's other reading goes on. Inside that undo, a further failure only logs.
	void LiftOff(std::string_view a_why)
	{
		auto& l = g_lift;
		if (l.stopping) {
			l.stopFailed = true;
			Write(std::format("lift test: while taking the lift off: {}", a_why), l.forceLines);
			return;
		}
		if (l.off) {
			return;
		}
		l.off = true;
		l.undoDue = true;
		g_reading.liftArmed = false;
		Write(std::format("lift test: off for the session: {}; any lift comes off on the next pass", a_why), l.forceLines);
	}

	// A class by its vtable, read once a session. False if the read faulted (the test is then off);
	// a class whose record can't be read counts as neither a scene object nor a node, and its line
	// says why.
	[[nodiscard]] bool ClassOf(std::uintptr_t a_object, std::uintptr_t a_vtable, const ClassInfo*& a_info)
	{
		auto& classes = g_lift.classes;
		if (const auto known = classes.find(a_vtable); known != classes.end()) {
			a_info = std::addressof(known->second);
			return true;
		}
		ClassRaw   raw;
		const auto read = ReadClass(g_image, a_object, raw);
		if (read == TypeRead::kFault) {
			LiftOff(std::format("a class read faulted: {}", FaultText()));
			return false;
		}
		ClassInfo info;
		info.read = read;
		info.isObject = read == TypeRead::kRead && raw.isObject;
		info.isNode = info.isObject && raw.isNode;
		info.name = read == TypeRead::kRead ? std::string{ raw.name } : std::format("(a class not read: {})", TypeReadText(read));
		a_info = std::addressof(classes.emplace(a_vtable, std::move(info)).first->second);
		return true;
	}

	// F-2: a node's slots, every one to the capacity with the empty ones skipped, as the library's
	// own iterator walks them (NiTArray.h at 15f504e), read into filledSlots before any is followed.
	// F-14: the answer itself tells the cases apart: kRead if the filled ones number size();
	// kNoChain if they don't, and nothing below the node is followed on this pass; kFault if a read
	// faulted (LiftOff has been called), and nothing more is written on this pass.
	[[nodiscard]] ReadResult ReadFilled(std::uintptr_t a_slots, std::uint32_t a_capacity, std::uint32_t a_filled)
	{
		auto& l = g_lift;
		l.filledSlots.clear();
		for (std::uint32_t s = 0; s < a_capacity; ++s) {
			std::uintptr_t child = 0;
			if (ReadWord(a_slots + s * sizeof(RE::NiPointer<RE::NiAVObject>), child) == ReadResult::kFault) {
				LiftOff(std::format("a read of a child slot faulted: {}", FaultText()));
				return ReadResult::kFault;
			}
			if (child != 0) {
				l.filledSlots.emplace_back(s, child);
			}
		}
		return l.filledSlots.size() == a_filled ? ReadResult::kRead : ReadResult::kNoChain;
	}

	// The walk: her 3D, breadth first, to kTreeDepthLimit levels and kTreeObjectLimit objects.
	// Then the three candidates' paths, and the tree's lines if they are due; a quiet walk (a_quiet,
	// while disarmed, F-4) writes no line. False if the test went off.
	[[nodiscard]] bool FindCandidates(std::uintptr_t a_root, bool a_quiet)
	{
		auto& l = g_lift;
		auto& walk = l.walk;
		walk.clear();
		walk.reserve(kTreeObjectLimit);
		walk.push_back(MakeEntry(a_root, 0, 0, 0));
		bool cut = false;

		for (std::size_t i = 0; i < walk.size(); ++i) {
			auto& entry = walk[i];
			if (ReadObject(entry.object, entry.raw) == ReadResult::kFault) {
				LiftOff(std::format("a read of an object of her 3D faulted, at depth {}: {}", entry.depth, FaultText()));
				return false;
			}
			const ClassInfo* info = nullptr;
			if (!ClassOf(entry.object, entry.raw.vtable, info)) {
				return false;
			}
			entry.isNode = info->isNode;
			entry.className = info->name;
			if (!entry.isNode || entry.depth >= kTreeDepthLimit) {
				continue;
			}
			std::uintptr_t slots = 0;
			std::uint32_t  slotCount = 0;
			std::uint32_t  filled = 0;
			if (ReadChildSlots(entry.object, slots, slotCount, filled) == ReadResult::kFault) {
				LiftOff(std::format("a read of a node's child slots faulted, at depth {}: {}", entry.depth, FaultText()));
				return false;
			}
			if (slotCount > kChildLimit) {
				LiftOff(std::format("a node at depth {} reads {} child slots, past {}, so it was misread", entry.depth, slotCount, kChildLimit));
				return false;
			}
			walk[i].slotCount = slotCount;
			const auto parentDepth = walk[i].depth;
			const auto slotsRead = ReadFilled(slots, slotCount, filled);
			if (slotsRead == ReadResult::kFault) {
				return false;
			}
			if (slotsRead != ReadResult::kRead) {
				if (!a_quiet) {
					Write(std::format("lift find: the node at depth {} has {} filled slots against its count of {}: nothing below it is walked on this pass", parentDepth, l.filledSlots.size(), filled));
				}
				continue;
			}
			for (const auto& [s, child] : l.filledSlots) {
				if (walk.size() >= kTreeObjectLimit) {
					cut = true;
					break;
				}
				walk.push_back(MakeEntry(child, static_cast<std::uint32_t>(i), s, parentDepth + 1));
			}
		}

		if (!walk.front().isNode) {
			LiftOff(std::format("her 3D's root is a {}, not a node", walk.front().className));
			return false;
		}

		// The candidates: the shallowest "Root"; the shallowest "COM" below it (anywhere, if no
		// "Root" was found); and the 3D's root itself.
		const auto isBelow = [&](std::uint32_t a_entry, std::uint32_t a_ancestor) {
			for (std::uint32_t at = a_entry; at != 0; at = walk[at].parent) {
				if (walk[at].parent == a_ancestor) {
					return true;
				}
			}
			return false;
		};
		std::array<std::optional<std::uint32_t>, 3> picks{};
		picks[2] = 0;
		for (std::uint32_t i = 1; i < walk.size() && !picks[0]; ++i) {
			if (walk[i].isNode && ::_stricmp(walk[i].raw.name, "Root") == 0) {
				picks[0] = i;
			}
		}
		for (std::uint32_t i = 1; i < walk.size() && !picks[1]; ++i) {
			if (walk[i].isNode && ::_stricmp(walk[i].raw.name, "COM") == 0 && (!picks[0] || isBelow(i, *picks[0]))) {
				picks[1] = i;
			}
		}

		for (std::size_t n = 0; n < l.paths.size(); ++n) {
			auto& path = l.paths[n];
			path = LiftPath{};
			if (!picks[n]) {
				continue;
			}
			std::array<std::uint32_t, kTreeDepthLimit> chain{};
			std::uint32_t                              depth = 0;
			for (std::uint32_t at = *picks[n]; at != 0; at = walk[at].parent) {
				chain[depth++] = at;
			}
			path.found = true;
			path.depth = depth;
			for (std::uint32_t d = 0; d < depth; ++d) {
				const auto& hop = walk[chain[depth - 1 - d]];
				path.slots[d] = hop.slot;
				path.hops[d] = hop.object;
			}
			const auto& end = walk[*picks[n]];
			path.node = end.object;
			path.vtable = end.raw.vtable;
			path.nameEntry = end.raw.nameEntry;
			path.number = *picks[n] + 1;
		}

		// 0.3.6, by the hub's 427: her foot and toe bones, the shallowest node of each name, with
		// their paths built as the candidates' are.
		for (std::size_t f = 0; f < kFootNames.size(); ++f) {
			auto& foot = l.feet[f];
			foot = LiftPath{};
			std::optional<std::uint32_t> pick;
			for (std::uint32_t i = 1; i < walk.size() && !pick; ++i) {
				if (walk[i].isNode && ::_stricmp(walk[i].raw.name, kFootNames[f].data()) == 0) {
					pick = i;
				}
			}
			if (!pick) {
				continue;
			}
			std::array<std::uint32_t, kTreeDepthLimit> chain{};
			std::uint32_t                              depth = 0;
			for (std::uint32_t at = *pick; at != 0; at = walk[at].parent) {
				chain[depth++] = at;
			}
			foot.found = true;
			foot.depth = depth;
			for (std::uint32_t d = 0; d < depth; ++d) {
				const auto& hop = walk[chain[depth - 1 - d]];
				foot.slots[d] = hop.slot;
				foot.hops[d] = hop.object;
			}
			const auto& end = walk[*pick];
			foot.node = end.object;
			foot.vtable = end.raw.vtable;
			foot.nameEntry = end.raw.nameEntry;
			foot.number = *pick + 1;
		}
		if (!a_quiet) {
			std::string feet;
			bool        anyMissing = false;
			for (std::size_t f = 0; f < kFootNames.size(); ++f) {
				const auto& foot = l.feet[f];
				anyMissing = anyMissing || !foot.found;
				feet += std::format("{}{}: {}", f == 0 ? "" : "; ", kFootNames[f], foot.found ? std::format("#{} at depth {}", foot.number, foot.depth) : std::string{ "not found" });
			}
			if (anyMissing) {
				std::string hints;
				std::size_t listed = 0;
				for (std::uint32_t i = 1; i < walk.size() && listed < kFootHintLimit; ++i) {
					std::string lower{ walk[i].raw.name };
					for (auto& ch : lower) {
						if (ch >= 'A' && ch <= 'Z') {
							ch = static_cast<char>(ch - 'A' + 'a');
						}
					}
					if (lower.find("foot") != std::string::npos || lower.find("toe") != std::string::npos) {
						hints += std::format("{}\"{}\" (#{}, depth {})", listed == 0 ? "" : ", ", walk[i].raw.name, i + 1, walk[i].depth);
						++listed;
					}
				}
				feet += std::format("; the walk's names with \"foot\" or \"toe\" in them: {}", listed == 0 ? std::string{ "none" } : hints);
			}
			if (feet != l.lastFeet) {
				l.lastFeet = feet;
				Write(std::format("lift find: her feet: {}", feet));
			}
		}

		// The tree's lines: once a 3D, up to kMaxDumps a session; never on a quiet walk.
		if (!a_quiet && l.dumpDue && l.dumps < kMaxDumps) {
			l.dumpDue = false;
			++l.dumps;
			std::size_t lines = 0;
			std::size_t unlisted = 0;
			for (std::size_t i = 0; i < walk.size(); ++i) {
				const auto& entry = walk[i];
				if (entry.depth > kDumpDepth) {
					continue;
				}
				if (lines >= kDumpLineLimit) {
					++unlisted;
					continue;
				}
				++lines;
				const auto name = i == 0 ? std::string{ "(the 3D's root; its name isn't logged)" } : std::format("\"{}\"", entry.raw.name);
				const auto under = i == 0 ? std::string{ "the top" } : std::format("under #{}", entry.parent + 1);
				const auto slotsText = entry.isNode ? std::format(", a node, {} child slots", entry.slotCount) : std::string{};
				Write(std::format("lift tree: #{} at depth {}, {}: {}, {}{}, local translation ({:.2f}, {:.2f}, {:.2f})", i + 1, entry.depth, under, name, entry.className, slotsText, entry.raw.x, entry.raw.y, entry.raw.z));
			}
			Write(std::format("lift tree: {} objects walked to depth {}{}; {} listed to depth {}, {} more not listed", walk.size(), kTreeDepthLimit, cut ? std::format(", cut at {} objects", kTreeObjectLimit) : std::string{}, lines, kDumpDepth, unlisted));
		}

		std::string found;
		for (std::size_t n = 0; n < l.paths.size(); ++n) {
			const auto& path = l.paths[n];
			found += std::format("{}{}: {}", n == 0 ? "" : "; ", kLiftNames[n], path.found ? std::format("#{} at depth {}", path.number, path.depth) : std::string{ "not found" });
		}
		if (!a_quiet && found != l.lastFound) {
			l.lastFound = found;
			Write(std::format("lift find: {}", found));
		}
		l.treeChecked = false;  // 0.3.6: the tree is checked again after every walk
		l.treeTrusted = false;
		return true;
	}

	// True if a path ends at the node the lift was applied to: its address, vtable and name's
	// pool entry.
	[[nodiscard]] bool IsAppliedNode(const LiftPath& a_path) noexcept
	{
		const auto& l = g_lift;
		return a_path.found && a_path.node == l.appliedNode && a_path.vtable == l.appliedVtable && a_path.nameEntry == l.appliedNameEntry;
	}

	// The lift forgotten without its undo: after a load or a new game, on a new 3D's root, when the
	// game's data is ready again, or when its node's path fails. Nothing is written. Its node's
	// identity is kept for ResumeStale, in either mode, and mode 2's records of what it shifted are
	// kept too, so a lift taken up again is taken off whole and nothing is shifted twice (F-4).
	void ForgetLift(std::string_view a_why)
	{
		auto& l = g_lift;
		if (!l.applied) {
			return;
		}
		l.applied = false;
		const auto index = static_cast<std::size_t>(l.appliedChoice) - 1;
		l.staleValid = true;
		l.staleMode = l.appliedMode;
		l.staleNode = l.appliedNode;
		l.staleVtable = l.appliedVtable;
		l.staleNameEntry = l.appliedNameEntry;
		l.staleBase = l.base;
		l.staleFirstBase = l.firstBase;
		l.staleHeight = l.appliedHeight;
		l.staleBits = l.writtenBits;
		Write(std::format("lift: forgotten on {} ({}): nothing is written to it; if a later walk, armed or not, finds the same node{}, the lift is taken up again", kLiftNames[index], a_why, l.appliedMode == 1 ? " still at the height written" : ""), l.forceLines);
	}

	// After a walk, armed or not: a forgotten lift is taken up again if a candidate's path ends at
	// the same node (its address, vtable and name's pool entry) and, for mode 1, that node still
	// holds the height written; mode 2 brings its kept records. Then the usual undo or lift goes on
	// from it, on a later pass, so nothing is lifted twice. The record is used once, either way.
	// False if the test went off.
	[[nodiscard]] bool ResumeStale()
	{
		auto& l = g_lift;
		if (!l.staleValid) {
			return true;
		}
		l.staleValid = false;
		for (std::size_t n = 0; n < l.paths.size(); ++n) {
			const auto& path = l.paths[n];
			if (!path.found || path.node != l.staleNode || path.vtable != l.staleVtable || path.nameEntry != l.staleNameEntry) {
				continue;
			}
			if (l.staleMode == 1) {
				NodeRaw raw;
				if (ReadNode(path.node, raw) == ReadResult::kFault) {
					LiftOff(std::format("a read of {} faulted: {}", kLiftNames[n], FaultText()));
					return false;
				}
				if (Bits(raw.localZ) != l.staleBits) {
					Write(std::format("lift: {} found again, but its height is now {:.2f}: the forgotten lift is dropped", kLiftNames[n], raw.localZ));
					return true;
				}
				l.written = raw.localZ;
				l.writtenBits = l.staleBits;
			}
			l.applied = true;
			l.appliedChoice = static_cast<LiftChoice>(n + 1);
			l.appliedMode = l.staleMode;
			l.appliedNode = path.node;
			l.appliedVtable = path.vtable;
			l.appliedNameEntry = path.nameEntry;
			l.appliedHeight = l.staleHeight;
			l.base = l.staleBase;
			l.firstBase = l.staleFirstBase;
			Write(std::format("lift: {} found again, the same node{}: the lift is taken up again", kLiftNames[n], l.staleMode == 1 ? " still at the height written" : ", with the records of what it shifted"));
			return true;
		}
		Write("lift: the node of the forgotten lift wasn't found again: the record is dropped"sv);
		return true;
	}

	// Mode 2's pass: every object below the node (the node included) whose world translation the
	// engine has set since the last pass is moved by the whole shift; one still holding what the
	// last pass left there is moved only by any change in the shift. The undo (a_undo) moves back
	// only the objects still holding what was left, and touches no other. Objects are reached
	// through the filled child slots of nodes alone (F-2), from the node on, to kShiftDepthLimit
	// levels and kTreeObjectLimit objects, so a record is only ever compared with an object found
	// in her 3D on this pass. An object's class is read before anything is written to it (F-1),
	// and the slot it was found in is read again just before the write (F-8). False if the test
	// went off.
	// 0.3.8, a_mode: mode 3 stops at the node itself, and mode 4 leaves out COM and what's below it.
	// The undo takes the mode the lift was applied by.
	[[nodiscard]] bool ShiftWorld(std::uintptr_t a_node, const std::array<float, 3>& a_shift, bool a_undo, std::uint64_t& a_undone, std::uint32_t a_mode)
	{
		auto&      l = g_lift;
		const auto depthLimit = a_mode == 3 ? 0U : kShiftDepthLimit;
		const auto leftOut = a_mode == 4 ? l.paths[1].node : std::uintptr_t{ 0 };
		auto& now = l.shiftedNow;
		auto& stack = l.stack;
		now.clear();
		stack.clear();
		stack.push_back(ShiftEntry{ a_node, 0, 0 });
		std::ranges::sort(l.shifted, {}, &ShiftRecord::object);

		while (!stack.empty() && now.size() < kTreeObjectLimit) {
			const ShiftEntry entry = stack.back();
			const auto       object = entry.object;
			const auto       depth = entry.depth;
			stack.pop_back();

			std::uintptr_t       vtable = 0;
			std::array<float, 3> world{};
			if (ReadWorld(object, vtable, world) == ReadResult::kFault) {
				LiftOff(std::format("a read for the world shift faulted: {}", FaultText()));
				return false;
			}
			// F-1: the class first; an object whose class lacks NiAVObject is neither written nor
			// walked below.
			const ClassInfo* info = nullptr;
			if (!ClassOf(object, vtable, info)) {
				return false;
			}
			if (!info->isObject) {
				++l.skipped;
				continue;
			}
			const auto last = std::ranges::lower_bound(l.shifted, object, {}, &ShiftRecord::object);
			const bool standing = last != l.shifted.end() && last->object == object && last->bits[0] == Bits(world[0]) && last->bits[1] == Bits(world[1]) && last->bits[2] == Bits(world[2]);

			std::array<float, 3> move{};
			if (a_undo) {
				if (standing) {
					move = { -l.shift[0], -l.shift[1], -l.shift[2] };
					++a_undone;
				}
			} else if (standing) {
				++l.standing;
				move = { a_shift[0] - l.shift[0], a_shift[1] - l.shift[1], a_shift[2] - l.shift[2] };
			} else {
				move = a_shift;
			}
			if (move[0] != 0.0F || move[1] != 0.0F || move[2] != 0.0F) {
				// F-8: the slot that led here, read again just before the write.
				if (entry.slot != 0) {
					std::uintptr_t still = 0;
					if (ReadWord(entry.slot, still) == ReadResult::kFault) {
						LiftOff(std::format("a read of a slot just before a write faulted: {}", FaultText()));
						return false;
					}
					if (still != object) {
						++l.moved;
						continue;
					}
				}
				for (std::size_t k = 0; k < 3; ++k) {
					world[k] += move[k];
				}
				// F-12: nothing that isn't a finite number is written; such an object, and what
				// lies below it, is left alone on this pass.
				if (!std::isfinite(world[0]) || !std::isfinite(world[1]) || !std::isfinite(world[2])) {
					++l.notFinite;
					continue;
				}
				if (WriteWorld(object, world) == ReadResult::kFault) {
					LiftOff(std::format("a write for the world shift faulted: {}", FaultText()));
					return false;
				}
				if (!a_undo) {
					++l.shifts;
				}
			}
			now.push_back(ShiftRecord{ object, { Bits(world[0]), Bits(world[1]), Bits(world[2]) } });

			if (!info->isNode || depth >= depthLimit) {
				continue;
			}
			std::uintptr_t slots = 0;
			std::uint32_t  slotCount = 0;
			std::uint32_t  filled = 0;
			if (ReadChildSlots(object, slots, slotCount, filled) == ReadResult::kFault) {
				LiftOff(std::format("a read of a node's child slots faulted in the world shift: {}", FaultText()));
				return false;
			}
			if (slotCount > kChildLimit) {
				LiftOff(std::format("a node in the world shift reads {} child slots, past {}, so it was misread", slotCount, kChildLimit));
				return false;
			}
			const auto slotsRead = ReadFilled(slots, slotCount, filled);
			if (slotsRead == ReadResult::kFault) {
				return false;
			}
			if (slotsRead != ReadResult::kRead) {
				++l.arraysSkipped;
				continue;
			}
			for (const auto& [slot, child] : l.filledSlots) {
				if (child != leftOut) {
					stack.push_back(ShiftEntry{ child, slots + slot * sizeof(RE::NiPointer<RE::NiAVObject>), depth + 1 });
				}
			}
		}
		l.shiftCut = !stack.empty();
		if (a_undo) {
			l.shifted.clear();
			return true;
		}
		l.subtree = now.size();
		l.shift = a_shift;
		std::swap(l.shifted, now);
		return true;
	}

	// The lift's undo, on its node as found on this pass. Mode 1: the node's base height back, if
	// the height there is still the one written. Mode 2: the world shift's undo, above. Then the
	// lift is done with. If the node's path fails, the lift is forgotten instead (ForgetLift).
	// False if the plugin is idle.
	[[nodiscard]] bool RemoveLift(std::string_view a_why)
	{
		auto& l = g_lift;
		if (!l.applied) {
			return true;
		}
		const auto index = static_cast<std::size_t>(l.appliedChoice) - 1;
		auto&      path = l.paths[index];
		const auto verified = IsAppliedNode(path) && l.root != 0 ? VerifyPath(l.root, path) : ReadResult::kNoChain;
		if (verified == ReadResult::kFault) {
			LiftOff(std::format("a read along {}'s path faulted: {}", kLiftNames[index], FaultText()));
			return false;
		}
		if (verified != ReadResult::kRead) {
			ForgetLift(std::format("{}, but its node isn't on its path from her 3D's root", a_why));
			return true;
		}
		// F-16(d): the lift stays marked as applied until its undo has worked, so a fault part-way
		// leaves it for the next pass's undo.

		if (l.appliedMode != 1) {
			std::uint64_t undone = 0;
			const auto    shiftedBefore = l.shifted.size();
			if (!ShiftWorld(path.node, l.shift, true, undone, l.appliedMode)) {
				return false;
			}
			l.applied = false;
			Write(std::format("lift: removed from {} ({}): {} of the {} objects shifted on the last pass still stood shifted, and were shifted back", kLiftNames[index], a_why, undone, shiftedBefore), l.forceLines);
			return true;
		}

		NodeRaw raw;
		if (ReadNode(path.node, raw) == ReadResult::kFault) {
			LiftOff(std::format("a read of {} faulted: {}", kLiftNames[index], FaultText()));
			return false;
		}
		if (Bits(raw.localZ) != l.writtenBits) {
			l.applied = false;
			Write(std::format("lift: removed from {} ({}): its height had been rewritten to {:.2f}, so nothing was written", kLiftNames[index], a_why, raw.localZ), l.forceLines);
			return true;
		}
		// F-12: a base that isn't a finite number is never written back.
		if (!std::isfinite(l.base)) {
			l.applied = false;
			Write(std::format("lift: removed from {} ({}): its base isn't a finite number, so nothing was written", kLiftNames[index], a_why), l.forceLines);
			return true;
		}
		// F-8: the path once more, just before the write.
		const auto again = VerifyPath(l.root, path);
		if (again == ReadResult::kFault) {
			LiftOff(std::format("a read along {}'s path faulted: {}", kLiftNames[index], FaultText()));
			return false;
		}
		if (again != ReadResult::kRead) {
			ForgetLift(std::format("{}, but its path failed just before the write", a_why));
			return true;
		}
		if (WriteLocalZ(path.node, l.base) == ReadResult::kFault) {
			LiftOff(std::format("the write of {}'s base faulted: {}", kLiftNames[index], FaultText()));
			return false;
		}
		l.applied = false;
		path.lastBits = Bits(l.base);
		path.lastZ = l.base;
		Write(std::format("lift: removed from {} ({}): its base height {:.2f} written back", kLiftNames[index], a_why, l.base), l.forceLines);
		return true;
	}

	// The undo when the test goes off (F-10) or the plugin goes idle (F-3), on her 3D read afresh,
	// and only if it's the 3D the lift was put on. A failure inside it only logs. A forgotten lift
	// no walk has found can't be looked for here; a load or a rebuilt 3D clears it.
	void StopLift(std::string_view a_why)
	{
		auto& l = g_lift;
		if (!l.applied) {
			if (l.staleValid) {
				Write(std::format("lift test: {}: a lift forgotten earlier can't be looked for now; a load or a rebuilt 3D clears it", a_why), l.forceLines);
			}
			return;
		}
		l.stopping = true;
		l.stopFailed = false;
		// F-13: the player's class is checked before anything is read through the slot's pointer,
		// as PollGround checks it, since at idle PollGround no longer runs.
		std::uintptr_t player = 0;
		std::uintptr_t root = 0;
		float          position = 0.0F;
		char           playerClass[kClassNameLength]{};
		const bool     isPlayer = ReadWord(g_playerSlot, player) == ReadResult::kRead && player != 0 && ReadTypeName(g_image, player, playerClass, sizeof(playerClass)) == TypeRead::kRead && std::ranges::find(kPlayerClasses, std::string_view{ playerClass }) != std::end(kPlayerClasses);
		const bool     same = isPlayer && ReadScene(player, root, position) == ReadResult::kRead && root == l.root;
		if (!same) {
			l.applied = false;
			Write(std::format("lift test: {}: her 3D isn't the one the lift was put on, so nothing was written; a load or a rebuilt 3D clears it", a_why), l.forceLines);
		} else if (!RemoveLift(a_why) || l.stopFailed) {
			l.applied = false;
			Write(std::format("lift test: {}: the lift couldn't be taken off; a load or a rebuilt 3D clears it", a_why), l.forceLines);
		}
		l.stopping = false;
	}

	// F-3: once, when the whole plugin goes idle for any reason (the line budget, a fault, a failed
	// check), any lift comes off first, its lines past the ceiling; so does one whose undo was
	// still due when the test went off (F-10). Nothing is read or written after this.
	void StopLiftAtIdle() noexcept
	{
		auto& l = g_lift;
		if (l.stoppedAtIdle) {
			return;
		}
		// F-13: not while a load or a data reload is under way; a later idle pass tries again.
		if (g_loading.load(std::memory_order_acquire) || g_dataPaused.load(std::memory_order_acquire)) {
			return;
		}
		l.stoppedAtIdle = true;
		try {
			if (!g_liftReady || !l.applied) {
				return;
			}
			l.forceLines = true;
			StopLift("the plugin went idle"sv);
			l.forceLines = false;
		} catch (...) {
		}
	}

	// The globals' values as the test takes them: the node as 0 to 3, the height within
	// kLiftLimit, the mode as 1 or 2. A value past them is refused, with one line for each new one.
	void TakeGlobals(float a_node, float a_height, float a_mode, LiftChoice& a_choice, float& a_lift, std::uint32_t& a_modeOut)
	{
		auto& l = g_lift;
		a_choice = LiftChoice::kOff;
		if (std::isfinite(a_node) && a_node > -0.5F && a_node < 3.5F) {
			a_choice = static_cast<LiftChoice>(static_cast<std::uint32_t>(std::lround(a_node)));
		} else if (Bits(a_node) != Bits(l.refusedNode)) {
			l.refusedNode = a_node;
			Write(std::format("lift test: {} reads {}, not 0, 1, 2 or 3: taken as 0", kLiftNodeGlobal, a_node));
		}
		a_lift = 0.0F;
		if (std::isfinite(a_height) && std::fabs(a_height) <= kLiftLimit) {
			a_lift = a_height;
		} else if (Bits(a_height) != Bits(l.refusedHeight)) {
			l.refusedHeight = a_height;
			Write(std::format("lift test: {} reads {}, past {} units either way: taken as 0", kLiftHeightGlobal, a_height, kLiftLimit));
		}
		a_modeOut = 1;
		if (std::isfinite(a_mode) && a_mode > 1.5F && a_mode < 4.5F) {
			a_modeOut = static_cast<std::uint32_t>(std::lround(a_mode));
		} else if (!(std::isfinite(a_mode) && a_mode > -0.5F && a_mode < 1.5F)) {
			// F-17: a refused mode takes any standing lift off, as a refused node or height does
			// (the hub's G-5): the node stays chosen and watched, with no lift.
			a_lift = 0.0F;
			if (Bits(a_mode) != Bits(l.refusedMode)) {
				l.refusedMode = a_mode;
				Write(std::format("lift test: {} reads {}, not 1, 2, 3 or 4: no lift until it does, and any standing lift comes off", kLiftModeGlobal, a_mode));
			}
		}
	}

	// The second's counts back to zero.
	void ResetSecond() noexcept
	{
		auto& l = g_lift;
		l.passes = 0;
		l.noScene = 0;
		l.writes = 0;
		l.overwritten = 0;
		l.carried = 0;
		l.checkedCarry = 0;
		l.shifts = 0;
		l.standing = 0;
		l.skipped = 0;
		l.moved = 0;
		l.arraysSkipped = 0;
		l.notFinite = 0;
		l.treeRootChanges = 0;  // 0.3.6
		l.treeComChanges = 0;
		l.treeMismatches = 0;
		l.stanceHave = false;  // 0.3.8
		l.movesSeen = 0;
		l.footHave = {};  // 0.3.6, by the hub's 427
		l.footLost = 0;
		for (auto& path : l.paths) {
			path.changes = 0;
		}
	}

	// The second's line, while the test is armed, under the minute's ceiling (F-3).
	void LogLiftSecond(std::chrono::steady_clock::time_point a_now)
	{
		auto& l = g_lift;
		if (!l.secondStarted) {
			l.secondStarted = true;
			l.secondStarts = a_now;
			g_center.second = CenterSpan{};  // 0.3.6
			return;
		}
		if (a_now - l.secondStarts < std::chrono::seconds(1)) {
			return;
		}
		const std::chrono::duration<double> seconds = a_now - l.secondStarts;

		std::string lift;
		if (l.choice == LiftChoice::kOff) {
			lift = "no node chosen";
		} else if (!l.paths[static_cast<std::size_t>(l.choice) - 1].found) {
			lift = std::format("{} not found in her 3D", kLiftNames[static_cast<std::size_t>(l.choice) - 1]);
		} else if (l.height == 0.0F) {
			lift = std::format("{} chosen, no lift (height 0)", kLiftNames[static_cast<std::size_t>(l.choice) - 1]);
		} else if (l.mode == 1) {
			lift = std::format("{} {:+.2f} by {}, base {:.2f}: {} writes, {} found rewritten, the world carried it on {} of {}", kLiftNames[static_cast<std::size_t>(l.choice) - 1], l.height, ModeText(l.mode), l.base, l.writes, l.overwritten, l.carried, l.checkedCarry);
		} else {
			lift = std::format("{} {:+.2f} by {}: {} objects{}, {} shifts, {} found still shifted, {} not of a scene class, {} gone from their slot, {} nodes' slots not matching their count, {} not finite", kLiftNames[static_cast<std::size_t>(l.choice) - 1], l.height, ModeText(l.mode), l.subtree, l.shiftCut ? " (cut at the limit)" : "", l.shifts, l.standing, l.skipped, l.moved, l.arraysSkipped, l.notFinite);
		}

		std::string watch;
		std::string heights;
		for (std::size_t n = 0; n < l.paths.size(); ++n) {
			const auto& path = l.paths[n];
			watch += std::format("{}{} {}", n == 0 ? "" : ", ", kLiftNames[n], path.found ? std::format("{}", path.changes) : std::string{ "-" });
			heights += std::format("{}{} {}", n == 0 ? "" : ", ", kLiftNames[n], path.found ? std::format("{:.2f}", path.lastZ) : std::string{ "-" });
		}

		// 0.3.6: her controller's center offset this second, and the flattened tree's entries.
		const auto& c = g_center;
		const auto  centerText = c.have ? std::format("{:.4f} now, {} this second", c.last.center, SpanText(c.second)) : std::string{ "not read" };
		std::string treeText;
		if (!l.treeChecked) {
			treeText = "not checked yet";
		} else if (!l.treeTrusted) {
			treeText = "not read: its layout isn't trusted";
		} else if (!l.treeHaveLast) {
			treeText = "not read yet";
		} else {
			const auto rootText = l.treeRootEntry >= 0 ? std::format("Root's entry #{}: local height {:.2f}, world {:.2f}, {} changes", l.treeRootEntry, l.treeLast[0], l.treeLast[1], l.treeRootChanges) : std::string{ "Root has no entry of its own" };
			treeText = std::format("{}; COM's entry #{}: local height {:.2f}, world {:.2f}, {} changes, against its node's world {:.2f}; {} passes found an entry not naming its node", rootText, l.treeComEntry, l.treeLast[2], l.treeLast[3], l.treeComChanges, l.treeLast[4], l.treeMismatches);
		}

		// 0.3.6, by the hub's 427: her feet this second, each one's lowest height above her
		// position and its height on the pass before the line.
		std::string feetText;
		for (std::size_t f = 0; f < l.feet.size(); ++f) {
			feetText += std::format("{}{} {}", f == 0 ? "" : ", ", kFootNames[f], !l.feet[f].found ? std::string{ "not found" } : l.footHave[f] ? std::format("{:.2f} (now {:.2f})", l.footLow[f], l.footNow[f]) : std::string{ "not read" });
		}
		if (l.footLost != 0) {
			feetText += std::format("; {} passes lost a foot's path", l.footLost);
		}

		// 0.3.8: her position's span this second, her camera and her movement bits.
		const auto stanceText = std::format("{}; camera {}; movement bits {}",
			l.stanceHave ? std::format("her position {:.2f} to {:.2f}", l.positionLow, l.positionHigh) : std::string{ "her position not read" },
			!l.cameraHave ? std::string{ "not read" } : l.cameraState < kCameraStates.size() ? std::string{ kCameraStates[l.cameraState] } : std::format("state {}", l.cameraState),
			l.movesHave ? std::format("0x{:04X} now, 0x{:04X} seen", l.movesNow, l.movesSeen) : std::string{ "not read" });

		// F-3: under the minute's ceiling, like the ground's lines, with its own reserve (F-20).
		if (MinuteAllows(true)) {
			Write(std::format("lift: {:.1f} seconds, {} passes, {} without her 3D | {} | changed: {} | local heights: {}, her position {:.2f} | her controller's center offset: {} | the flattened tree: {} | her feet, lowest above her position this second: {} | this second: {}",
				seconds.count(), l.passes, l.noScene, lift, watch, heights, l.position, centerText, treeText, feetText, stanceText));
		}

		l.secondStarts = a_now;
		ResetSecond();
		g_center.second = CenterSpan{};  // 0.3.6
	}

	// 0.3.6: the tree's check, once a walk, on the watch's first pass after it. Root's class must
	// be BSFlattenedBoneTree, and its bone count sane. Among its entries, the one whose node is
	// COM's must be named "COM", and the one whose node is Root's, if there is one, "Root". One
	// line says what was found, when that differs from the last check's, up to kTreeLineLimit a
	// session. False only if a read faulted and the test went off.
	[[nodiscard]] bool TreeCheck(const std::array<NodeRaw, 3>& a_raws)
	{
		auto& l = g_lift;
		l.treeChecked = true;
		l.treeTrusted = false;
		l.treeHaveLast = false;
		l.treeRootEntry = -1;
		l.treeComEntry = -1;

		const auto say = [&](const std::string& a_key, const std::string& a_line) {
			if (a_key == l.treeKey || l.treeLines >= kTreeLineLimit) {
				return;
			}
			l.treeKey = a_key;
			++l.treeLines;
			Write(a_line);
		};

		const auto& rootPath = l.paths[0];
		const auto& comPath = l.paths[1];
		if (!rootPath.found || !comPath.found) {
			say("missing", "lift tree: the flattened tree isn't read: Root or COM wasn't found");
			return true;
		}
		const auto known = l.classes.find(rootPath.vtable);
		const auto rootClass = known != l.classes.end() ? known->second.name : std::string{ "(a class not read)" };
		if (rootClass != kTreeClass) {
			say("class " + rootClass, std::format("lift tree: the flattened tree isn't read: Root is a {}, not a BSFlattenedBoneTree", rootClass));
			return true;
		}

		std::int32_t   count = 0;
		std::int32_t   expanded = 0;
		std::uintptr_t bones = 0;
		if (ReadTreeHeader(rootPath.node, count, expanded, bones) == ReadResult::kFault) {
			LiftOff(std::format("a read of the flattened tree's header faulted: {}", FaultText()));
			return false;
		}
		if (count < 1 || count > kTreeBoneLimit || bones == 0) {
			say(std::format("misread {} {}", count, expanded), std::format("lift tree: the flattened tree isn't read: its header reads {} bones ({} expanded), their entries at 0x{:X}, so it was misread", count, expanded, bones));
			return true;
		}

		std::string  listed;
		std::int32_t rootEntry = -1;
		std::int32_t comEntry = -1;
		BoneRaw      rootBone;
		BoneRaw      comBone;
		for (std::int32_t i = 0; i < count; ++i) {
			BoneRaw bone;
			if (ReadBone(bones, static_cast<std::uint32_t>(i), bone) == ReadResult::kFault) {
				LiftOff(std::format("a read of the flattened tree's entry #{} faulted: {}", i, FaultText()));
				return false;
			}
			const bool isRoot = bone.node == rootPath.node;
			const bool isCom = bone.node == comPath.node;
			if (isRoot && rootEntry < 0) {
				rootEntry = i;
				rootBone = bone;
			}
			if (isCom && comEntry < 0) {
				comEntry = i;
				comBone = bone;
			}
			if (i < kTreeListed) {
				listed += std::format("{}#{} \"{}\", parent {}{}", i == 0 ? "" : ", ", i, bone.name, bone.parent, isRoot ? " (Root's node)" : isCom ? " (COM's node)" : "");
			}
		}

		const bool rootNamed = rootEntry < 0 || ::_stricmp(rootBone.name, "Root") == 0;
		const bool comNamed = comEntry >= 0 && ::_stricmp(comBone.name, "COM") == 0;
		const bool trusted = rootNamed && comNamed;
		const auto& com = a_raws[1];
		const auto  comText = comEntry >= 0 ? std::format("COM's entry: local ({:.2f}, {:.2f}, {:.2f}) against its node's ({:.2f}, {:.2f}, {:.2f}), world ({:.2f}, {:.2f}, {:.2f}) against its node's ({:.2f}, {:.2f}, {:.2f})",
			comBone.local[0], comBone.local[1], comBone.local[2], com.localX, com.localY, com.localZ, comBone.world[0], comBone.world[1], comBone.world[2], com.worldX, com.worldY, com.worldZ) : std::string{ "no entry's node is COM's" };
		const auto entryText = [](std::int32_t a_entry) { return a_entry >= 0 ? std::format("#{}", a_entry) : std::string{ "none" }; };
		say(std::format("{} {} {} {} {}", count, expanded, rootEntry, comEntry, trusted),
			std::format("lift tree: the flattened tree at Root: {} bones ({} expanded); {}{}; the entry whose node is Root's: {}; COM's: {}; {}; {}",
				count, expanded, listed, count > kTreeListed ? std::format(", and {} more", count - kTreeListed) : std::string{}, entryText(rootEntry), entryText(comEntry), comText,
				trusted ? "its layout is trusted, and its entries for Root and COM are read on each pass of the watch" : "its layout isn't trusted (an entry's name doesn't match its node), so its entries aren't read"));

		l.treeTrusted = trusted;
		l.treeCount = count;
		l.treeBones = bones;
		l.treeRootEntry = rootEntry;
		l.treeComEntry = comEntry;
		return true;
	}

	// 0.3.6, each pass of the watch: with the tree's layout trusted, its header read again, and
	// its entries for Root and COM, each checked to still name its node. A header that changed, or
	// an entry that no longer names its node, puts the check due again on the next pass. Reads
	// only. False only if a read faulted and the test went off.
	[[nodiscard]] bool TreeWatch(const std::array<NodeRaw, 3>& a_raws)
	{
		auto& l = g_lift;
		if (!l.treeChecked) {
			return TreeCheck(a_raws);
		}
		if (!l.treeTrusted) {
			return true;
		}
		std::int32_t   count = 0;
		std::int32_t   expanded = 0;
		std::uintptr_t bones = 0;
		if (ReadTreeHeader(l.paths[0].node, count, expanded, bones) == ReadResult::kFault) {
			LiftOff(std::format("a read of the flattened tree's header faulted: {}", FaultText()));
			return false;
		}
		if (count != l.treeCount || bones != l.treeBones || l.treeComEntry < 0 || l.treeComEntry >= count) {
			++l.treeMismatches;
			l.treeChecked = false;
			return true;
		}
		BoneRaw com;
		if (ReadBone(bones, static_cast<std::uint32_t>(l.treeComEntry), com) == ReadResult::kFault) {
			LiftOff(std::format("a read of the flattened tree's entry for COM faulted: {}", FaultText()));
			return false;
		}
		BoneRaw    root;
		const bool haveRoot = l.treeRootEntry >= 0 && l.treeRootEntry < count;
		if (haveRoot && ReadBone(bones, static_cast<std::uint32_t>(l.treeRootEntry), root) == ReadResult::kFault) {
			LiftOff(std::format("a read of the flattened tree's entry for Root faulted: {}", FaultText()));
			return false;
		}
		if (com.node != l.paths[1].node || (haveRoot && root.node != l.paths[0].node)) {
			++l.treeMismatches;
			l.treeChecked = false;
			return true;
		}
		const auto comBits = Bits(com.local[2]);
		const auto rootBits = haveRoot ? Bits(root.local[2]) : 0U;
		if (l.treeHaveLast) {
			if (comBits != l.treeComBits) {
				++l.treeComChanges;
			}
			if (haveRoot && rootBits != l.treeRootBits) {
				++l.treeRootChanges;
			}
		}
		l.treeHaveLast = true;
		l.treeComBits = comBits;
		l.treeRootBits = rootBits;
		l.treeLast = { haveRoot ? root.local[2] : 0.0F, haveRoot ? root.world[2] : 0.0F, com.local[2], com.world[2], a_raws[1].worldZ };
		return true;
	}

	// 0.3.8, each armed pass with her 3D found: her position's span, her movement bits and her
	// camera's state, for the second's line. Reads only. The camera's class is checked once for
	// each camera object; a fault, or another class, stops the camera's read and nothing else.
	// False only if a read of her own state faulted and the test went off.
	[[nodiscard]] bool NoteStance(std::uintptr_t a_player)
	{
		auto& l = g_lift;
		if (std::isfinite(l.position)) {
			l.positionLow = l.stanceHave ? std::min(l.positionLow, l.position) : l.position;
			l.positionHigh = l.stanceHave ? std::max(l.positionHigh, l.position) : l.position;
			l.stanceHave = true;
		}
		std::uint32_t moves = 0;
		if (ReadMoves(a_player, moves) == ReadResult::kFault) {
			LiftOff(std::format("a read of her movement bits faulted: {}", FaultText()));
			return false;
		}
		l.movesHave = true;
		l.movesNow = moves;
		l.movesSeen |= moves;

		l.cameraHave = false;
		if (g_cameraSlot == 0 || l.cameraOff) {
			return true;
		}
		std::uintptr_t camera = 0;
		if (ReadWord(g_cameraSlot, camera) == ReadResult::kFault) {
			l.cameraOff = true;
			Write(std::format("camera: not read again this session: its slot's read faulted: {}", FaultText()));
			return true;
		}
		if (camera == 0) {
			return true;
		}
		if (camera != l.camera) {
			char cameraClass[kClassNameLength]{};
			l.camera = camera;
			l.cameraGood = ReadTypeName(g_image, camera, cameraClass, sizeof(cameraClass)) == TypeRead::kRead && std::string_view{ cameraClass } == kCameraClass;
			Write(l.cameraGood ? std::format("camera: checked, class {}", cameraClass) : std::format("camera: not read: its class reads \"{}\", not {}", cameraClass, kCameraClass));
		}
		if (!l.cameraGood) {
			return true;
		}
		std::uint32_t state = 0;
		const auto    read = ReadCameraState(camera, state);
		if (read == ReadResult::kFault) {
			l.cameraOff = true;
			Write(std::format("camera: not read again this session: its state's read faulted: {}", FaultText()));
			return true;
		}
		l.cameraHave = read == ReadResult::kRead;
		l.cameraState = state;
		return true;
	}

	// Each pass, after the ground's reading. The common path, armed, verifies three short paths,
	// reads three nodes, and writes one height or shifts one subtree; it formats only on a change,
	// a check, a fault, or the second's line.
	void PollLift(std::chrono::steady_clock::time_point a_now)
	{
		auto& l = g_lift;
		if (!g_liftReady) {
			return;
		}
		// A load in progress, or game data gone from ready: nothing is read until it ends, the
		// undo below included (F-13).
		if (g_loading.load(std::memory_order_acquire) || g_dataPaused.load(std::memory_order_acquire)) {
			return;
		}
		// F-10: off after a fault or a misread; any lift comes off on the next pass, once.
		if (l.off) {
			if (l.undoDue) {
				l.undoDue = false;
				StopLift("the lift test went off"sv);
			}
			return;
		}
		// F-5: when the game's data is ready again, the globals are found again before any read
		// through them, and a lift on the old 3D is forgotten.
		if (const auto readies = g_dataReadies.load(std::memory_order_acquire); readies != l.readiesSeen) {
			l.readiesSeen = readies;
			ForgetLift("the game's data was loaded again"sv);
			l.root = 0;
			l.findDue = true;
			l.dumpDue = true;
			std::uintptr_t handler = 0;
			if (ReadWord(g_handlerSlot, handler) == ReadResult::kFault || handler == 0) {
				g_liftReady = false;
				Write("lift test: off for the session: TESDataHandler's slot couldn't be read when the game's data was ready again"sv);
				return;
			}
			FindLiftGlobals(handler);
			if (!g_liftReady) {
				return;
			}
		}
		// After a load or a new game, her 3D is rebuilt: a lift on the old one is forgotten, the
		// candidates are walked for again, and the test holds until a kit sets a global (S-1).
		if (const auto restarts = g_restarts.load(std::memory_order_acquire); restarts != l.restartsSeen) {
			l.restartsSeen = restarts;
			ForgetLift("a load or a new game"sv);
			l.root = 0;
			l.findDue = true;
			l.dumpDue = true;
			l.held = true;
			l.heldCaptured = false;
		}

		float node = 0.0F;
		float height = 0.0F;
		float mode = 0.0F;
		if (ReadLiftGlobals(node, height, mode) == ReadResult::kFault) {
			LiftOff(std::format("a read of its globals faulted: {}", FaultText()));
			return;
		}
		// S-1: a save holds the globals as they were set, so after a load the test stays disarmed
		// until a kit changes one (LX0, then the step's kit). A refused base (F-6) holds the same
		// way.
		const std::array<std::uint32_t, 3> globalBits{ Bits(node), Bits(height), Bits(mode) };
		if (l.held) {
			if (!l.heldCaptured) {
				l.heldCaptured = true;
				l.heldBits = globalBits;
				if (node == 0.0F) {
					l.held = false;
				} else {
					Write(std::format("lift test: held after the load: the save holds node {}, height {}, mode {}; nothing is lifted until a kit sets a global (LX0, then the step's kit)", node, height, mode));
				}
			} else if (globalBits != l.heldBits) {
				l.held = false;
				Write("lift test: a global was set: the hold after the load is off"sv);
			}
		}
		if (l.refusedBase && globalBits != l.refusedBits) {
			l.refusedBase = false;
			Write("lift test: a global was set: the refusal is off"sv);
		}

		LiftChoice    choice = LiftChoice::kOff;
		float         lift = 0.0F;
		std::uint32_t modeNow = 1;
		TakeGlobals(node, height, mode, choice, lift, modeNow);
		if (l.held || l.refusedBase) {
			choice = LiftChoice::kOff;
		}
		if (choice == LiftChoice::kOff && !l.armed && !l.applied && !l.staleValid) {
			return;
		}

		// Her 3D's root. A new one means a new 3D: a lift on the old one is forgotten, and the
		// candidates are walked for again.
		std::uintptr_t player = 0;
		if (ReadWord(g_playerSlot, player) == ReadResult::kFault) {
			LiftOff(std::format("a read of PlayerCharacter's singleton slot faulted: {}", FaultText()));
			return;
		}
		std::uintptr_t root = 0;
		const auto     scene = player != 0 ? ReadScene(player, root, l.position) : ReadResult::kNoChain;
		if (scene == ReadResult::kFault) {
			LiftOff(std::format("a read of her 3D's root faulted: {}", FaultText()));
			return;
		}
		const bool haveRoot = scene == ReadResult::kRead;
		if (haveRoot && root != l.root) {
			if (l.root != 0) {
				Write("lift test: her 3D's root changed: the candidates are walked for again"sv);
			}
			ForgetLift("her 3D's root changed"sv);
			l.root = root;
			l.findDue = true;
			l.dumpDue = true;
		}

		// Disarmed: the lift comes off; a lift forgotten earlier is looked for by a quiet walk, and
		// taken off on a later pass if it's found (F-4).
		if (choice == LiftChoice::kOff) {
			if (l.armed) {
				l.armed = false;
				g_reading.liftArmed = false;
				l.secondStarted = false;
				ResetSecond();
				Write(std::format("lift test: disarmed ({}): only the three globals are read, and nothing is written, once any lift is off", l.held ? "held after a load" : l.refusedBase ? "a value was refused" : "DMT_Lift1_Node is 0"));
			}
			if (l.applied) {
				if (haveRoot) {
					static_cast<void>(RemoveLift("the test is disarmed"sv));
				} else {
					ForgetLift("the test was disarmed while she had no 3D"sv);
				}
				return;
			}
			if (l.staleValid && haveRoot && FindCandidates(root, true)) {
				static_cast<void>(ResumeStale());
			}
			return;
		}
		if (!l.armed || choice != l.choice || Bits(lift) != Bits(l.height) || modeNow != l.mode) {
			Write(std::format("lift test: {}: node {}, height {:.2f}, {}", l.armed ? "now" : "armed", kLiftNames[static_cast<std::size_t>(choice) - 1], lift, ModeText(modeNow)));
			l.armed = true;
			g_reading.liftArmed = true;
			l.choice = choice;
			l.height = lift;
			l.mode = modeNow;
		}
		++l.passes;
		if (haveRoot && !NoteStance(player)) {
			return;
		}
		LogLiftSecond(a_now);
		if (!haveRoot) {
			++l.noScene;
			return;
		}

		// The candidates' paths, checked on every pass. A walk is due after a load or on a new 3D,
		// at once when a path fails, and once a second while a candidate stays missing. Nothing is
		// written on a pass that walks (F-8).
		for (std::size_t n = 0; n < l.paths.size(); ++n) {
			auto& path = l.paths[n];
			if (!path.found) {
				continue;
			}
			const auto verified = VerifyPath(root, path);
			if (verified == ReadResult::kFault) {
				LiftOff(std::format("a read along {}'s path faulted: {}", kLiftNames[n], FaultText()));
				return;
			}
			if (verified == ReadResult::kRead) {
				continue;
			}
			l.findDue = true;
			if (l.applied && static_cast<std::size_t>(l.appliedChoice) - 1 == n) {
				ForgetLift("its path from her 3D's root failed"sv);
			}
			path.found = false;
		}
		const bool missing = std::ranges::any_of(l.paths, [](const LiftPath& a_path) { return !a_path.found; });
		if (l.findDue || (missing && a_now - l.lastFind >= std::chrono::seconds(1))) {
			l.findDue = false;
			l.lastFind = a_now;
			if (!FindCandidates(root, false)) {
				return;
			}
			if (l.applied && !IsAppliedNode(l.paths[static_cast<std::size_t>(l.appliedChoice) - 1])) {
				ForgetLift("the walk found no node, or another node, by its name"sv);
			}
			static_cast<void>(ResumeStale());
			return;
		}

		// The watch: each candidate's local height, and whether it changed since the last pass.
		// The node lifted by mode 1 counts as changed only when its height isn't the one written.
		const auto             chosen = static_cast<std::size_t>(l.choice) - 1;
		std::array<NodeRaw, 3> raws{};
		for (std::size_t n = 0; n < l.paths.size(); ++n) {
			auto& path = l.paths[n];
			if (!path.found) {
				continue;
			}
			if (ReadNode(path.node, raws[n]) == ReadResult::kFault) {
				LiftOff(std::format("a read of {} faulted: {}", kLiftNames[n], FaultText()));
				return;
			}
			const auto bits = Bits(raws[n].localZ);
			const bool ours = l.applied && l.appliedMode == 1 && static_cast<std::size_t>(l.appliedChoice) - 1 == n;
			if (ours ? bits != l.writtenBits : (path.haveLast && bits != path.lastBits)) {
				++path.changes;
			}
			path.haveLast = true;
			path.lastBits = bits;
			path.lastZ = raws[n].localZ;
		}

		// 0.3.6: the flattened tree's own entries for Root and COM, beside their nodes. Reads only.
		if (!TreeWatch(raws)) {
			return;
		}

		// 0.3.6, by the hub's 427: her feet's heights above her position. Each found foot's path
		// is checked first, as the candidates' are; a path that fails leaves that foot unread
		// until the next walk. Reads only.
		for (std::size_t f = 0; f < l.feet.size(); ++f) {
			auto& foot = l.feet[f];
			if (!foot.found) {
				continue;
			}
			const auto verified = VerifyPath(root, foot);
			if (verified == ReadResult::kFault) {
				LiftOff(std::format("a read along {}'s path faulted: {}", kFootNames[f], FaultText()));
				return;
			}
			if (verified != ReadResult::kRead) {
				foot.found = false;
				++l.footLost;
				continue;
			}
			std::uintptr_t       vtable = 0;
			std::array<float, 3> world{};
			if (ReadWorld(foot.node, vtable, world) == ReadResult::kFault) {
				LiftOff(std::format("a read of {} faulted: {}", kFootNames[f], FaultText()));
				return;
			}
			const float above = world[2] - l.position;
			if (!std::isfinite(above)) {
				continue;
			}
			l.footNow[f] = above;
			if (!l.footHave[f] || above < l.footLow[f]) {
				l.footLow[f] = above;
			}
			l.footHave[f] = true;
		}

		// A new node, a new means or a height of 0 takes the lift off; a new lift waits for the
		// next pass.
		if (l.applied && (l.appliedChoice != l.choice || l.appliedMode != l.mode || l.height == 0.0F)) {
			static_cast<void>(RemoveLift(l.height == 0.0F ? "the height is 0"sv : "the node or the means changed"sv));
			return;
		}
		if (l.height == 0.0F || !l.paths[chosen].found) {
			return;
		}
		const auto& path = l.paths[chosen];
		const auto& raw = raws[chosen];

		if (l.mode == 1) {
			// Did the world the engine built since the last write carry the lift? The node's
			// height above its parent, against the height the written local translation gives.
			// F-7, kept (the hub's 399): the library at 15f504e multiplies a matrix by a point
			// row by row (src/RE/NetImmerse/NiMatrix3.cpp, lines 77 to 83), so a local
			// translation's world height is the parent's third row dotted with it, and the world
			// direction of local up, in the world shifts below, is the parent's third column.
			if (l.applied && raw.hasParent) {
				const auto expected = raw.parentScale * (raw.parentRow2[0] * raw.localX + raw.parentRow2[1] * raw.localY + raw.parentRow2[2] * l.written);
				++l.checkedCarry;
				if (std::fabs((raw.worldZ - raw.parentWorldZ) - expected) <= kWorldTolerance) {
					++l.carried;
				}
			}
			// F-12: a base that isn't a finite number is refused like a climbing one (F-6).
			if (!std::isfinite(raw.localZ)) {
				Write(std::format("lift: refused on {}: its local height isn't a finite number; disarmed until a kit sets a global", kLiftNames[chosen]));
				l.refusedBase = true;
				l.refusedBits = globalBits;
				static_cast<void>(RemoveLift("its base was refused"sv));
				return;
			}
			const auto bits = Bits(raw.localZ);
			if (!l.applied) {
				l.base = raw.localZ;
				l.firstBase = l.base;
				l.climbs = 0;
			} else if (bits != l.writtenBits) {
				// F-6: a base taken again mustn't climb by the lift pass after pass, nor wander
				// far from the first one seen; either way it's refused, and the lift comes off.
				++l.overwritten;
				const float found = raw.localZ;
				l.climbs = std::fabs(l.height) > kWorldTolerance && std::fabs((found - l.base) - l.height) <= kClimbShare * std::fabs(l.height) ? l.climbs + 1 : 0;
				if (l.climbs >= kClimbPasses || std::fabs(found - l.firstBase) > kBaseWander) {
					Write(std::format("lift: refused on {}: its base went from {:.2f} (first seen {:.2f}) to {:.2f}, {}; disarmed until a kit sets a global", kLiftNames[chosen], l.base, l.firstBase, found, l.climbs >= kClimbPasses ? std::format("climbing by the lift {} passes running", l.climbs) : std::format("more than {} units from the first", kBaseWander)));
					l.refusedBase = true;
					l.refusedBits = globalBits;
					static_cast<void>(RemoveLift("its base was refused"sv));
					return;
				}
				l.base = found;
			} else if (Bits(l.appliedHeight) == Bits(l.height)) {
				return;  // still as written
			}
			const float target = l.base + l.height;
			// F-12: the value written is a finite number, within the lift's limit of its base.
			if (!std::isfinite(target) || std::fabs(target - l.base) > kLiftLimit) {
				Write(std::format("lift: refused on {}: the height to write isn't a finite number within {} units of its base; disarmed until a kit sets a global", kLiftNames[chosen], kLiftLimit));
				l.refusedBase = true;
				l.refusedBits = globalBits;
				static_cast<void>(RemoveLift("the height to write was refused"sv));
				return;
			}
			// F-8: the path once more, just before the write.
			const auto again = VerifyPath(root, path);
			if (again != ReadResult::kRead) {
				if (again == ReadResult::kFault) {
					LiftOff(std::format("a read along {}'s path faulted: {}", kLiftNames[chosen], FaultText()));
				} else {
					l.findDue = true;
				}
				return;
			}
			if (WriteLocalZ(path.node, target) == ReadResult::kFault) {
				LiftOff(std::format("the write of {}'s height faulted: {}", kLiftNames[chosen], FaultText()));
				return;
			}
			if (!l.applied) {
				Write(std::format("lift: applied to {} by {}: base {:.2f}, written {:.2f}", kLiftNames[chosen], ModeText(1), l.base, target));
			}
			++l.writes;
			l.applied = true;
			l.appliedChoice = l.choice;
			l.appliedMode = 1;
			l.appliedNode = path.node;
			l.appliedVtable = path.vtable;
			l.appliedNameEntry = path.nameEntry;
			l.appliedHeight = l.height;
			l.written = target;
			l.writtenBits = Bits(target);
			return;
		}

		// 0.3.8: mode 4 leaves COM's branch out, so it waits until the walk has found COM.
		if (l.mode == 4 && !l.paths[1].found) {
			return;
		}

		// Modes 2 to 4: the shift is the lift carried through the parent's world rotation and scale.
		std::array<float, 3> shift{};
		for (std::size_t k = 0; k < 3; ++k) {
			shift[k] = raw.hasParent ? raw.parentScale * l.height * raw.parentColumn2[k] : (k == 2 ? l.height : 0.0F);
		}
		// F-12: the shift itself, not only the height, is a finite vector no longer than the
		// lift's limit; otherwise it's refused like a climbing base (F-6).
		const float length = std::sqrt(shift[0] * shift[0] + shift[1] * shift[1] + shift[2] * shift[2]);
		if (!std::isfinite(length) || length > kLiftLimit) {
			Write(std::format("lift: refused on {}: the shift ({}, {}, {}) isn't a finite vector within {} units; disarmed until a kit sets a global", kLiftNames[chosen], shift[0], shift[1], shift[2], kLiftLimit));
			l.refusedBase = true;
			l.refusedBits = globalBits;
			static_cast<void>(RemoveLift("its shift was refused"sv));
			return;
		}
		// F-8: the path once more, just before the shift.
		const auto again = VerifyPath(root, path);
		if (again != ReadResult::kRead) {
			if (again == ReadResult::kFault) {
				LiftOff(std::format("a read along {}'s path faulted: {}", kLiftNames[chosen], FaultText()));
			} else {
				l.findDue = true;
			}
			return;
		}
		if (!l.applied) {
			Write(std::format("lift: applied to {} by {}: the shift ({:.2f}, {:.2f}, {:.2f}){}", kLiftNames[chosen], ModeText(l.mode), shift[0], shift[1], shift[2], l.shifted.empty() ? "" : std::format(", over {} records kept from before", l.shifted.size())));
		}
		std::uint64_t undone = 0;
		if (!ShiftWorld(path.node, shift, false, undone, l.mode)) {
			return;
		}
		l.applied = true;
		l.appliedChoice = l.choice;
		l.appliedMode = l.mode;
		l.appliedNode = path.node;
		l.appliedVtable = path.vtable;
		l.appliedNameEntry = path.nameEntry;
		l.appliedHeight = l.height;
	}

	// The ground's reading, each pass. The common path reads, compares and counts: it doesn't
	// allocate, lock or format. Formatting happens only on a change, a check, a fault or the
	// minute's line.
	// 0.3.6, each pass after the support fields: what this pass saw of her controller's center
	// offset, for the second's and the minute's lines; and, after each controller check, one line
	// with the first values read. Nothing is written to the game.
	void WatchCenter(const CenterRaw& a_raw)
	{
		auto&      c = g_center;
		const auto bits = Bits(a_raw.center);
		const bool changed = c.have && bits != c.lastBits;
		for (auto* span : { std::addressof(c.second), std::addressof(c.minute) }) {
			if (changed) {
				++span->changes;
			}
			if (!std::isfinite(a_raw.center)) {
				++span->notFinite;
				continue;
			}
			if (!span->have) {
				span->have = true;
				span->low = a_raw.center;
				span->high = a_raw.center;
			} else {
				span->low = std::min(span->low, a_raw.center);
				span->high = std::max(span->high, a_raw.center);
			}
		}
		c.have = true;
		c.lastBits = bits;
		c.last = a_raw;
		if (c.logDue) {
			c.logDue = false;
			if (MinuteAllows()) {
				Write(std::format("controller: its center offset reads {:.4f} (bits 0x{:08X}); her scale {:.4f}, actor height {:.4f}, the capsule's radius {:.4f} and height {:.4f}; read only, nothing written",
					a_raw.center, bits, a_raw.scale, a_raw.actorHeight, a_raw.radius, a_raw.height));
			}
		}
	}

	void PollGround(std::chrono::steady_clock::time_point a_now)
	{
		auto& r = g_reading;
		if (!r.runningLogged) {
			r.runningLogged = true;
			Write("frame task: running; it reads once each pass of the Script Extender's task queue"sv);
		}
		LogMinute(a_now);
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
			g_center.have = false;  // 0.3.6: a new controller's first read counts no change
			g_center.logDue = true;
			if (MinuteAllows()) {
				Write(std::format("controller: checked, class {}, at 0x{:X}", name, controller));
			}
		}

		Sample sample;
		if (ReadSupport(player, controller, sample) == ReadResult::kFault) {
			GoIdle(std::format("a read of her controller's support fields faulted: {}", FaultText()));
			return;
		}

		// 0.3.6: her controller's center offset, on every pass, on the ground or off it.
		CenterRaw center;
		if (ReadCenter(controller, center) == ReadResult::kFault) {
			GoIdle(std::format("a read of her controller's center offset faulted: {}", FaultText()));
			return;
		}
		WatchCenter(center);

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
	}

	// Each pass of the Script Extender's task queue, on the thread that runs it: the ground's
	// reading, then the lift test's.
	void Poll() noexcept
	{
		if (g_idle.load(std::memory_order_acquire)) {
			StopLiftAtIdle();  // F-3: once, any lift off first
			return;
		}
		try {
			const auto now = std::chrono::steady_clock::now();
			PollGround(now);
			if (!g_idle.load(std::memory_order_acquire)) {
				PollLift(now);
			}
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
	// the lift test's globals, and the frame task.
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
			g_handlerSlot = *handlerSlot;
			// 0.3.8: for the lift test's log alone; ResolveSlot has logged a problem, if any.
			std::string cameraProblem;
			g_cameraSlot = ResolveSlot(database, kCameraSlot, cameraProblem).value_or(0);
			FindLiftGlobals(handler);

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
			if (g_dataPaused.load(std::memory_order_acquire)) {
				// F-5: counted before the pause ends, so the pass that sees it over sees the count.
				g_dataReadies.fetch_add(1, std::memory_order_acq_rel);
				g_dataPaused.store(false, std::memory_order_release);
				Write("game data: ready again; the reading resumes, with the map it has, and the lift test finds its globals again"sv);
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

#include "Memory.h"

#include <excpt.h>

#include <algorithm>
#include <atomic>
#include <format>
#include <vector>

// Two of Windows' own calls. The library has them in a namespace of its own, and the tests have no
// library, so they're declared here.
extern "C" {
__declspec(dllimport) std::size_t __stdcall VirtualQuery(const void*, void*, std::size_t);
__declspec(dllimport) int __stdcall         VirtualProtect(void*, std::size_t, unsigned long, unsigned long*);
}

namespace Memory
{
	namespace
	{
		constexpr unsigned long kAccessViolation = 0xC0000005UL;  // STATUS_ACCESS_VIOLATION
		constexpr unsigned long kInPageError = 0xC0000006UL;      // STATUS_IN_PAGE_ERROR
		constexpr unsigned long kGuardPage = 0x80000001UL;        // STATUS_GUARD_PAGE_VIOLATION
		constexpr Address       kLowest = 0x10000;                // nothing lives below this on Windows

		// Past these, a number is a misread and nothing more is read by it.
		constexpr std::uint32_t kMostBases = 64;
		constexpr std::size_t   kTypeNameLength = 96;
		constexpr std::size_t   kNameLength = 63;

		thread_local unsigned long t_faultCode = 0;       // the last fault this thread caught
		std::atomic<bool>          g_unguarded{ false };  // whether a page was left without its guard, by any of them

		// What Windows says of a fault: the first of an EXCEPTION_RECORD, which EXCEPTION_POINTERS points at.
		struct Fault
		{
			std::uint32_t code;
			std::uint32_t flags;
			const void*   next;
			const void*   where;
			std::uint32_t count;     // of the numbers that follow
			Address       kind;      // of a bad access: what it was,
			Address       touched;   // and the address
		};
		static_assert(offsetof(Fault, kind) == 0x20);

		// And of a page: a MEMORY_BASIC_INFORMATION.
		struct Page
		{
			void*         base;
			void*         allocation;
			std::uint32_t allocatedAs;
			std::uint32_t partition;
			std::size_t   size;
			std::uint32_t state;
			std::uint32_t protection;
			std::uint32_t type;
		};
		static_assert(sizeof(Page) == 0x30);

		// Windows takes a guard page's guard off as something touches it. That page may be the end of
		// another thread's stack, which could then never grow again, and that thread would crash later,
		// far from here. So the guard goes back on at once. False if it couldn't.
		[[nodiscard]] bool GuardAgain(Address a_touched) noexcept
		{
			constexpr std::uint32_t kCommitted = 0x1000;  // MEM_COMMIT
			constexpr unsigned long kGuarded = 0x100;     // PAGE_GUARD
			constexpr Address       kPageBytes = 0x1000;
			const auto              page = reinterpret_cast<void*>(a_touched & ~(kPageBytes - 1));
			Page                    its{};
			unsigned long           before = 0;
			if (VirtualQuery(page, &its, sizeof(its)) == 0 || its.state != kCommitted) {
				return false;
			}
			return (its.protection & kGuarded) != 0 || VirtualProtect(page, kPageBytes, its.protection | kGuarded, &before) != 0;
		}

		int FaultFilter(const void* a_pointers, Address a_at, std::size_t a_count) noexcept { return Filter(a_pointers, t_faultCode, a_at, a_count); }

		// The work inside each guard is a call of its own, since some compilers guard only calls.
		__declspec(noinline) void CopyRaw(const volatile std::uint8_t* a_from, std::uint8_t* a_to, std::size_t a_count)
		{
			for (std::size_t i = 0; i < a_count; ++i) {
				a_to[i] = a_from[i];
			}
		}

		// A word at a time where it can be, so that a pointer or a number is never half old, half new.
		__declspec(noinline) void CopyWords(const volatile std::uint32_t* a_from, std::uint32_t* a_to, std::size_t a_count)
		{
			for (std::size_t i = 0; i < a_count; ++i) {
				a_to[i] = a_from[i];
			}
		}

		__declspec(noinline) void CopyLongWords(const volatile std::uint64_t* a_from, std::uint64_t* a_to, std::size_t a_count)
		{
			for (std::size_t i = 0; i < a_count; ++i) {
				a_to[i] = a_from[i];
			}
		}

		__declspec(noinline) void CopyAny(Address a_from, void* a_to, std::size_t a_count)
		{
			const auto all = a_from | reinterpret_cast<Address>(a_to) | a_count;
			if ((all & 7) == 0) {
				CopyLongWords(reinterpret_cast<const volatile std::uint64_t*>(a_from), static_cast<std::uint64_t*>(a_to), a_count / 8);
			} else if ((all & 3) == 0) {
				CopyWords(reinterpret_cast<const volatile std::uint32_t*>(a_from), static_cast<std::uint32_t*>(a_to), a_count / 4);
			} else {
				CopyRaw(reinterpret_cast<const volatile std::uint8_t*>(a_from), static_cast<std::uint8_t*>(a_to), a_count);
			}
		}

		__declspec(noinline) void StoreRaw(volatile float* a_to, float a_value) { *a_to = a_value; }

		// ".?AVBSFadeNode@@" to "BSFadeNode": the letter before the name only tells a class from a struct.
		[[nodiscard]] std::string Plain(std::string_view a_decorated)
		{
			if (a_decorated.size() > 6 && a_decorated.starts_with(".?A") && a_decorated.ends_with("@@")) {
				return std::string{ a_decorated.substr(4, a_decorated.size() - 6) };
			}
			return std::string{ a_decorated };
		}
	}

	int Filter(const void* a_pointers, unsigned long& a_code, Address a_at, std::size_t a_count) noexcept
	{
		const auto& fault = **static_cast<const Fault* const*>(a_pointers);
		if (fault.code != kAccessViolation && fault.code != kInPageError && fault.code != kGuardPage) {
			return EXCEPTION_CONTINUE_SEARCH;
		}
		a_code = fault.code;
		if (fault.code == kGuardPage) {
			const bool ours = fault.count >= 2 && fault.touched >= a_at && fault.touched - a_at < a_count;
			if (!ours || !GuardAgain(fault.touched)) {
				g_unguarded.store(true, std::memory_order_release);
			}
		}
		return EXCEPTION_EXECUTE_HANDLER;
	}

	bool Unguarded() noexcept { return g_unguarded.exchange(false, std::memory_order_acq_rel); }

	std::optional<std::int32_t> Class::Where(std::string_view a_part) const
	{
		const auto part = std::ranges::find(parts, a_part, &std::pair<std::string, std::int32_t>::first);
		return part == parts.end() ? std::nullopt : std::optional{ part->second };
	}

	bool Copy(Address a_from, void* a_to, std::size_t a_count)
	{
		__try {
			CopyAny(a_from, a_to, a_count);
			return true;
		} __except (FaultFilter(GetExceptionInformation(), a_from, a_count)) {
			return false;
		}
	}

	bool Store(Address a_to, float a_value)
	{
		if (a_to < kLowest || (a_to & 3) != 0) {
			return false;
		}
		__try {
			StoreRaw(reinterpret_cast<volatile float*>(a_to), a_value);
			return true;
		} __except (FaultFilter(GetExceptionInformation(), a_to, sizeof(a_value))) {
			return false;
		}
	}

	bool Reader::Load(Address a_from, void* a_to, std::size_t a_count, std::string_view a_what)
	{
		if (a_from >= kLowest && Copy(a_from, a_to, a_count)) {
			return true;
		}
		if (fault.empty()) {
			fault = a_from < kLowest ? std::format("the address of {} reads as 0x{:X}", a_what, a_from) : std::format("a read of {} faulted (0x{:08X})", a_what, t_faultCode);
		}
		return false;
	}

	// A name's string-pool entry holds its text, or points on to the entry that does.
	std::string Reader::NameAt(Address a_entry)
	{
		constexpr std::uint16_t kPointsOn = 1U << 14;
		constexpr std::uint16_t kWide = 1U << 15;
		Block<0x18>             entry;
		for (int hop = 0; a_entry != 0 && hop < 8; ++hop) {
			if (!Load(a_entry, entry, "a name's entry")) {
				return {};
			}
			if ((entry.At<std::uint16_t>(0x08) & kPointsOn) == 0) {
				break;
			}
			a_entry = entry.At<Address>(0x10);
		}
		if (a_entry == 0 || (entry.At<std::uint16_t>(0x08) & (kPointsOn | kWide)) != 0) {
			return {};
		}
		std::string text(std::min<std::size_t>(entry.At<std::uint32_t>(0x10), kNameLength), '\0');
		if (!text.empty() && !Load(a_entry + 0x18, text.data(), text.size(), "a name")) {
			return {};
		}
		std::ranges::replace_if(text, [](char a_letter) { return a_letter < ' ' || a_letter > '~' || a_letter == '"'; }, '?');
		return text;
	}

	std::string Reader::TypeName(const Image& a_image, std::uint32_t a_offset)
	{
		const auto                        descriptor = a_image.base + a_offset;
		std::array<char, kTypeNameLength> name{};
		if (!a_image.data.Holds(descriptor, 16 + name.size()) || !Load(descriptor + 16, name.data(), name.size(), "a class's name")) {
			return {};
		}
		name.back() = '\0';
		return Plain(name.data());
	}

	// A class by its type record, in Microsoft's x64 layout: the word before the vtable's first
	// entry points at the complete object locator, which gives the type descriptor and the list of
	// bases. Every step must lie in the game's own sections. A record that doesn't read leaves the
	// class with no name, and nothing of that class is used.
	Class Reader::ReadClass(const Image& a_image, Address a_vtable)
	{
		Class       result;
		Address     locatorAt = 0;
		Block<0x18> locator;
		if (a_vtable < sizeof(Address) || !a_image.readOnly.Holds(a_vtable - sizeof(Address), sizeof(Address)) || !Load(a_vtable - sizeof(Address), locatorAt, "a class's record")) {
			return result;
		}
		if (!a_image.readOnly.Holds(locatorAt, 0x18) || !Load(locatorAt, locator, "a class's record")) {
			return result;
		}
		if (locator.At<std::uint32_t>(0x00) != 1 || a_image.base + locator.At<std::uint32_t>(0x14) != locatorAt) {
			return result;
		}
		const auto  hierarchyAt = a_image.base + locator.At<std::uint32_t>(0x10);
		Block<0x10> hierarchy;
		if (!a_image.readOnly.Holds(hierarchyAt, 0x10) || !Load(hierarchyAt, hierarchy, "a class's bases")) {
			return result;
		}
		const auto count = hierarchy.At<std::uint32_t>(0x08);
		const auto basesAt = a_image.base + hierarchy.At<std::uint32_t>(0x0C);
		if (count == 0 || count > kMostBases || !a_image.readOnly.Holds(basesAt, count * sizeof(std::uint32_t))) {
			return result;
		}
		result.within = locator.At<std::int32_t>(0x04);
		std::vector<std::uint32_t> bases(count);
		if (!Load(basesAt, bases.data(), count * sizeof(std::uint32_t), "a class's bases")) {
			return result;
		}
		for (const auto offset : bases) {
			// The base's type, how many bases it has itself, and where it begins; then -1, unless it's a
			// virtual base, which begins where a table says.
			Block<0x10> base;
			if (!a_image.readOnly.Holds(a_image.base + offset, 0x10) || !Load(a_image.base + offset, base, "a class's base")) {
				return result;
			}
			auto       name = TypeName(a_image, base.At<std::uint32_t>(0x00));
			const auto where = base.At<std::int32_t>(0x08);
			const bool here = where == result.within;  // a pointer to another part of it isn't one to this
			result.object |= here && name == "NiAVObject";
			result.node |= here && name == "NiNode";
			result.form |= here && name == "TESForm";
			if (base.At<std::int32_t>(0x0C) == -1) {
				result.parts.emplace_back(std::move(name), where);
			}
		}
		result.name = TypeName(a_image, locator.At<std::uint32_t>(0x0C));
		if (result.within != 0 && !result.name.empty()) {
			result.name += std::format("+{:X}", result.within);
		}
		return result;
	}

	const Class& Reader::ClassAt(const Image& a_image, Address a_object)
	{
		static const Class none;
		Address            vtable = 0;
		if (!Load(a_object, vtable, "an object")) {
			return none;
		}
		if (const auto known = classes.find(vtable); known != classes.end()) {
			return known->second;
		}
		// Only one with a name is kept, so there are never more than the game has classes.
		auto its = ReadClass(a_image, vtable);
		return its.name.empty() ? none : classes.emplace(vtable, std::move(its)).first->second;
	}
}

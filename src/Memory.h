#pragma once

// Reads of the game's memory, each one guarded: a wrong pointer comes back as a named fault, not
// as a crash. And one write, of a single number, guarded the same way.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Memory
{
	using Address = std::uintptr_t;

	// A stretch of the game's image.
	struct Section
	{
		Address     start{ 0 };
		std::size_t size{ 0 };

		[[nodiscard]] bool Holds(Address a_address, std::size_t a_length) const noexcept
		{
			return size != 0 && a_length <= size && a_address >= start && a_address - start <= size - a_length;
		}
	};

	// The parts of the image that a class's record must lie in.
	struct Image
	{
		Address base{ 0 };
		Section readOnly;  // its .rdata
		Section data;      // its .data
	};

	// A copy of N of the game's bytes, with room for whole eights. It lies as the game's own does, so that
	// a pointer or a number in it is copied in one piece.
	template <std::size_t N>
	struct Block
	{
		alignas(8) std::array<std::byte, (N + 7) / 8 * 8> bytes{};

		template <class T>
		[[nodiscard]] T At(std::size_t a_offset) const noexcept
		{
			T value{};
			std::memcpy(&value, bytes.data() + a_offset, sizeof(T));
			return value;
		}
	};

	// A class, by its type record in the game's image. An object is made of parts, and an address may
	// lead to one that begins further in: then the name says so, and "TESNPC+148" is no TESNPC.
	struct Class
	{
		std::string  name;             // plain: "NiNode", not ".?AVNiNode@@"; empty if it couldn't be read
		std::int32_t within{ 0 };      // how far into the object the address is: 0 at its start
		bool         object{ false };  // it's an NiAVObject, or made from one
		bool         node{ false };    // the same for NiNode
		bool         form{ false };    // and for TESForm

		// Where each class it's made of begins in it, as the game's own record has it.
		std::vector<std::pair<std::string, std::int32_t>> parts;
		[[nodiscard]] std::optional<std::int32_t>         Where(std::string_view a_part) const;
	};

	// For whoever catches faults: whether one is a bad address, which is caught, or anything else, which
	// goes on to the game's own handlers. a_pointers is what GetExceptionInformation gives, and a_code gets
	// Windows' word for the fault. a_at and a_count are the bytes that were being touched, if the caller knows:
	// a page of those that had a guard on it has it back when this returns, and no other page is ever changed.
	[[nodiscard]] int Filter(const void* a_pointers, unsigned long& a_code, Address a_at = 0, std::size_t a_count = 0) noexcept;

	// Whether a fault has left a page without its guard since this was last asked, whichever thread it was on.
	// For the line that says why a plugin stops.
	[[nodiscard]] bool Unguarded() noexcept;

	// Copies bytes, or writes one number. False on a fault.
	[[nodiscard]] bool Copy(Address a_from, void* a_to, std::size_t a_count);
	[[nodiscard]] bool Store(Address a_to, float a_value);

	class Reader
	{
	public:
		// Copies a_count bytes. False on a fault, or an address that can't be one. The first of
		// either is kept, in words, until it's taken.
		[[nodiscard]] bool Load(Address a_from, void* a_to, std::size_t a_count, std::string_view a_what);

		template <std::size_t N>
		[[nodiscard]] bool Load(Address a_from, Block<N>& a_to, std::string_view a_what)
		{
			return Load(a_from, a_to.bytes.data(), N, a_what);
		}

		template <class T>
		[[nodiscard]] bool Load(Address a_from, T& a_to, std::string_view a_what)
		{
			static_assert(std::is_trivially_copyable_v<T>);
			return Load(a_from, std::addressof(a_to), sizeof(T), a_what);
		}

		[[nodiscard]] const std::string& Fault() const noexcept { return fault; }

		// The class of an object: read once for each vtable, which is the class's own.
		[[nodiscard]] const Class& ClassAt(const Image& a_image, Address a_object);

		// A name's text, from its entry in the game's string pool. Empty if it has none.
		[[nodiscard]] std::string NameAt(Address a_entry);

	private:
		[[nodiscard]] Class       ReadClass(const Image& a_image, Address a_vtable);
		[[nodiscard]] std::string TypeName(const Image& a_image, std::uint32_t a_offset);

		std::unordered_map<Address, Class> classes;
		std::string                        fault;
	};
}

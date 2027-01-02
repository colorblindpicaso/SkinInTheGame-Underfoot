#pragma once

// The few numbers it shares with Skin in the Game's scripts: globals of ours, which the mod's own plugin
// file brings, found by their names. Nothing else of the game's is ever written.

#include "Materials.h"
#include "Memory.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Globals
{
	namespace At
	{
		inline constexpr std::uint32_t kKind = 0x0B;   // a TESGlobal's, among the handler's arrays
		inline constexpr std::size_t   kFlags = 0x10;  // any form's, and its number
		inline constexpr std::size_t   kFormID = 0x14;
		inline constexpr std::size_t   kName = 0x20;  // where its name lies, and then how long it is
		inline constexpr std::size_t   kNameLength = 0x28;
		inline constexpr std::size_t   kValue = 0x30;
	}

	enum class Which : std::uint32_t
	{
		kGround,     // the plugin writes it: what's under her
		kFallUnits,  // and these three: how far she fell, what she landed on, and the landing's number, last of all
		kFallClass,
		kFallSerial,
		kFallSeen,   // the scripts' own: the number of the landing they last took
		kFallFloor,  // and how far a fall has to be to be offered
		kFootwear,   // the plugin writes it: what she has on her feet (Kinds.h). Without it nothing of her clothes is read
		kThingHigh,  // and these three: a thing on her that nobody can place, for the page that asks about it. Its ID, in two halves,
		kThingLow,   // since a global holds no whole number of that size; both are 0 if there's none
		kThingSlot,  // and the first slot that it takes
		kMark        // the scripts' own: the player's answer (Marks.h). The plugin puts it back once it has it
	};
	inline constexpr std::size_t kCount = 11;
	[[nodiscard]] constexpr std::size_t Index(Which a_which) noexcept { return static_cast<std::size_t>(a_which); }

	class Shelf
	{
	public:
		// Looks for ours among all of the game's, once its data has loaded. Empty if the list could be
		// read, whether they're there or not: that goes to the log. Otherwise what wasn't as it should be.
		// One that's there twice might be another mod's, and a constant one can't be told anything: such a
		// one is left alone.
		[[nodiscard]] std::string Find(Memory::Reader& a_reader, const Memory::Image& a_image, Memory::Address a_handler, const Materials::Teller& a_tell);

		[[nodiscard]] bool Has(Which a_which) const noexcept { return found[Index(a_which)] != 0; }
		[[nodiscard]] bool HasFalls() const noexcept;  // all five that a landing is offered with
		[[nodiscard]] bool HasMarks() const noexcept;  // and all four of the page's

		// What it's called, for the log.
		[[nodiscard]] std::string NameOf(Which a_which) const;

		// Reads one, or writes one, once its class and its own number have been looked at again. Nothing and
		// false if it isn't there, or isn't that global any more, or holds no number.
		[[nodiscard]] std::optional<float> Get(Memory::Reader& a_reader, const Memory::Image& a_image, Which a_which) const;
		[[nodiscard]] bool                 Put(Memory::Reader& a_reader, const Memory::Image& a_image, Which a_which, float a_value) const;

	private:
		[[nodiscard]] bool Still(Memory::Reader& a_reader, const Memory::Image& a_image, std::size_t a_which) const;

		std::array<Memory::Address, kCount> found{};
		std::array<std::uint32_t, kCount>   ids{};
		std::size_t                         family{ 0 };  // which of the names they go by
	};
}

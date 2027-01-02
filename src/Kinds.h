#pragma once

// What a thing that she wears is to her feet, as the one number that the scripts read. A list may say it in
// a word (Lists.h). For what no list knows there's a guess, by the words in its name and in its model's path.
// Nothing here touches the game, so all of it is tested outside it.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Kinds
{
	// The scripts and the records' conditions go by these numbers, so once they're out none of them may ever change. A new
	// kind gets a number of its own, within its hundred: a condition that asks for 300 to 399 then has it already.
	enum class Kind : std::int32_t
	{
		kNotYet = -2,  // nothing has settled yet, in the first moment after a load
		kNone = -1,    // there's no reading: no plugin, or someone it doesn't read
		kBare = 0,     // nothing on her feet
		kSocks = 100,
		kThinSocks = 101,
		kThickSocks = 102,
		kTape = 200,
		kFootwraps = 201,
		kSoleCovers = 202,
		kShoes = 300,
		kSandals = 301,
		kFlipFlops = 302,
		kSneakers = 303,
		kFlats = 304,
		kSoftSoles = 305,  // moccasins and slippers
		kHeels = 306,
		kWedges = 307,
		kBoots = 308,
		kSkates = 309,
		kUnknown = 900  // something that nobody can place
	};
	[[nodiscard]] constexpr std::int32_t Number(Kind a_kind) noexcept { return static_cast<std::int32_t>(a_kind); }
	[[nodiscard]] constexpr bool         IsShoes(Kind a_kind) noexcept { return Number(a_kind) >= 300 && Number(a_kind) < 400; }
	[[nodiscard]] std::string_view       NameOf(Kind a_kind) noexcept;  // for the log

	// The slots that a thing can take, one bit for each, from 30 to 61.
	inline constexpr std::uint32_t        kFirstSlot = 30;
	[[nodiscard]] constexpr std::uint32_t Slot(std::uint32_t a_slot) noexcept { return 1U << (a_slot - kFirstSlot); }
	inline constexpr std::uint32_t        kBody = Slot(33);
	// Where a shoe may well sit besides that: the legs, the unnamed five, the shield's, and the effects'. On any other slot
	// a thing has to say that it's a shoe, and nobody wonders about it if it doesn't.
	inline constexpr std::uint32_t kShoeSlots = Slot(39) | Slot(40) | Slot(44) | Slot(45) | Slot(54) | Slot(55) | Slot(56) | Slot(57) | Slot(58) | Slot(59) | Slot(61);

	// What a list's word stands for, one or many: "sandal" and "sandals"; moccasins and slippers have soft soles. "bare" is an outfit without shoes, and "none" a
	// thing that has nothing to do with her feet: both leave them bare. Nothing, for a word that this build doesn't know.
	[[nodiscard]] std::optional<Kind> ByWord(std::string_view a_word);

	// The guess, and the words that led to it. An outfit on the body's slot has its shoes drawn on, unless its name says that
	// it's barefoot. Anything else is shoes or socks only if its words say that and nothing else. The game's own things off
	// the body's slot have nothing to do with her feet: it has no shoes of their own.
	struct Guess
	{
		Kind        kind{ Kind::kBare };
		std::string why;
	};
	[[nodiscard]] Guess ByName(bool a_games, std::uint32_t a_slots, std::string_view a_name, std::string_view a_model);
}

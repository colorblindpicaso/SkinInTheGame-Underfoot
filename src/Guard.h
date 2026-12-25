#pragma once

// The child guard. Before one of our plugins reads anything of the player's body, or does anything
// to it, it asks this whether she's a child. The tests are Skin in the Game's own (the quick ones its
// guard asks of her, DMT_ChildGuard1Quest's PlayerQuick), and so are the numbers. Any one of them
// makes her a child, and so does any doubt.
//
// They're asked of two races: the one she has now, and the one on her base record, which stays hers
// if something (a suit of power armor, perhaps) lends her another.
//
// A guard that read the wrong place would find no sign of a child there and call everyone grown. So
// it has to prove itself first, on the game's own records: it finds the game's human race and its two
// child races by their IDs, and has to see that they carry the keyword they all do, that the Child flag
// and the child keyword are each on one of the child races at least, and that the human one has
// neither. Where a class's own record in the game says where a part of it lies, that has to be where
// this looks. Until all of it holds, the answer is doubt, and doubt counts as a child.
//
// It's asked in full on every pass, many times a second, so asking takes no memory of its own: only
// proving itself does, and words for the log.
//
// The same two files are in each of our plugins that touches her. Only races, her base record and
// their keywords are read here: records, no one's body, and no other actor.

#include "Memory.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace Guard
{
	// The game's layouts, next-gen's (1.10.984), as alandtse's CommonLibF4 has them at 15f504e (MIT).
	// Each plugin's build checks them against its headers.
	namespace At
	{
		inline constexpr std::size_t   kRace = 0x418;           // an Actor's
		inline constexpr std::size_t   kBase = 0xE0;            // a TESObjectREFR's base record, a TESNPC for an actor
		inline constexpr std::size_t   kFormID = 0x14;          // any form's
		inline constexpr std::size_t   kBaseRace = 0x1B8;       // a TESNPC's
		inline constexpr std::size_t   kBaseKeywords = 0x168;   // and its keywords: an array, and then its length
		inline constexpr std::size_t   kRaceFlags = 0x1A0;      // a TESRace's
		inline constexpr std::size_t   kRaceKeywords = 0x88;
		inline constexpr std::size_t   kFormArrays = 0x68;      // TESDataHandler's: an array for each kind of form
		inline constexpr std::size_t   kFormArrayBytes = 0x18;  // its data, its room and its size
		inline constexpr std::size_t   kFormArraySize = 0x10;
		inline constexpr std::uint32_t kRaceKind = 0x11;
	}

	enum class Says : std::uint32_t
	{
		kNotAsked = 0,  // nobody has asked, and that isn't clear
		kDoubt = 1,     // it hasn't proved itself, or a race, her base record or their keywords can't be read
		kFlag = 2,      // a race has the game's Child flag, which is what its own IsChild looks at
		kRace = 3,      // a race is one of the game's two child races, or it or she has the game's child keyword
		kClear = 100
	};

	struct Answer
	{
		Says                          says{ Says::kNotAsked };
		std::uint32_t                 race{ 0 };       // the form ID of the race she has now
		std::uint32_t                 flags{ 0 };      // and its flags
		std::uint32_t                 baseRace{ 0 };   // the form ID of her base record's race
		std::uint32_t                 baseFlags{ 0 };  // and its flags
		std::uint32_t                 count{ 0 };      // of the keywords read: her race's, her base record's race's if it's another, and her base record's
		std::array<std::uint32_t, 64> keywords{};      // and their form IDs, for the log: the first that there's room for
		std::string_view              why;             // of a doubt: words of this file's own, which are always there

		[[nodiscard]] bool operator==(const Answer&) const = default;
	};

	// The answer in words, for the log. Nothing is said of a child but that it is one.
	[[nodiscard]] std::string Words(const Answer& a_answer);

	class Asker
	{
	public:
		// Proves itself on the game's own records, once its data has loaded, and again if it's loaded
		// again. Says how it went, for the log. a_handler is TESDataHandler.
		[[nodiscard]] std::string Prove(Memory::Reader& a_reader, const Memory::Image& a_image, Memory::Address a_handler);
		[[nodiscard]] bool        Proven() const noexcept { return proof == Proof::kHeld; }

		// Asks about the player, at this moment.
		[[nodiscard]] Answer Ask(Memory::Reader& a_reader, const Memory::Image& a_image, Memory::Address a_player) const;

	private:
		enum class Proof : std::uint32_t
		{
			kNone,
			kFailed,
			kHeld
		};
		Proof proof{ Proof::kNone };
	};
}

#pragma once

// What the player has on her feet, as one number for the scripts (Kinds.h). It goes by what the things are, and
// not by the slots they sit in: a backpack on 54 isn't shoes, and another author's pair on 57 is.
//
// The first of these that knows a thing says what it is:
//   1. this one copy, if the workbench has given it a listed keyword, or has taken one off
//   2. a line for the item in a list. The player's own list is read last, and so its lines count over the others
//   3. a line for a keyword that it carries
//   4. a guess, by the words in its name and its model's path
//
// What's left is a thing that nobody can place. The mod's page asks the player about it (Marks.h), and his answer is a
// line in his own list from then on.
//
// If she wears several, shoes come first, then what nobody can place, then tape, then socks. A pair of its own comes
// before the shoes that are drawn on an outfit.
//
// It has a reader of its own. If something of her clothes can't be read, this part is off for the rest of the session,
// and the ground goes on without it.

#include "Kinds.h"
#include "Lists.h"
#include "Worn.h"

#include <optional>
#include <string>
#include <unordered_set>

namespace Feet
{
	using Kinds::Kind;
	using Worn::Address;
	using Worn::Clock;

	inline constexpr auto kHolds = std::chrono::milliseconds(250);  // a number counts once it has held for so long: a swap isn't bare feet
	inline constexpr auto kLooks = std::chrono::milliseconds(50);   // and she's looked at so often

	// A thing that nobody can place, for the page that asks about it.
	struct Stranger
	{
		std::uint32_t id{ 0 };
		std::uint32_t slot{ 0 };  // the first that it takes, from 30 to 61
		std::string   name;
	};

	class Runner
	{
	public:
		explicit Runner(Lists::Teller a_tell);

		// The lists' lines, and which plugins are the game's own, by the first two digits of their items' IDs.
		void Give(Lists::Heights a_lines, std::unordered_set<std::uint32_t> a_games);

		// After a load: nothing is known until it has settled anew.
		void Restart();

		// One look at her, for a pass that the child guard has cleared, on the game's main thread.
		void Look(const Memory::Image& a_image, Address a_player, Clock::time_point a_now);

		// She may not be read: there's no reading, at once.
		void Lose();

		[[nodiscard]] Kind Settled() const noexcept { return settled; }

		// The first thing on her that nobody can place, as long as that's what her feet come to. Otherwise nothing.
		[[nodiscard]] const Stranger* Unplaced() const noexcept { return settled == Kind::kUnknown && now == Kind::kUnknown ? std::addressof(stranger) : nullptr; }

	private:
		// What one thing is, and who says so.
		struct Answer
		{
			Kind        kind{ Kind::kBare };
			std::string by;
		};
		[[nodiscard]] Answer                Place(const Worn::Thing& a_thing) const;
		[[nodiscard]] bool                  Read(const Memory::Image& a_image, Address a_player, Clock::time_point a_now);
		void                                Forget(Kind a_kind);
		[[nodiscard]] const Lists::Height*  Keyword(const std::vector<std::uint32_t>& a_keywords, std::uint32_t& a_which) const;
		[[nodiscard]] Kind                  Decide(bool a_suit);

		Lists::Teller                     tell;
		Memory::Reader                    reader;
		bool                              off{ false };  // something of hers couldn't be read
		Lists::Heights                    lines;
		std::unordered_set<std::uint32_t> games;
		Worn::Wardrobe                    wardrobe;
		Kind                              now{ Kind::kNotYet };
		Kind                              settled{ Kind::kNotYet };
		std::optional<Clock::time_point>  since;  // when now became what it is
		std::optional<Clock::time_point>  looked;
		bool                              suit{ false };  // she's in power armor, by her race
		Stranger                          stranger;       // the first thing that nobody could place, at the last look that read them all
	};
}

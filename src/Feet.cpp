#include "Feet.h"

#include "Guard.h"

#include <algorithm>
#include <bit>
#include <format>
#include <string_view>
#include <utility>

namespace Feet
{
	namespace
	{
		constexpr std::uint32_t kSuitRace = 0x0001D31E;  // the race that the game may lend her in power armor

		// Which comes first, of several things that she wears.
		[[nodiscard]] int Rank(Kind a_kind, bool a_drawnOn) noexcept
		{
			if (Kinds::IsShoes(a_kind)) {
				return a_drawnOn ? 4 : 5;
			}
			if (a_kind == Kind::kUnknown) {
				return 3;
			}
			return Kinds::Number(a_kind) >= Kinds::Number(Kind::kTape) ? 2 : Kinds::Number(a_kind) >= Kinds::Number(Kind::kSocks) ? 1 : 0;
		}

		// By a line's own word. One that this build doesn't know is on a list of footwear, so it's shoes.
		[[nodiscard]] Kind Of(const Lists::Height& a_line) { return Kinds::ByWord(a_line.kind).value_or(Kind::kShoes); }
	}

	Runner::Runner(Lists::Teller a_tell) :
		tell(std::move(a_tell))
	{}

	void Runner::Give(Lists::Heights a_lines, std::unordered_set<std::uint32_t> a_games)
	{
		lines = std::move(a_lines);
		games = std::move(a_games);
		wardrobe.Forget();  // what she has on is read again, by the new lists
	}

	void Runner::Forget(Kind a_kind)
	{
		wardrobe.Forget();
		now = settled = a_kind;
		since.reset();
		looked.reset();
	}

	void Runner::Restart()
	{
		Forget(off ? Kind::kNone : Kind::kNotYet);
	}

	void Runner::Lose()
	{
		if (settled != Kind::kNone) {
			tell("footwear: no reading, since she may not be read");
			Forget(Kind::kNone);
		}
	}

	void Runner::Look(const Memory::Image& a_image, Address a_player, Clock::time_point a_now)
	{
		if (off) {
			return;
		}
		if (!looked || a_now - *looked >= kLooks) {
			looked = a_now;
			if (!Read(a_image, a_player, a_now)) {
				off = true;
				tell(std::format("footwear: no reading for the rest of the session: {}. The ground goes on", reader.Fault()));
				Forget(Kind::kNone);
				return;
			}
		}
		if (since && now != settled && a_now - *since >= kHolds) {
			tell(std::format("footwear: {}, {} (was {})", Kinds::Number(now), Kinds::NameOf(now), Kinds::Number(settled)));
			settled = now;
		}
	}

	// What she has on just now. False if something of it couldn't be read.
	bool Runner::Read(const Memory::Image& a_image, Address a_player, Clock::time_point a_now)
	{
		Address       race = 0;
		Address       base = 0;
		std::uint32_t id = 0;
		if (!reader.Load(a_player + Guard::At::kRace, race, "her race") || !reader.Load(a_player + Guard::At::kBase, base, "her base record")) {
			return false;
		}
		if (race == 0 || base == 0) {
			return true;
		}
		if (!reader.Load(race + Guard::At::kFormID, id, "her race")) {
			return false;
		}
		const bool lent = std::exchange(suit, id == kSuitRace) != suit;
		switch (wardrobe.Look(reader, a_image, a_player, race, base, a_now)) {
		case Worn::Wardrobe::Saw::kFault:
			return false;
		case Worn::Wardrobe::Saw::kNoTable:
			since.reset();  // what had settled stands, and what was about to begins anew
			return true;
		case Worn::Wardrobe::Saw::kSame:
			if (!lent && since) {
				return true;
			}
			break;
		case Worn::Wardrobe::Saw::kAnew:
			break;
		}
		if (const auto kind = Decide(suit); kind != now || !since) {
			now = kind;
			since = a_now;
		}
		return true;
	}

	// The line that counts for a list of keywords, the latest of those that say what a thing is. a_which: whose it is.
	const Lists::Height* Runner::Keyword(const std::vector<std::uint32_t>& a_keywords, std::uint32_t& a_which) const
	{
		const Lists::Height* line = nullptr;
		for (const auto keyword : a_keywords) {
			if (const auto one = lines.find(keyword); one != lines.end() && one->second.bare && (!line || one->second.kindAt >= line->kindAt)) {
				line = std::addressof(one->second);
				a_which = keyword;
			}
		}
		return line;
	}

	Runner::Answer Runner::Place(const Worn::Thing& a_thing) const
	{
		std::uint32_t which = 0;
		std::uint32_t whichBefore = 0;
		const auto    line = Keyword(a_thing.keywords, which);
		const auto    before = Keyword(a_thing.before, whichBefore);
		const auto    guess = [&] { return Kinds::ByName(games.contains(a_thing.id >> 24), a_thing.slots, a_thing.name, a_thing.model); };
		const auto    own = lines.find(a_thing.id);
		const bool    known = own != lines.end() && own->second.bare;
		if (a_thing.changed && line && line != before) {
			return { Of(*line), std::format("this copy has the keyword {:08X}, by {}", which, line->kindFrom) };
		}
		if (a_thing.changed && !line && before) {
			const auto by = std::format("this copy has lost the keyword {:08X}, by {}", whichBefore, before->kindFrom);
			if ((a_thing.slots & Kinds::kBody) != 0) {
				return { Kind::kShoes, by };
			}
			const auto said = guess();
			if (said.kind != Kind::kUnknown || !known) {  // if its words don't settle it, a line for the thing does
				return { said.kind, by + "; " + said.why };
			}
		}
		if (known) {
			return { Of(own->second), own->second.kindFrom };
		}
		if (line) {
			return { Of(*line), std::format("{}, for its keyword {:08X}", line->kindFrom, which) };
		}
		auto said = guess();
		return { said.kind, std::move(said.why) };
	}

	// What all of it comes to, with a line in the log for each thing.
	Kind Runner::Decide(bool a_suit)
	{
		Kind best = Kind::kBare;
		int  rank = 0;
		bool strange = false;
		for (const auto& thing : wardrobe.Things()) {
			a_suit |= thing.suit;
			const auto  answer = Place(thing);
			std::string slots;
			for (std::uint32_t i = 0; i < Worn::kSlotCount; ++i) {
				if ((thing.slots >> i & 1) != 0) {
					slots += std::format("{}{}", slots.empty() ? "" : " ", Kinds::kFirstSlot + i);
				}
			}
			tell(std::format("worn: {:08X} \"{}\" on {}: {}, {}: {}{}{}", thing.id, thing.name, slots, Kinds::Number(answer.kind), Kinds::NameOf(answer.kind), answer.by, thing.odd.empty() ? "" : "; ", thing.odd));
			if (answer.kind == Kind::kUnknown && !std::exchange(strange, true)) {
				stranger = { thing.id, Kinds::kFirstSlot + static_cast<std::uint32_t>(std::countr_zero(thing.slots)), thing.name };
			}
			const int its = Rank(answer.kind, (thing.slots & Kinds::kBody) != 0);
			if (its > rank || (its == rank && Kinds::Number(answer.kind) > Kinds::Number(best))) {
				rank = its;
				best = answer.kind;
			}
		}
		if (wardrobe.Things().empty()) {
			tell("worn: nothing");
		}
		if (a_suit) {
			tell("worn: she's in power armor, which counts as shoes");
			return Kind::kShoes;
		}
		return best;
	}
}

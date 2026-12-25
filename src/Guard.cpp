#include "Guard.h"

#include <algorithm>
#include <format>
#include <vector>

namespace Guard
{
	namespace
	{
		using Memory::Address;

		// The game's own facts, all Fallout4.esm's: a race's Child flag; HumanChildRace and
		// GhoulChildRace; HumanRace; and the keywords ActorTypeChild, and ActorTypeNPC, which all three
		// races carry. Read from Fallout4.esm by the hub, 23 December 2026: both child races have the flag
		// and the keyword, and no DLC adds a third.
		constexpr std::uint32_t                kChildFlag = 0x4;
		constexpr std::array<std::uint32_t, 2> kChildRaces{ 0x0011D83F, 0x0011EB96 };
		constexpr std::uint32_t                kHumanRace = 0x00013746;
		constexpr std::uint32_t                kChildKeyword = 0x001157E8;
		constexpr std::uint32_t                kPersonKeyword = 0x00013794;

		// Past these, a number is a misread and nothing more is read by it.
		constexpr std::uint32_t kMostKeywords = 256;
		constexpr std::uint32_t kMostRaces = 20000;

		// Where a form's keywords lie in the part of it that holds them, after two vtables.
		constexpr std::int32_t kKeywordsInForm = 0x10;
		constexpr std::int32_t kRaceInForm = 0x08;

		struct Read
		{
			Memory::Reader&      reader;
			const Memory::Image& image;
		};

		// Whether the game's own record of a class puts one of its parts where this file looks for it.
		[[nodiscard]] bool Lies(const Memory::Class& a_class, std::string_view a_part, std::int32_t a_inPart, std::size_t a_at)
		{
			const auto part = a_class.Where(a_part);
			return part && *part + a_inPart == static_cast<std::int32_t>(a_at);
		}

		// Goes through a form's keywords, every one of them a keyword: an array, and then its length. Each
		// one's form ID goes to a_each. False if it can't be that, and then nothing is known.
		template <class Each>
		[[nodiscard]] bool Keywords(const Read& a_read, Address a_from, const Each& a_each)
		{
			Memory::Block<0x10> array;
			if (!a_read.reader.Load(a_from, array, "a form's keywords")) {
				return false;
			}
			const auto list = array.At<Address>(0x00);
			const auto count = array.At<std::uint32_t>(0x08);
			if (count > kMostKeywords || (count != 0 && list == 0)) {
				return false;
			}
			std::array<Address, kMostKeywords> keywords;
			if (count != 0 && !a_read.reader.Load(list, keywords.data(), count * sizeof(Address), "a form's keywords")) {
				return false;
			}
			for (std::uint32_t i = 0; i < count; ++i) {
				std::uint32_t id = 0;
				if (keywords[i] == 0 || a_read.reader.ClassAt(a_read.image, keywords[i]).name != "BGSKeyword" || !a_read.reader.Load(keywords[i] + At::kFormID, id, "a keyword")) {
					return false;
				}
				a_each(id);
			}
			return true;
		}
	}

	std::string Words(const Answer& a_answer)
	{
		switch (a_answer.says) {
		case Says::kClear:
			{
				std::string keywords;
				const auto  told = std::min<std::size_t>(a_answer.count, a_answer.keywords.size());
				for (std::size_t i = 0; i < told; ++i) {
					keywords += std::format("{}{:08X}", keywords.empty() ? "" : ", ", a_answer.keywords[i]);
				}
				if (told != a_answer.count) {
					keywords += std::format(", and {} more", a_answer.count - told);
				}
				return std::format("clear: her race is {:08X}, flags 0x{:X}; her base record's is {:08X}, flags 0x{:X}; keywords {{{}}}", a_answer.race, a_answer.flags, a_answer.baseRace, a_answer.baseFlags, keywords);
			}
		case Says::kDoubt:
			return std::format("a child, by test 1: {}, and doubt counts as a child", a_answer.why);
		case Says::kFlag:
			return "a child, by test 2, the game's own Child flag";
		case Says::kRace:
			return "a child, by test 3, a child race by form or by its keyword";
		default:
			return "nothing: it hasn't been asked";
		}
	}

	std::string Asker::Prove(Memory::Reader& a_reader, const Memory::Image& a_image, Address a_handler)
	{
		proof = Proof::kFailed;  // until all of it holds
		const Read read{ a_reader, a_image };
		const auto fails = [](std::string_view a_why) {
			return std::format("child guard: it couldn't prove itself on this game's records ({}). Everyone counts as a child", a_why);
		};
		Memory::Block<At::kFormArrayBytes> array;
		if (a_handler == 0 || !a_reader.Load(a_handler + At::kFormArrays + At::kRaceKind * At::kFormArrayBytes, array, "the game's races")) {
			return fails("there's no list of races");
		}
		const auto list = array.At<Address>(0x00);
		const auto count = array.At<std::uint32_t>(At::kFormArraySize);
		if (list == 0 || count == 0 || count > kMostRaces) {
			return fails(std::format("the list of races reads as {} long", count));
		}
		std::vector<Address> races(count);
		if (!a_reader.Load(list, races.data(), count * sizeof(Address), "the game's races")) {
			return fails("the list of races can't be read");
		}

		std::size_t children = 0;
		std::size_t flagged = 0;
		std::size_t named = 0;  // of the two, with the child keyword
		bool        human = false;
		std::string seen;  // for the log: each of the three races, and its flags
		for (const auto race : races) {
			if (race == 0) {
				continue;  // a hole in the list. The three that count have to be there all the same
			}
			std::uint32_t id = 0;
			if (a_reader.ClassAt(a_image, race).name != "TESRace" || !a_reader.Load(race + At::kFormID, id, "a race")) {
				return fails("something in the list of races isn't one");
			}
			const bool child = std::ranges::find(kChildRaces, id) != kChildRaces.end();
			if (!child && id != kHumanRace) {
				continue;
			}
			if (!Lies(a_reader.ClassAt(a_image, race), "BGSKeywordForm", kKeywordsInForm, At::kRaceKeywords)) {
				return fails("a race's keywords lie somewhere else");
			}
			bool          person = false;
			bool          childish = false;
			std::uint32_t flags = 0;
			const bool    sound = Keywords(read, race + At::kRaceKeywords, [&](std::uint32_t a_id) {
				person |= a_id == kPersonKeyword;
				childish |= a_id == kChildKeyword;
			});
			if (!sound || !person) {
				return fails(std::format("race {:08X} doesn't show the keyword of a person", id));
			}
			if (!a_reader.Load(race + At::kRaceFlags, flags, "a race")) {
				return fails("a race's flags can't be read");
			}
			seen += std::format("{}{:08X} has flags 0x{:X}", seen.empty() ? "" : ", ", id, flags);
			if (child) {
				++children;
				flagged += (flags & kChildFlag) != 0 ? 1 : 0;
				named += childish ? 1 : 0;
			} else {
				human = true;
				if ((flags & kChildFlag) != 0 || childish) {
					return fails(std::format("the human race shows the sign of a child: {}", seen));
				}
			}
		}
		if (!human || children != kChildRaces.size()) {
			return fails(std::format("the game's human race or a child race isn't there: {}", seen));
		}
		if (flagged == 0) {
			return fails(std::format("neither of the game's child races shows the Child flag: {}", seen));
		}
		if (named == 0) {
			return fails("neither of the game's child races shows the child keyword");
		}
		proof = Proof::kHeld;
		return std::format("child guard: proved on the game's own records, {} races: {}; the child keyword is on {} of the two child races", count, seen, named);
	}

	Answer Asker::Ask(Memory::Reader& a_reader, const Memory::Image& a_image, Address a_player) const
	{
		const Read read{ a_reader, a_image };
		Answer     answer;
		// Each test in turn, up to the first that isn't clear.
		const auto test = [&] {
			const auto doubt = [&](std::string_view a_why) {
				answer.why = a_why;
				return Says::kDoubt;
			};
			Address race = 0;
			Address base = 0;
			Address baseRace = 0;
			if (proof != Proof::kHeld) {
				return doubt(proof == Proof::kNone ? "it hasn't proved itself on this game's records" : "it couldn't prove itself on this game's records");
			}
			if (a_player == 0) {
				return doubt("there's no player");
			}
			if (!a_reader.Load(a_player + At::kRace, race, "her race") || race == 0 || a_reader.ClassAt(a_image, race).name != "TESRace") {
				return doubt("there's no race where hers should be");
			}
			if (!a_reader.Load(a_player + At::kBase, base, "her base record") || base == 0) {
				return doubt("there's no base record where hers should be");
			}
			const auto& record = a_reader.ClassAt(a_image, base);
			if (record.name != "TESNPC" || !Lies(record, "TESRaceForm", kRaceInForm, At::kBaseRace) || !Lies(record, "BGSKeywordForm", kKeywordsInForm, At::kBaseKeywords)) {
				return doubt("there's no base record where hers should be, or its parts lie somewhere else");
			}
			if (!a_reader.Load(base + At::kBaseRace, baseRace, "her base record's race") || baseRace == 0 || a_reader.ClassAt(a_image, baseRace).name != "TESRace") {
				return doubt("there's no race on her base record");
			}
			const auto ask = [&](Address a_race, std::uint32_t& a_id, std::uint32_t& a_flags) {
				if (!a_reader.Load(a_race + At::kFormID, a_id, "a race") || !a_reader.Load(a_race + At::kRaceFlags, a_flags, "a race")) {
					return doubt("a race can't be read");
				}
				if ((a_flags & kChildFlag) != 0) {
					return Says::kFlag;
				}
				if (std::ranges::find(kChildRaces, a_id) != kChildRaces.end()) {
					return Says::kRace;
				}
				return a_id != 0 ? Says::kClear : doubt("a race can't be read");
			};
			if (const auto says = ask(race, answer.race, answer.flags); says != Says::kClear) {
				return says;
			}
			if (const auto says = ask(baseRace, answer.baseRace, answer.baseFlags); says != Says::kClear) {
				return says;
			}
			bool       childish = false;
			const auto keep = [&](std::uint32_t a_id) {
				childish |= a_id == kChildKeyword;
				if (answer.count < answer.keywords.size()) {
					answer.keywords[answer.count] = a_id;
				}
				++answer.count;
			};
			if (!Keywords(read, race + At::kRaceKeywords, keep) || (baseRace != race && !Keywords(read, baseRace + At::kRaceKeywords, keep)) || !Keywords(read, base + At::kBaseKeywords, keep)) {
				return doubt("a list of keywords can't be read, or something in it isn't a keyword");
			}
			return childish ? Says::kRace : Says::kClear;
		};
		answer.says = test();
		return answer;
	}
}

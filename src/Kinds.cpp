#include "Kinds.h"

#include <algorithm>
#include <array>
#include <format>
#include <utility>
#include <vector>

namespace Kinds
{
	namespace
	{
		// The words that a list may use. The first of a kind is its name in the log.
		constexpr std::pair<std::string_view, Kind> kNames[]{ { "none", Kind::kBare }, { "socks", Kind::kSocks }, { "thin socks", Kind::kThinSocks }, { "thick socks", Kind::kThickSocks }, { "tape", Kind::kTape }, { "footwraps", Kind::kFootwraps },
			{ "sole covers", Kind::kSoleCovers }, { "shoes", Kind::kShoes }, { "sandals", Kind::kSandals }, { "flip-flops", Kind::kFlipFlops }, { "flip flops", Kind::kFlipFlops }, { "sneakers", Kind::kSneakers }, { "flats", Kind::kFlats },
			{ "soft soles", Kind::kSoftSoles }, { "moccasins", Kind::kSoftSoles }, { "slippers", Kind::kSoftSoles }, { "heels", Kind::kHeels }, { "wedges", Kind::kWedges }, { "boots", Kind::kBoots }, { "skates", Kind::kSkates } };

		// What a word in a name speaks for.
		enum Says : std::uint8_t
		{
			kShoe,
			kSock,
			kBareFeet,
			kOther
		};
		constexpr std::array<std::string_view, 4> kSays{ "shoes", "socks", "bare feet", "something else" };

		struct Entry
		{
			std::string_view words;
			Says             says;
		};
		// A word counts only as a whole word: a wheel isn't a heel, and a socket isn't a sock. A plural in s or es is found
		// by itself. The longer entries come first: a boot knife is no boot.
		constexpr Entry kWords[]{
			{ "ankle chain", kOther }, { "ankle holster", kOther }, { "back pack", kOther }, { "ballet flat", kShoe }, { "bare feet", kBareFeet }, { "bare foot", kBareFeet },
			{ "boot knife", kOther }, { "boot sheath", kOther }, { "flip flop", kShoe }, { "foot chain", kOther }, { "high heel", kShoe }, { "jet pack", kOther },
			{ "mary jane", kShoe }, { "no shoes", kBareFeet }, { "pump action", kOther }, { "pump shotgun", kOther }, { "shoe bag", kOther },
			{ "sleeping bag", kOther }, { "without shoes", kBareFeet }, { "anklet", kOther }, { "armor", kOther }, { "armour", kOther }, { "axe", kOther },
			{ "backpack", kOther }, { "bag", kOther }, { "bandoleer", kOther }, { "bandolier", kOther }, { "bangle", kOther }, { "barefoot", kBareFeet },
			{ "bat", kOther }, { "bedroll", kOther }, { "belt", kOther }, { "binoculars", kOther }, { "blanket", kOther }, { "blouse", kOther },
			{ "boot", kShoe }, { "bottle", kOther }, { "bow", kOther }, { "bra", kOther }, { "bracelet", kOther }, { "brogue", kShoe }, { "camera", kOther },
			{ "canteen", kOther }, { "cap", kOther }, { "cape", kOther }, { "choker", kOther }, { "chuck", kShoe }, { "cleat", kShoe }, { "cloak", kOther },
			{ "clog", kShoe }, { "coat", kOther }, { "collar", kOther }, { "converse", kShoe }, { "corset", kOther }, { "dagger", kOther },
			{ "dress", kOther }, { "duffel", kOther }, { "duffle", kOther }, { "ear", kOther }, { "earring", kOther }, { "espadrille", kShoe }, { "fingernail", kOther },
			{ "flashlight", kOther }, { "flipflop", kShoe }, { "footwear", kShoe }, { "footwrap", kSock }, { "galosh", kShoe }, { "garter", kOther },
			{ "gauntlet", kOther }, { "glasses", kOther }, { "glove", kOther }, { "goggles", kOther }, { "greave", kOther }, { "gun", kOther },
			{ "hair", kOther }, { "handbag", kOther }, { "harness", kOther }, { "hat", kOther }, { "headphones", kOther }, { "headset", kOther },
			{ "heel", kShoe }, { "helmet", kOther }, { "henna", kOther }, { "holster", kOther }, { "hood", kOther }, { "hoodie", kOther }, { "horn", kOther },
			{ "hosiery", kSock }, { "jacket", kOther }, { "jeans", kOther }, { "jetpack", kOther }, { "jewellery", kOther }, { "jewelry", kOther }, { "katana", kOther }, { "knapsack", kOther },
			{ "knee", kOther }, { "kneepad", kOther }, { "knife", kOther }, { "lamp", kOther }, { "lantern", kOther }, { "launcher", kOther },
			{ "leg", kOther }, { "leggings", kOther }, { "lingerie", kOther }, { "loafer", kShoe }, { "machete", kOther }, { "manicure", kOther }, { "mask", kOther },
			{ "moccasin", kShoe }, { "nail", kOther }, { "necklace", kOther }, { "nylons", kSock }, { "oxford", kShoe }, { "pack", kOther },
			{ "panties", kOther }, { "pants", kOther }, { "panty", kOther }, { "pantyhose", kSock }, { "parachute", kOther }, { "parasol", kOther }, { "pedicure", kOther },
			{ "piercing", kOther }, { "pistol", kOther }, { "platform", kShoe }, { "plushie", kOther }, { "poncho", kOther }, { "pouch", kOther },
			{ "pump", kShoe }, { "purse", kOther }, { "quiver", kOther }, { "radio", kOther }, { "revolver", kOther }, { "rifle", kOther }, { "rig", kOther },
			{ "ring", kOther }, { "rollerskate", kShoe }, { "rucksack", kOther }, { "sandal", kShoe }, { "satchel", kOther }, { "scabbard", kOther },
			{ "scarf", kOther }, { "shawl", kOther }, { "sheath", kOther }, { "shield", kOther }, { "shin", kOther }, { "shirt", kOther }, { "shoe", kShoe },
			{ "shoeless", kBareFeet }, { "shorts", kOther }, { "shotgun", kOther }, { "skate", kShoe }, { "skirt", kOther }, { "sleeve", kOther },
			{ "slipper", kShoe }, { "smg", kOther }, { "sneaker", kShoe }, { "sock", kSock }, { "stiletto", kShoe }, { "stocking", kSock },
			{ "strap", kOther }, { "sweater", kOther }, { "sword", kOther }, { "tail", kOther }, { "tattoo", kOther }, { "teddy", kOther },
			{ "thigh", kOther }, { "thong", kOther }, { "tights", kSock }, { "toenail", kOther }, { "top", kOther }, { "trainer", kShoe }, { "trousers", kOther },
			{ "umbrella", kOther }, { "underwear", kOther }, { "vest", kOther }, { "wader", kShoe }, { "watch", kOther }, { "webbing", kOther },
			{ "wedge", kShoe }, { "wig", kOther }, { "wing", kOther }, { "wristband", kOther }
		};
		// Run together without a capital, these still count at a word's end: "combatboots". Not heels, for the sake of wheels.
		constexpr std::string_view kEndings[]{ "shoes", "boots", "sneakers", "sandals", "slippers", "skates" };
		constexpr std::string_view kNotEndings[]{ "reboots", "horseshoes" };

		[[nodiscard]] constexpr bool IsSmall(char a_letter) noexcept { return a_letter >= 'a' && a_letter <= 'z'; }
		[[nodiscard]] constexpr bool IsLarge(char a_letter) noexcept { return a_letter >= 'A' && a_letter <= 'Z'; }
		[[nodiscard]] constexpr bool IsLetter(char a_letter) noexcept { return IsSmall(a_letter) || IsLarge(a_letter) || static_cast<unsigned char>(a_letter) >= 0x80; }

		// A name as small words: apart at anything that isn't a letter, and where a capital follows a small one, or begins a word
		// after a row of capitals: "ConverseShoes_F" and "HDBoots".
		[[nodiscard]] std::vector<std::string> Split(std::string_view a_text)
		{
			std::vector<std::string> words;
			bool                     open = false;
			for (std::size_t i = 0; i < a_text.size(); ++i) {
				const char here = a_text[i];
				if (!IsLetter(here)) {
					open = false;
					continue;
				}
				const char before = i == 0 ? ' ' : a_text[i - 1];
				const char after = i + 1 == a_text.size() ? ' ' : a_text[i + 1];
				if (!open || (IsLarge(here) && (IsSmall(before) || (IsLarge(before) && IsSmall(after))))) {
					words.emplace_back();
					open = true;
				}
				words.back() += IsLarge(here) ? static_cast<char>(here - 'A' + 'a') : here;
			}
			return words;
		}

		[[nodiscard]] bool Same(std::string_view a_word, std::string_view a_wanted) noexcept
		{
			return a_word.starts_with(a_wanted) && (a_word.size() == a_wanted.size() || a_word.substr(a_wanted.size()) == "s" || a_word.substr(a_wanted.size()) == "es");
		}

		using Hits = std::array<std::vector<std::string>, 4>;
		[[nodiscard]] bool None(const Hits& a_hits) noexcept
		{
			return std::ranges::all_of(a_hits, [](const auto& a_one) { return a_one.empty(); });
		}

		// The words of each kind in a text. A word that a longer entry has taken counts for no other.
		void Find(std::string_view a_text, std::string_view a_where, Hits& a_hits)
		{
			const auto        words = Split(a_text);
			std::vector<bool> used(words.size());
			const auto        take = [&](Says a_says, std::string a_words) { a_hits[a_says].push_back(std::move(a_words) + std::string{ a_where }); };
			for (const auto& [wanted, says] : kWords) {
				const auto space = wanted.find(' ');
				const auto first = wanted.substr(0, space);
				const auto second = space == std::string_view::npos ? std::string_view{} : wanted.substr(space + 1);
				const auto many = second.empty() ? 1U : 2U;
				for (std::size_t i = 0; i + many <= words.size(); ++i) {
					if (used[i] || !Same(words[i], first) || (many == 2 && (used[i + 1] || !Same(words[i + 1], second)))) {
						continue;
					}
					used[i] = true;
					used[i + many - 1] = true;
					take(says, many == 1 ? words[i] : words[i] + " " + words[i + 1]);
				}
			}
			for (std::size_t i = 0; i < words.size(); ++i) {
				if (!used[i] && std::ranges::any_of(kEndings, [&](std::string_view a_end) { return words[i].ends_with(a_end); }) && std::ranges::find(kNotEndings, words[i]) == std::ranges::end(kNotEndings)) {
					take(kShoe, words[i]);
				}
			}
		}
	}

	std::string_view NameOf(Kind a_kind) noexcept
	{
		switch (a_kind) {
		case Kind::kNotYet:
			return "not read yet";
		case Kind::kNone:
			return "no reading";
		case Kind::kBare:
			return "nothing on her feet";
		case Kind::kUnknown:
			return "something unknown";
		default:
			const auto known = std::ranges::find(kNames, a_kind, &std::pair<std::string_view, Kind>::second);
			return known == std::ranges::end(kNames) ? std::string_view{ "a number that's none" } : known->first;
		}
	}

	std::optional<Kind> ByWord(std::string_view a_word)
	{
		if (a_word == "bare") {
			return Kind::kBare;
		}
		const auto known = std::ranges::find_if(kNames, [&](const auto& a_name) { return a_name.first == a_word || (a_name.first.ends_with('s') && a_name.first.substr(0, a_name.first.size() - 1) == a_word); });
		return known == std::ranges::end(kNames) ? std::nullopt : std::optional{ known->second };
	}

	Guess ByName(bool a_games, std::uint32_t a_slots, std::string_view a_name, std::string_view a_model)
	{
		// The name and the model's file name count together. Its folders count only if both are silent.
		const auto cut = a_model.find_last_of("\\/");
		const auto file = cut == std::string_view::npos ? a_model : a_model.substr(cut + 1);
		Hits       hits;
		Find(a_name, "", hits);
		Find(file.substr(0, file.find_last_of('.')), " (model)", hits);
		if (None(hits) && cut != std::string_view::npos) {
			for (auto rest = a_model.substr(0, cut); !rest.empty();) {
				const auto next = rest.find_first_of("\\/");
				Find(rest.substr(0, next), " (folder)", hits);
				rest = next == std::string_view::npos ? std::string_view{} : rest.substr(next + 1);
			}
		}
		std::string why;
		for (std::size_t i = 0; i < hits.size(); ++i) {
			for (std::size_t k = 0; k < hits[i].size(); ++k) {
				why += std::format("{}{}", k != 0 ? ", " : std::format("{}{}: ", why.empty() ? "" : "; ", kSays[i]), hits[i][k]);
			}
		}
		if (why.empty()) {
			why = "no word says so";
		}
		const auto says = [&](Says a_says) { return !hits[a_says].empty(); };
		if ((a_slots & kBody) != 0) {
			return { says(kBareFeet) ? Kind::kBare : Kind::kShoes, says(kBareFeet) ? why : "an outfit has its shoes drawn on" };
		}
		if (a_games) {
			return { Kind::kBare, "the game's own" };
		}
		if (says(kShoe) && !says(kOther) && !says(kBareFeet)) {
			return { Kind::kShoes, std::move(why) };
		}
		if (says(kSock) && !says(kShoe) && !says(kOther)) {
			return { Kind::kSocks, std::move(why) };
		}
		if (says(kOther) && !says(kShoe) && !says(kSock)) {
			return { Kind::kBare, std::move(why) };
		}
		if ((a_slots & kShoeSlots) == 0) {
			return { Kind::kBare, why + ", but shoes don't sit there" };
		}
		return { Kind::kUnknown, std::move(why) };
	}
}

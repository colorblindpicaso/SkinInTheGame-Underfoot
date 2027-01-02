#include "Worn.h"

#include <algorithm>
#include <format>
#include <string_view>
#include <utility>

namespace Worn
{
	namespace
	{
		// Past these, a number is a misread and nothing more is read by it.
		constexpr std::uint32_t kMostKeywords = 256;
		constexpr std::size_t   kLongestText = 260;

		// Power armor's: the keywords of its pieces and of its frame (ArmorTypePower, isPowerArmorFrame).
		constexpr std::uint32_t kSuitKeywords[]{ 0x0004D8A1, 0x0015503F };

		// What the game keeps for one copy of an armor, by the class's own name: InstanceData, in TESObjectARMO.
		constexpr std::string_view kCopyClass = "InstanceData@TESObjectARMO";

		constexpr std::string_view kPartClass = "TESObjectARMA";

		constexpr auto kLookEvery = std::chrono::seconds(1);

		// A form's keywords: an array of them, then its length.
		[[nodiscard]] bool ReadKeywords(Memory::Reader& a_reader, Address a_from, std::vector<std::uint32_t>& a_keywords)
		{
			Memory::Block<0x10> array;
			if (!a_reader.Load(a_from, array, "a form's keywords")) {
				return false;
			}
			const auto list = array.At<Address>(0x00);
			const auto count = array.At<std::uint32_t>(0x08);
			if (count > kMostKeywords || (count != 0 && list == 0)) {
				return false;
			}
			std::vector<Address> keywords(count);
			if (count != 0 && !a_reader.Load(list, keywords.data(), count * sizeof(Address), "a form's keywords")) {
				return false;
			}
			for (const auto keyword : keywords) {
				std::uint32_t id = 0;
				if (keyword == 0) {
					continue;
				}
				if (!a_reader.Load(keyword + At::kFormID, id, "a keyword")) {
					return false;
				}
				a_keywords.push_back(id);
			}
			return true;
		}

		// A string of the game's pool, whole: the reader's own names stop after sixty-three letters, and a path is longer.
		[[nodiscard]] std::string TextAt(Memory::Reader& a_reader, Address a_from, std::string_view a_what)
		{
			constexpr std::uint16_t kPointsOn = 1U << 14;
			constexpr std::uint16_t kWide = 1U << 15;
			Address                 entry = 0;
			Memory::Block<0x18>     head;
			if (!a_reader.Load(a_from, entry, a_what)) {
				return {};
			}
			for (int hop = 0; entry != 0 && hop < 8; ++hop) {
				if (!a_reader.Load(entry, head, a_what)) {
					return {};
				}
				if ((head.At<std::uint16_t>(0x08) & kPointsOn) == 0) {
					break;
				}
				entry = head.At<Address>(0x10);
			}
			if (entry == 0 || (head.At<std::uint16_t>(0x08) & (kPointsOn | kWide)) != 0) {
				return {};
			}
			std::string text(std::min<std::size_t>(head.At<std::uint32_t>(0x10), kLongestText), '\0');
			return text.empty() || a_reader.Load(entry + 0x18, text.data(), text.size(), a_what) ? text : std::string{};
		}

		// For the log: nothing that isn't a letter, a digit or a mark people write.
		void Clean(std::string& a_text)
		{
			std::ranges::replace_if(a_text, [](char a_letter) { return static_cast<unsigned char>(a_letter) < ' ' || a_letter == '\x7F' || a_letter == '"'; }, '?');
		}
	}

	void Wardrobe::Forget()
	{
		known = false;
		things.clear();
	}

	Wardrobe::Saw Wardrobe::Look(Memory::Reader& a_reader, const Memory::Image& a_image, Address a_player, Address a_race, Address a_base, Clock::time_point a_now)
	{
		Address                                   biped = 0;
		Memory::Block<At::kSlotSize * kSlotCount> slots;
		if (!a_reader.Load(a_player + At::kBiped, biped, "the table of her clothes")) {
			return Saw::kFault;
		}
		if (biped == 0) {  // that says nothing about what she has on, her bare feet included
			Forget();
			return Saw::kNoTable;
		}
		if (!a_reader.Load(biped + At::kSlots, slots, "the table of her clothes")) {
			return Saw::kFault;
		}
		Pointers nowForms;
		Pointers nowCopies;
		Pointers nowModels;
		for (std::size_t i = 0; i < kSlotCount; ++i) {
			nowForms[i] = slots.At<Address>(i * At::kSlotSize + At::kSlotForm);
			nowCopies[i] = slots.At<Address>(i * At::kSlotSize + At::kSlotCopy);
			nowModels[i] = slots.At<Address>(i * At::kSlotSize + At::kSlotModel);
		}
		if (std::ranges::all_of(nowForms, [](Address a_form) { return a_form == 0; })) {  // undressed, her skin would be there
			Forget();
			return Saw::kNoTable;
		}
		if (known && nowForms == forms && nowCopies == copies && nowModels == models) {
			// Once a second: whether each copy's keywords are still those that were read. If the game has made another copy
			// where the last one was, the table's own pointers don't show it.
			if (a_now - looked < kLookEvery) {
				return Saw::kSame;
			}
			looked = a_now;
			bool same = true;
			for (std::size_t i = 0; same && i < kSlotCount; ++i) {
				same = marks[i] == 0 || Mark(a_reader, copies[i], deep[i]) == marks[i];
			}
			if (!a_reader.Fault().empty()) {
				return Saw::kFault;
			}
			if (same) {
				return Saw::kSame;
			}
		}
		Address raceSkin = 0;
		Address baseSkin = 0;
		if (!a_reader.Load(a_race + At::kRaceSkin, raceSkin, "her race's skin") || !a_reader.Load(a_base + At::kBaseSkin, baseSkin, "her base record's skin")) {
			return Saw::kFault;
		}
		known = true;
		looked = a_now;
		forms = nowForms;
		copies = nowCopies;
		models = nowModels;
		marks = {};
		deep = {};
		things.clear();
		std::array<std::size_t, kSlotCount> which{};  // of the things, for a slot that shares one with an earlier slot
		for (std::size_t i = 0; i < kSlotCount; ++i) {
			if (forms[i] == 0 || forms[i] == raceSkin || forms[i] == baseSkin) {
				continue;
			}
			// An addon by itself is a part of something else in the table, or of her skin: the game lists it by its own number
			// where the armor has no slot. An outfit's parts lie on her legs' slots like that, and say nothing about her feet.
			if (a_reader.ClassAt(a_image, forms[i]).name == kPartClass) {
				continue;
			}
			std::size_t before = 0;
			while (before < i && (forms[before] != forms[i] || copies[before] != copies[i])) {
				++before;
			}
			if (before < i) {
				which[i] = which[before];
			} else {
				bool watch = false;
				which[i] = things.size();
				things.push_back(Read(a_reader, a_image, i, watch, deep[i]));
				marks[i] = watch ? Mark(a_reader, copies[i], deep[i]) : 0;
			}
			if (!a_reader.Fault().empty()) {
				return Saw::kFault;
			}
			things[which[i]].slots |= 1U << i;
		}
		return Saw::kAnew;
	}

	// One thing, as its record and its copy have it. a_watch: the game keeps something for this copy. a_deep: keywords.
	Thing Wardrobe::Read(Memory::Reader& a_reader, const Memory::Image& a_image, std::size_t a_slot, bool& a_watch, bool& a_deep) const
	{
		Thing       thing;
		const auto  form = forms[a_slot];
		const auto  copy = copies[a_slot];
		const auto  model = models[a_slot];
		const auto& record = a_reader.ClassAt(a_image, form);
		if (!record.form || !a_reader.Load(form + At::kFormID, thing.id, "something she has on")) {
			return thing;
		}
		// By the game's own record of the class: whether its parts lie where they should.
		const auto lies = [](const Memory::Class& a_class, std::string_view a_part, std::size_t a_at) { const auto at = a_class.Where(a_part); return at && static_cast<std::size_t>(*at) == a_at; };
		if (lies(record, "TESFullName", At::kName - 0x08)) {
			thing.name = TextAt(a_reader, form + At::kName, "a name");
			Clean(thing.name);
		}
		if (record.name == "TESObjectARMO" && lies(record, "BGSKeywordForm", At::kArmorKeywords - At::kKeywords) && !ReadKeywords(a_reader, form + At::kArmorKeywords, thing.before)) {
			thing.before.clear();
		}
		thing.suit = std::ranges::any_of(thing.before, [](std::uint32_t a_id) { return std::ranges::find(kSuitKeywords, a_id) != std::ranges::end(kSuitKeywords); });
		thing.keywords = thing.before;
		if (copy != 0) {
			// The copy's own keywords are a form made for it. If the way leads back into the record, they're the record's.
			const std::string kept = a_reader.ClassAt(a_image, copy).name;
			Address           words = 0;
			a_watch = kept == kCopyClass;
			if (!a_watch) {
				thing.odd = std::format("a \"{}\" for this copy", kept);
			} else if (a_reader.Load(copy + At::kCopyKeywords, words, "a copy's keywords") && words != 0) {
				const auto&                found = a_reader.ClassAt(a_image, words);
				std::vector<std::uint32_t> own;
				if (found.name == "BGSKeywordForm" && ReadKeywords(a_reader, words + At::kKeywords, own)) {
					a_deep = true;
					thing.changed = own != thing.before;
					thing.keywords = std::move(own);
				} else if (found.name != "BGSKeywordForm" && !found.name.starts_with("TESObjectARMO+")) {
					thing.odd = std::format("a \"{}\" where this copy's keywords should be", found.name);
				}
			}
		}
		if (model != 0) {
			if (const auto& drawn = a_reader.ClassAt(a_image, model); drawn.Where("TESModel") == drawn.within) {
				thing.model = TextAt(a_reader, model + At::kModelPath, "a model's path");
				Clean(thing.model);
			}
		}
		return thing;
	}

	// One number that tells a copy's keywords from any others, without asking the heap for anything: where they lie, how
	// many there are, and which. If it had none, it's only where they'd lie, and nothing there is followed.
	std::uint64_t Wardrobe::Mark(Memory::Reader& a_reader, Address a_copy, bool a_deep) const
	{
		std::uint64_t mark = 14695981039346656037ULL;
		const auto    add = [&](std::uint64_t a_one) { mark = (mark ^ a_one) * 1099511628211ULL; };
		Address       words = 0;
		if (!a_reader.Load(a_copy + At::kCopyKeywords, words, "a copy's keywords")) {
			return 0;
		}
		add(words);
		if (a_deep && words != 0) {
			Memory::Block<0x10>     array;
			std::array<Address, 32> some{};
			if (!a_reader.Load(words + At::kKeywords, array, "a copy's keywords")) {
				return 0;
			}
			const auto list = array.At<Address>(0x00);
			const auto count = array.At<std::uint32_t>(0x08);
			const auto many = std::min<std::size_t>(count, some.size());
			if (many != 0 && list != 0 && !a_reader.Load(list, some.data(), many * sizeof(Address), "a copy's keywords")) {
				return 0;
			}
			add(count);
			std::ranges::for_each(some, add);
		}
		return mark | 1;
	}
}

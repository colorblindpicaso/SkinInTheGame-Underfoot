#include "Lists.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <map>
#include <utility>

namespace Lists
{
	namespace
	{
		constexpr std::size_t kLongestName = 259;  // Windows' own limit for a path, less its end
		constexpr std::size_t kLongestNote = 80;    // in the log,
		constexpr std::size_t kLongestWords = 400;  // and for a plugin that reads it
		constexpr std::size_t kLongestKind = 40;
		constexpr std::size_t kMostTold = 10;  // lines in the log about one list's faults; past that, only how many

		// Without the spaces at its ends. A line from a Windows file ends in a carriage return, and that
		// counts as one.
		[[nodiscard]] std::string_view Trimmed(std::string_view a_text) noexcept
		{
			constexpr std::string_view kSpaces = " \t\r\n\v\f";
			const auto                 first = a_text.find_first_not_of(kSpaces);
			return first == std::string_view::npos ? std::string_view{} : a_text.substr(first, a_text.find_last_not_of(kSpaces) - first + 1);
		}

		// Up to the next mark, and what's left after it.
		[[nodiscard]] std::string_view Next(std::string_view& a_rest, char a_mark) noexcept
		{
			const auto at = a_rest.find(a_mark);
			const auto field = a_rest.substr(0, at);
			a_rest = at == std::string_view::npos ? std::string_view{} : a_rest.substr(at + 1);
			return Trimmed(field);
		}

		// For the log: nothing that isn't a letter, a digit or a mark people write.
		[[nodiscard]] std::string Clean(std::string_view a_text, std::size_t a_most)
		{
			std::string text{ a_text.substr(0, a_most) };
			std::ranges::replace_if(text, [](char a_letter) { return static_cast<unsigned char>(a_letter) < ' ' || a_letter == '\x7F'; }, '?');
			return a_text.size() > a_most ? text + "..." : text;
		}

		// A number people wrote, with a point or a comma in it. Nothing if it's anything else.
		[[nodiscard]] std::optional<float> Number(std::string_view a_text)
		{
			std::string text{ a_text };
			std::ranges::replace(text, ',', '.');
			if (text.starts_with('+')) {
				text.erase(0, 1);
			}
			float      value = 0.0F;
			const auto end = text.data() + text.size();
			const auto [stopped, problem] = std::from_chars(text.data(), end, value, std::chars_format::fixed);
			return problem == std::errc{} && stopped == end && std::isfinite(value) ? std::optional{ value } : std::nullopt;
		}

		// An ID as people write it: up to eight hexadecimal digits, with 0x before them or without.
		[[nodiscard]] std::optional<std::uint32_t> Hexadecimal(std::string_view a_text)
		{
			if (a_text.starts_with("0x") || a_text.starts_with("0X")) {
				a_text.remove_prefix(2);
			}
			std::uint32_t value = 0;
			const auto    end = a_text.data() + a_text.size();
			const auto [stopped, problem] = std::from_chars(a_text.data(), end, value, 16);
			return !a_text.empty() && a_text.size() <= 8 && problem == std::errc{} && stopped == end ? std::optional{ value } : std::nullopt;
		}

		// What Windows can call a file, so nothing that would break up a line of the log.
		[[nodiscard]] bool IsPluginName(std::string_view a_name)
		{
			const auto name = Small(a_name);
			return name.size() > 4 && name.size() <= kLongestName && name == Clean(name, kLongestName) && name.find_first_of("/\\:*?\"<>") == std::string::npos && (name.ends_with(".esp") || name.ends_with(".esm") || name.ends_with(".esl"));
		}

		// Tells the log what's wrong with a list, or with the settings, the first few times. After that a line isn't
		// even put together. a_what: how its lines begin, before the list's name.
		class Faults
		{
		public:
			explicit Faults(const Teller& a_tell, std::string_view a_what = "list: ") :
				tell(a_tell), what(a_what)
			{}
			template <class MakeLine>
			void Tell(const std::string& a_file, const MakeLine& a_line)
			{
				if (++told[a_file] <= kMostTold) {
					tell(a_line());
				}
			}
			void End() const
			{
				for (const auto& [file, count] : told) {
					if (count > kMostTold) {
						tell(std::format("{}{}: {} more like these", what, file, count - kMostTold));
					}
				}
			}

		private:
			const Teller&                      tell;
			std::string_view                   what;
			std::map<std::string, std::size_t> told;
		};

		// Every line of a text, numbered from 1, without the mark some editors put at a file's start.
		void EachLine(std::string_view a_text, const std::function<void(std::size_t, std::string_view)>& a_each)
		{
			if (a_text.starts_with("\xEF\xBB\xBF")) {
				a_text.remove_prefix(3);
			}
			for (std::size_t number = 1; !a_text.empty(); ++number) {
				const auto end = a_text.find('\n');
				a_each(number, Trimmed(a_text.substr(0, end)));
				a_text = end == std::string_view::npos ? std::string_view{} : a_text.substr(end + 1);
			}
		}

		[[nodiscard]] bool InRange(float a_height) noexcept { return a_height >= kLowest && a_height <= kHighest; }
	}

	std::string Small(std::string_view a_text)
	{
		std::string text{ a_text };
		std::ranges::transform(text, text.begin(), [](char a_letter) { return a_letter >= 'A' && a_letter <= 'Z' ? static_cast<char>(a_letter - 'A' + 'a') : a_letter; });
		return text;
	}

	Line ReadLine(std::string_view a_text)
	{
		Line line;
		auto rest = Trimmed(a_text);
		if (rest.empty() || rest.starts_with('#')) {
			return line;
		}
		if (rest.find('|') == std::string_view::npos) {
			line.mistake = "there's no bar (|) in it";
			return line;
		}
		const auto plugin = Next(rest, '|');
		const auto id = Next(rest, '|');
		const auto kind = Next(rest, '|');
		const auto height = Next(rest, '|');
		if (!IsPluginName(plugin)) {
			line.mistake = std::format("\"{}\" isn't a plugin file's name", Clean(plugin, 40));
			return line;
		}
		const auto number = Hexadecimal(id);
		if (!number || *number == 0) {
			line.mistake = std::format("\"{}\" isn't an item's ID", Clean(id, 20));
			return line;
		}
		if (Number(kind)) {
			line.mistake = "its third field is a number: that's where the kind goes, and the height goes in the fourth";
			return line;
		}
		std::optional<float> units;
		if (!height.empty()) {
			units = Number(height);
			if (!units) {
				line.mistake = std::format("\"{}\" isn't a height", Clean(height, 20));
				return line;
			}
			if (!InRange(*units)) {
				line.mistake = std::format("a height runs from {} to {} units, and this is {}", kLowest, kHighest, *units);
				return line;
			}
		}
		if (kind.empty() && !units) {
			line.mistake = "it gives neither a kind nor a height";
			return line;
		}
		std::optional<bool> bare;
		const auto          word = Small(kind);
		if (!kind.empty()) {
			bare = word == "bare" || word == "none";
		}
		const auto note = Trimmed(rest);
		auto       words = note.substr(0, kLongestWords);
		if (words.size() != note.size()) {
			words = words.substr(0, words.rfind('|') + 1);  // up to its last whole field, since half a number is another number
		}
		line.item = Item{ std::string{ plugin }, *number, units, Clean(note, kLongestNote), bare, Clean(word, kLongestKind), std::string{ words } };
		return line;
	}

	std::string Entry::Where() const { return std::format("{}, line {}", file, line); }

	void ReadList(std::string_view a_file, std::string_view a_text, std::vector<Entry>& a_entries, const Teller& a_tell)
	{
		const std::string file{ a_file };
		Faults            faults(a_tell);
		std::size_t       items = 0;
		std::size_t       mistakes = 0;
		EachLine(a_text, [&](std::size_t a_number, std::string_view a_line) {
			auto line = ReadLine(a_line);
			if (line.item) {
				++items;
				a_entries.push_back(Entry{ std::move(*line.item), file, a_number });
			} else if (!line.mistake.empty()) {
				++mistakes;
				faults.Tell(file, [&] { return std::format("list: {}, line {}, does nothing: {}", file, a_number, line.mistake); });
			}
		});
		faults.End();
		a_tell(std::format("list: {}: {} item{}, {} mistake{}", file, items, items == 1 ? "" : "s", mistakes, mistakes == 1 ? "" : "s"));
	}

	Found Find(const Item& a_item, const LoadOrder& a_order)
	{
		const auto file = a_order.find(Small(a_item.plugin));
		if (file == a_order.end()) {
			return { std::nullopt, std::format("{} isn't loaded", a_item.plugin) };
		}
		// Eight digits copied from a tool begin with a place in somebody's load order. That's left off.
		const bool light = file->second.light;
		const auto own = light && (a_item.id >> 24) == 0xFE ? a_item.id & 0xFFF : a_item.id & 0xFFFFFF;
		if (own == 0) {
			return { std::nullopt, std::format("{:X} is no item's ID in {}", a_item.id, a_item.plugin) };
		}
		if (!light) {
			return { (file->second.index << 24) | own, {} };
		}
		if (own > 0xFFF) {
			return { std::nullopt, std::format("{} is a light plugin, whose items go no higher than FFF, and this is {:X}", a_item.plugin, own) };
		}
		return { 0xFE000000 | (file->second.index << 12) | own, {} };
	}

	Heights Gather(const std::vector<Entry>& a_entries, const LoadOrder& a_order, const Asked& a_what, const Teller& a_tell)
	{
		Heights                                        heights;
		Faults                                         faults(a_tell);
		std::unordered_map<std::uint32_t, std::string> before;  // where each item last got its height
		// How many lines each list has for each plugin that isn't loaded.
		std::map<std::pair<std::string_view, std::string_view>, std::size_t> missing;
		std::size_t number = 0;
		for (const auto& entry : a_entries) {
			++number;
			if (!a_order.contains(Small(entry.item.plugin))) {
				++missing[{ entry.file, entry.item.plugin }];
				continue;
			}
			auto found = Find(entry.item, a_order);
			const auto what = found.id ? a_what(*found.id) : What::kNothing;
			if (found.id && what == What::kNothing) {
				found = { std::nullopt, std::format("{} has nothing to wear, and no keyword, by the ID {:X} (that would be {:08X} in this game)", entry.item.plugin, entry.item.id, *found.id) };
			}
			if (!found.id) {
				faults.Tell(entry.file, [&] { return std::format("list: {}, does nothing: {}", entry.Where(), found.why); });
				continue;
			}
			const auto where = entry.Where();
			const auto from = entry.item.note.empty() ? where : std::format("{}: {}", where, entry.item.note);
			auto&      mine = heights.try_emplace(*found.id, Height{ std::nullopt, from, std::nullopt, what == What::kKeyword }).first->second;
			const auto last = before.find(*found.id);
			const bool replaces = entry.item.height && last != before.end();
			if (replaces || (entry.item.bare && mine.bare && entry.item.kind != mine.kind)) {
				faults.Tell(entry.file, [&] { return std::format("list: {} replaces {}: both are for {:08X}", where, replaces ? last->second : mine.kindFrom, *found.id); });
			}
			if (entry.item.height) {
				before.insert_or_assign(*found.id, where);
				mine.units = entry.item.height;
				mine.unitsAt = number;
				mine.from = from;
			}
			if (entry.item.bare) {
				mine.bare = entry.item.bare;
				mine.kind = entry.item.kind;
				mine.kindFrom = from;
				mine.kindAt = number;
			}
		}
		faults.End();
		std::size_t told = 0;
		for (const auto& [which, count] : missing) {
			if (++told > kMostTold) {
				a_tell(std::format("list: {} more like these", missing.size() - kMostTold));
				break;
			}
			a_tell(std::format("list: {}: {} isn't loaded, so its lines do nothing ({} of them)", which.first, which.second, count));
		}
		return heights;
	}
}

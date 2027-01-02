#include "Marks.h"

#include <algorithm>
#include <format>

namespace Marks
{
	namespace
	{
		constexpr std::string_view kMade = "[said in the game]";  // how a line that came from the page ends
		constexpr std::size_t      kLongestName = 50;             // of a thing's name, in the line's note

		constexpr std::string_view kHead =
			"# Your own list of footwear. The game's page writes your answers here, and you can write here, too.\r\n"
			"# One thing to a line: plugin file | ID | kind | height | note. The last line about a thing counts.\r\n"
			"# Its kind: shoes, socks, tape, bare (an outfit without shoes), none (nothing to do with her feet).\r\n";

		[[nodiscard]] std::string_view WordFor(Answer a_answer) noexcept
		{
			switch (a_answer) {
			case Answer::kShoes: return "shoes";
			case Answer::kSocks: return "socks";
			case Answer::kBare: return "bare";
			default: return "none";
			}
		}

		// The thing's name for the note: nothing in it may end the field or the line, and no letter of several bytes is cut
		// in two.
		[[nodiscard]] std::string Tidy(std::string_view a_name)
		{
			std::string name{ a_name.substr(0, kLongestName) };
			if (a_name.size() > kLongestName) {
				while (!name.empty() && (static_cast<unsigned char>(a_name[name.size()]) & 0xC0) == 0x80) {
					name.pop_back();
				}
			}
			std::ranges::replace_if(name, [](char a_letter) { return static_cast<unsigned char>(a_letter) < ' ' || a_letter == '\x7F' || a_letter == '|'; }, ' ');
			return name;
		}

		// How the file ends its lines: as it has done so far, or as Windows does.
		[[nodiscard]] std::string_view EndOf(std::string_view a_list) noexcept
		{
			const auto first = a_list.find('\n');
			return first == std::string_view::npos || (first != 0 && a_list[first - 1] == '\r') ? "\r\n" : "\n";
		}
	}

	std::optional<Said> Hear(float a_number) noexcept
	{
		constexpr std::uint32_t kHighest = 0xFFFF * 10 + 9;  // a float still counts by ones up there
		if (!(a_number >= 1.0F && a_number <= static_cast<float>(kHighest))) {
			return std::nullopt;
		}
		const auto whole = static_cast<std::uint32_t>(a_number);
		const Said said{ static_cast<Answer>(whole % 10), whole / 10 };
		if (static_cast<float>(whole) != a_number) {
			return std::nullopt;
		}
		switch (said.answer) {
		case Answer::kShoes:
		case Answer::kSocks:
		case Answer::kBare:
		case Answer::kNothing:
			return said;
		case Answer::kBack:
			return said.low == 0 ? std::optional{ said } : std::nullopt;
		}
		return std::nullopt;
	}

	Line LineFor(const Mark& a_mark, const Lists::LoadOrder& a_order)
	{
		const auto high = a_mark.id >> 24;
		const bool light = high == 0xFE;
		const auto place = light ? a_mark.id >> 12 & 0xFFF : high;
		const auto own = light ? a_mark.id & 0xFFF : a_mark.id & 0xFFFFFF;
		const auto file = std::ranges::find_if(a_order, [&](const auto& a_file) { return a_file.second.light == light && a_file.second.index == place; });
		if (file == a_order.end()) {
			return { std::nullopt, "it comes from no plugin file, so no list can name it" };
		}
		const auto word = WordFor(a_mark.answer);
		auto       text = std::format("{} | {:03X} | {} | | {} {}", file->first, own, word, Tidy(a_mark.name), kMade);
		// The list's own reader has the last word on it: a file's name can have a letter that no line can hold.
		const auto read = Lists::ReadLine(text);
		if (!read.item || read.item->plugin.size() != file->first.size() || read.item->id != own || read.item->kind != word) {
			return { std::nullopt, std::format("no line can hold it{}{}", read.mistake.empty() ? "" : ": ", read.mistake) };
		}
		return { std::move(text), {} };
	}

	std::string With(std::string_view a_list, std::string_view a_line)
	{
		const auto  end = EndOf(a_list);
		std::string list{ a_list.empty() ? kHead : a_list };
		if (!list.ends_with('\n')) {
			list += end;
		}
		list += a_line;
		list += end;
		return list;
	}

	std::optional<Without> WithoutLast(std::string_view a_list)
	{
		std::optional<Without> found;
		for (std::size_t at = 0; at < a_list.size();) {
			const auto next = std::min(a_list.find('\n', at), a_list.size() - 1) + 1;
			auto       line = a_list.substr(at, next - at);
			while (!line.empty() && static_cast<unsigned char>(line.back()) <= ' ') {
				line.remove_suffix(1);
			}
			if (line.ends_with(kMade) && !line.starts_with('#')) {
				found = Without{ std::string{ a_list.substr(0, at) } + std::string{ a_list.substr(next) }, std::string{ line } };
			}
			at = next;
		}
		return found;
	}

	bool IsPlain(std::string_view a_list) noexcept
	{
		return a_list.find('\0') == std::string_view::npos;
	}
}

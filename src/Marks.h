#pragma once

// The player's own word for a thing that nobody could place. A page of the mod's asks for it in the game, and the
// answer comes here as a number in a global (Globals.h). It goes into the player's own list, beside the log, as a line
// like any other's (Lists.h). So it counts for every character on this computer, nothing of it is in a save, and
// whoever likes can change it there by hand.
//
// Nothing here touches the game or a file: it's text in and text out, and all of it is tested outside.

#include "Lists.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Marks
{
	enum class Answer : std::uint32_t
	{
		kShoes = 1,
		kSocks = 2,
		kBare = 3,     // an outfit that leaves her feet bare
		kNothing = 4,  // it has nothing to do with her feet
		kBack = 9      // the last answer was wrong: its line goes again
	};

	// What the page writes: ten times the lower half of the thing's ID, and the answer. So an answer about one thing can
	// never count for another. Taking back is about no thing at all: a plain 9. The global goes to 0 once an answer has been
	// taken, and to kRefused if nothing could come of it, so that the page can say so.
	struct Said
	{
		Answer        answer{ Answer::kNothing };
		std::uint32_t low{ 0 };
	};
	inline constexpr float            kRefused = -1.0F;
	[[nodiscard]] std::optional<Said> Hear(float a_number) noexcept;

	// An answer, and the thing that it's about.
	struct Mark
	{
		Answer        answer{ Answer::kNothing };
		std::uint32_t id{ 0 };
		std::string   name;
	};

	// The line for it, or why there can't be one: a list goes by a plugin's name, and not everything has one.
	struct Line
	{
		std::optional<std::string> text;
		std::string                why;
	};
	[[nodiscard]] Line LineFor(const Mark& a_mark, const Lists::LoadOrder& a_order);

	// The player's list with that line at its end, or without the last one that came from the page. A list that isn't there
	// yet is an empty one. Every other line stays as it is, letter for letter.
	[[nodiscard]] std::string With(std::string_view a_list, std::string_view a_line);
	struct Without
	{
		std::string list;
		std::string line;  // the one that has gone
	};
	[[nodiscard]] std::optional<Without> WithoutLast(std::string_view a_list);

	// Whether a line can go into this file: one with a zero in it isn't plain text, or not in letters of one byte each.
	[[nodiscard]] bool IsPlain(std::string_view a_list) noexcept;
}

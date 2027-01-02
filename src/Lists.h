#pragma once

// The plain text files people write for this plugin: the footwear lists, one for each mod. Nothing
// here touches the game, so all of it is tested outside it.
//
// A list has one item to a line, five fields with a bar between them:
//
//     CanvasSneakers.esp | 801 | shoes | 0.30 | White (Over Cuff)
//
// the plugin file the item is in, the item's own ID in that file, what kind of footwear it is, how
// high it lifts her, and a note for people. A line that starts with # is a comment. The note may be
// left out, and either the kind or the height: a line without a height leaves the item's height as an
// earlier list has it. Two plugins read these lists, and this file is the same in both. The lift goes by the
// heights, and of the kinds it asks for two: "bare", an outfit without shoes, and "none", a thing that has
// nothing to do with her feet. Underfoot goes by the kinds, all of them.
//
// The ID may be a keyword's, too. Its line speaks for everything that carries that keyword, but for what an
// item's own line says of it:
//
//     BarefootOutfits.esp | 800 | bare | | every outfit without shoes

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Lists
{
	// Heights are in the game's own units; one is 1.428 centimeters. Below nothing, an item lowers
	// her: some bodies' bare soles sit a little too high.
	inline constexpr float kLowest = -2.0F;
	inline constexpr float kHighest = 20.0F;

	using Teller = std::function<void(std::string_view)>;  // takes a line for the log

	struct Item
	{
		std::string          plugin;
		std::uint32_t        id{ 0 };
		std::optional<float> height;
		std::string          note;
		std::optional<bool>  bare;  // whether its kind is "bare" or "none"; nothing, if the line gives no kind
		std::string          kind{};  // the word itself, in small letters
		std::string          words{};  // the note whole, as far as a plugin reads one: it may say something for the plugin first
	};

	// What one line says: an item, a mistake, or neither (a comment, or nothing).
	struct Line
	{
		std::optional<Item> item;
		std::string         mistake;
	};
	[[nodiscard]] Line ReadLine(std::string_view a_text);

	// An item, and where it was read.
	struct Entry
	{
		Item        item;
		std::string file;
		std::size_t line{ 0 };
		[[nodiscard]] std::string Where() const;  // "CanvasSneakers.txt, line 3"
	};

	// Reads a whole list. Its mistakes go to the log, and the other lines still count.
	void ReadList(std::string_view a_file, std::string_view a_text, std::vector<Entry>& a_entries, const Teller& a_tell);

	// A plugin file the game has loaded: whether it's a light one, and its place among its kind.
	struct Loaded
	{
		bool          light{ false };
		std::uint32_t index{ 0 };
	};
	using LoadOrder = std::unordered_map<std::string, Loaded>;  // by the file's name in small letters

	// An item's ID in the running game, or why it has none.
	struct Found
	{
		std::optional<std::uint32_t> id;
		std::string                  why;
	};
	[[nodiscard]] Found Find(const Item& a_item, const LoadOrder& a_order);

	// What the lists say, by the items' and the keywords' IDs in the running game.
	struct Height
	{
		std::optional<float> units;            // nothing, if the lists only say what it is
		std::string          from;             // for the log: "CanvasSneakers.txt, line 3: White (Over Cuff)"
		std::optional<bool>  bare{};           // whether it isn't on her feet, by the last line that gives its kind
		bool                 keyword{ false };
		std::size_t          unitsAt{ 0 };     // which line of all gave the height, and which the kind. If two keywords of
		std::size_t          kindAt{ 0 };      // one thing are listed, the later counts
		std::string          kind{};           // the last line's own word for what it is
		std::string          kindFrom{};       // for the log, as from is: where that line stands
	};
	using Heights = std::unordered_map<std::uint32_t, Height>;

	// Puts the lists together. Where two lines give the same item a height, or two different kinds, the later one
	// counts, and the log says so; the lists come by their files' names. A line does nothing if its plugin isn't loaded or
	// has nothing to wear and no keyword by that ID, and the log says that too: once for a plugin that isn't
	// loaded, however many lines it has.
	enum class What
	{
		kNothing,  // that a list could be about
		kArmor,
		kKeyword
	};
	using Asked = std::function<What(std::uint32_t)>;  // what the running game has by this ID
	[[nodiscard]] Heights Gather(const std::vector<Entry>& a_entries, const LoadOrder& a_order, const Asked& a_what, const Teller& a_tell);

	[[nodiscard]] std::string Small(std::string_view a_text);  // in small letters
}

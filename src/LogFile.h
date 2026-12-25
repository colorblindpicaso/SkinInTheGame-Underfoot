#pragma once

// The log: a text file, fresh at each launch.
//
// A line is put together first, and then goes to the file's end in one piece, by one call to Windows, which
// keeps such calls apart by itself. So no line ever waits for another here, and one that breaks off in the
// middle, by a fault, leaves nothing behind that the next would trip over. All that the threads share is a
// few counts.
//
// Every plugin of Skin in the Game has this file byte for byte: a change to it is a change to all of them.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string_view>

namespace LogFile
{
	// How much it may hold: a mistake in a plugin must not fill anyone's disk.
	struct Room
	{
		std::uint64_t    session{ 20000 };  // lines, and the last of them says that it is
		std::uint64_t    minute{ 300 };
		std::uint64_t    kept{ 10 };        // of a minute's, for the lines that have this in them:
		std::string_view words;
		std::string_view end;               // what the last line says of what comes after it
	};

	// Opens it, empty. a_name stands in every line, and has to stay where it is, as the words in a_room have to.
	// False if it can't be opened; then nothing is ever written.
	[[nodiscard]] bool Open(const std::filesystem::path& a_path, std::string_view a_name, const Room& a_room) noexcept;

	// Writes a line, if there's room for one; a_always: whether there is or not, for the last word of a plugin
	// that stops. True if the session's last line has just gone.
	bool Write(std::string_view a_line, bool a_always = false) noexcept;

	// What it has counted, for the tests.
	struct Counts
	{
		std::atomic<std::uint64_t> lines{ 0 };
		std::atomic<std::uint64_t> inMinute{ 0 };
		std::atomic<std::uint64_t> leftOut{ 0 };  // of a minute that was full
		std::atomic<std::uint64_t> lost{ 0 };     // that Windows didn't take: the disk is full, say
		std::atomic<std::int64_t>  minute{ 0 };   // when this minute began, by the steady clock
		std::atomic<bool>          full{ false };
	};
	extern Counts g_counts;
}

#pragma once

// What the game has loaded: its plugin files, each with its place in the load order, and the IDs of
// everything that can be worn and of every keyword. The lists need the first to turn "801 in
// CanvasSneakers.esp" into an ID of this game's, and the others to tell a typing mistake from an item.

#include "Lists.h"
#include "Memory.h"

#include <string>
#include <unordered_set>

namespace Order
{
	// TESDataHandler, next-gen's, as alandtse's CommonLibF4 has it at 15f504e (MIT). Layout.cpp checks
	// these too. An array is its data, its room and its size.
	namespace At
	{
		inline constexpr std::size_t   kForms = 0x68;       // an array for each kind of form
		inline constexpr std::uint32_t kArmorKind = 0x1D;
		inline constexpr std::uint32_t kKeywordKind = 0x04;
		inline constexpr std::size_t   kFiles = 0xFC0;      // the full plugins
		inline constexpr std::size_t   kLightFiles = 0xFD8;  // and the light ones
		inline constexpr std::size_t   kArrayBytes = 0x18;
		inline constexpr std::size_t   kArraySize = 0x10;
		inline constexpr std::size_t   kFormID = 0x14;
		// TESFile: its name, and its place among the full plugins or the light ones
		inline constexpr std::size_t   kFileName = 0x70;
		inline constexpr std::size_t   kFileNameBytes = 260;
		inline constexpr std::size_t   kFileIndex = 0x370;
		inline constexpr std::size_t   kLightIndex = 0x372;
	}

	struct Loaded
	{
		Lists::LoadOrder                  files;
		std::unordered_set<std::uint32_t> armors;
		std::unordered_set<std::uint32_t> keywords;
		std::uint32_t                     full{ 0 };
		std::uint32_t                     light{ 0 };
		std::uint32_t                     astray{ 0 };  // how many files say another place than the one they're found in
	};

	// Reads them from TESDataHandler, which has no class record of its own, so it's judged by what's in
	// it. Empty if it worked. Otherwise what wasn't as it should be, and nothing of it is used.
	[[nodiscard]] std::string Read(Memory::Reader& a_reader, const Memory::Image& a_image, Memory::Address a_handler, Loaded& a_loaded);
}

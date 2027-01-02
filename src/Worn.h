#pragma once

// What the player has on, thing by thing: from the table that the game draws her clothes by, with what each
// thing's record says of it, and what's this one copy's own. A change at the workbench can take a keyword off
// a copy, or give it one, and then the record no longer tells the truth about it.
//
// It reads, and never writes. It's only for a pass that the child guard has cleared, on the game's main thread:
// on any other the game could take the table apart meanwhile.

#include "Memory.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace Worn
{
	using Memory::Address;
	using Clock = std::chrono::steady_clock;

	// The game's layouts, next-gen's (1.10.984), as alandtse's CommonLibF4 has them at 15f504e (MIT).
	namespace At
	{
		// The player: the table her clothes are drawn from. The skin on a race, and on a base record
		inline constexpr std::size_t kBiped = 0x428;
		inline constexpr std::size_t kRaceSkin = 0x60;
		inline constexpr std::size_t kBaseSkin = 0x150;

		// BipedAnim: its slots, and in each: the form, what's this copy's own if there's anything, and the model that's drawn
		inline constexpr std::size_t kSlots = 0x10;
		inline constexpr std::size_t kSlotSize = 0x58;
		inline constexpr std::size_t kSlotForm = 0x00;
		inline constexpr std::size_t kSlotCopy = 0x08;
		inline constexpr std::size_t kSlotModel = 0x20;

		// Any form's ID. An armor's name, and its keywords: an array and then its length. A copy's keywords, and a form of
		// keywords by itself. A model's path
		inline constexpr std::size_t kFormID = 0x14;
		inline constexpr std::size_t kName = 0x70;
		inline constexpr std::size_t kArmorKeywords = 0x218;
		inline constexpr std::size_t kCopyKeywords = 0x28;
		inline constexpr std::size_t kKeywords = 0x10;
		inline constexpr std::size_t kModelPath = 0x08;
	}

	inline constexpr std::size_t kSlotCount = 32;  // the slots that clothes can take, 30 to 61

	struct Thing
	{
		std::uint32_t              id{ 0 };
		std::uint32_t              slots{ 0 };       // a bit for each, from slot 30 on
		bool                       suit{ false };    // a piece of power armor
		bool                       changed{ false }; // this copy's keywords aren't its record's
		std::vector<std::uint32_t> keywords;         // this copy's
		std::vector<std::uint32_t> before;           // and its record's
		std::string                name;
		std::string                model;
		std::string                odd;  // what lies where the copy's keywords should be, if it's something else: for the log
	};

	class Wardrobe
	{
	public:
		enum class Saw
		{
			kFault,    // something couldn't be read
			kNoTable,  // there's no table of her clothes just now, or not even her skin is in it, so nobody knows
			kSame,     // what it was the last time
			kAnew
		};
		// Looks at the table, and reads what's in it if it has changed. If nothing has, the heap is asked for nothing.
		[[nodiscard]] Saw Look(Memory::Reader& a_reader, const Memory::Image& a_image, Address a_player, Address a_race, Address a_base, Clock::time_point a_now);

		[[nodiscard]] const std::vector<Thing>& Things() const noexcept { return things; }  // her skin isn't among them, nor are parts of other things
		void                                    Forget();

	private:
		[[nodiscard]] Thing         Read(Memory::Reader& a_reader, const Memory::Image& a_image, std::size_t a_slot, bool& a_watch, bool& a_deep) const;
		[[nodiscard]] std::uint64_t Mark(Memory::Reader& a_reader, Address a_copy, bool a_deep) const;

		using Pointers = std::array<Address, kSlotCount>;
		bool                                  known{ false };
		Pointers                              forms{};
		Pointers                              copies{};
		Pointers                              models{};
		std::array<std::uint64_t, kSlotCount> marks{};  // what tells a copy's keywords from others; 0 if there's no copy
		std::array<bool, kSlotCount>          deep{};   // whether it had keywords of its own
		Clock::time_point                     looked{};
		std::vector<Thing>                    things;
	};
}

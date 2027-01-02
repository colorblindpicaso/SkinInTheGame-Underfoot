#pragma once

// Underfoot: what the player stands on, and how far she falls, told to Skin in the Game's scripts.
//
// On each pass this reads her character controller: the material and the layer that hold her up, how
// she moves, and the water's height. From those it settles what's under her (Ground.h) and writes it
// into one global of the mod's own, whenever that one says something else. When she lands from high
// enough, it offers the landing to the scripts through a few more, and they decide what comes of it.
//
// It says what she has on her feet, too, in a global of its own (Feet.h). That's by the lists that people write, and by
// what the things themselves say.
//
// It reads the player and no one else. Someone she stands on is "a body", and nothing more is read or
// said of them, whoever it is. Before it reads anything of hers but her race, it asks the child guard
// about her (Guard.h), and for a child, or any doubt, it does nothing but say "no reading".
//
// It knows the game's layouts only as the offsets below, so it can be run outside the game against a
// made-up one, which is how it was tested. Layout.cpp checks each offset against the library's own
// headers when the plugin is built.

#include "Feet.h"
#include "Globals.h"
#include "Ground.h"
#include "Guard.h"
#include "Marks.h"
#include "Materials.h"
#include "Memory.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Underfoot
{
	using Ground::Clock;
	using Memory::Address;

	// The game's layouts, next-gen's (1.10.984), as alandtse's CommonLibF4 has them at 15f504e (MIT).
	namespace At
	{
		// The player, an Actor: her race and her base record are the guard's (Guard.h)
		inline constexpr std::size_t kCell = 0xB8;         // the cell she's in
		inline constexpr std::size_t kCellWorld = 0xC8;    // and in that, the world it's a part of: none indoors
		inline constexpr std::size_t kPosition = 0xD0;     // three numbers
		inline constexpr std::size_t kProcess = 0x300;     // her AIProcess
		inline constexpr std::size_t kMiddleHigh = 0x08;   // in it: its middle-high data
		inline constexpr std::size_t kController = 0x3E0;  // and in that: her bhkCharacterController

		// The controller, from the first byte that's read to the last
		inline constexpr std::size_t kFirst = 0x270;
		inline constexpr std::size_t kEnd = 0x424;
		inline constexpr std::size_t kSupport = 0x271;       // whether something holds her up: 0 no, 1 she slides on it, 2 yes
		inline constexpr std::size_t kMotion = 0x2C0;        // how she moves (Ground::Motion)
		inline constexpr std::size_t kMotionCount = 0x2F0;   // and for how many of the physics' steps
		inline constexpr std::size_t kWaterHeight = 0x320;   // these three in the physics' own meters
		inline constexpr std::size_t kFallStart = 0x328;
		inline constexpr std::size_t kFallTime = 0x32C;      // seconds
		inline constexpr std::size_t kContacts = 0x388;
		inline constexpr std::size_t kMaterial = 0x41C;
		inline constexpr std::size_t kLayer = 0x420;
	}

	struct Sources
	{
		Memory::Image image;
		Address       playerSlot{ 0 };  // where the game keeps its pointer to the player
		std::uint32_t mainThread{ 0 };
	};

	// What makes water count: ankle deep it's wet, and from knee deep it breaks a fall. In the game's units.
	inline constexpr float kWetDepth = 10.0F;
	inline constexpr float kBreaksFall = 35.0F;
	inline constexpr float kLeastToTell = 70.0F;  // a landing from a meter or more gets a line in the log

	class Runner
	{
	public:
		Runner(const Sources& a_sources, Materials::Teller a_tell);

		// Reads what it needs of the game's records, once its data has loaded: until then, and if it can't,
		// there's no reading. a_handler is TESDataHandler.
		void Learn(Address a_handler);

		// The lists of footwear, and which plugins are the game's own (Feet.h).
		void Give(Lists::Heights a_lines, std::unordered_set<std::uint32_t> a_games) { feet.Give(std::move(a_lines), std::move(a_games)); }

		// After a load or a new game: forgets what it knew of her, says "no reading" until the ground has
		// settled anew, and takes no landing from before for a new one.
		void Restart();

		// One pass. Empty if all is well. Otherwise the plugin is to stop for the session, and this is why.
		[[nodiscard]] std::string Pass(Clock::time_point a_now, std::uint32_t a_thread);
		void                      Paused() noexcept  // a pass that came while a save was loading
		{
			++minute.paused;
			astray = {};
		}

		// Says "no reading", and takes back a landing that nobody has taken: a script must never act on what's
		// from before. For a load, and for a plugin that stops. a_feet: what it says of her feet then.
		void Quiet(Feet::Kind a_feet = Feet::Kind::kNone);

		// For a plugin that has stopped, once the game's data has loaded anew: finds the globals again, so that
		// it can still say so.
		void FindGlobals(Address a_handler);

		// For the tests.
		[[nodiscard]] Ground::Kind Settled() const noexcept { return settler.Settled(); }
		[[nodiscard]] Feet::Kind   Wears() const noexcept { return feet.Settled(); }

		// The player's answer from the page, if one came in the last pass. It's given out once, and whoever has it writes it
		// into the player's own list, or says that it couldn't be (main.cpp).
		[[nodiscard]] std::optional<Marks::Mark> TakeMark() noexcept { return std::exchange(marked, std::nullopt); }
		void                                     RefuseMark() { Set(Globals::Which::kMark, Marks::kRefused); }

		// Whether there's a global for what she has on her feet. Without it nothing of her clothes is read.
		[[nodiscard]] bool ReadsFeet() const noexcept { return shelf.Has(Globals::Which::kFootwear); }

	private:
		// What a pass reads of her.
		struct Reading
		{
			bool           runs{ false };  // the physics' steps have gone on since the last pass: the game isn't paused
			std::uint32_t  material{ 0 };
			std::int32_t   layer{ 0 };
			std::int32_t   contacts{ 0 };
			std::uint8_t   support{ 0 };
			Ground::Motion motion{ Ground::Motion::kOnGround };
			std::uint32_t  motionFor{ 0 };
			float          water{ 0.0F };  // the water's height, as the physics has it
			float          fallStart{ 0.0F };
			float          fallTime{ 0.0F };
			float          height{ 0.0F };  // hers in the world
		};

		// Where in the game's worlds she is.
		struct Place
		{
			Address world{ 0 };  // or, indoors, the cell; 0 if there's none to be seen
			float   x{ 0.0F };
			float   y{ 0.0F };
		};

		// What that comes to.
		struct Under
		{
			bool                              held{ false };  // something holds her up
			bool                              body{ false };
			const Materials::Material*        material{ nullptr };
			std::optional<Ground::Kind>       kind;           // nothing: this pass says nothing of the ground
			std::optional<Ground::Landing>    landing;
			std::optional<float>              depth;          // of the water where she stands, if there's any
		};

		struct Minute
		{
			std::optional<Clock::time_point> from;
			std::uint32_t passes{ 0 };
			std::uint32_t main{ 0 };  // of them, on the game's main thread
			std::uint32_t paused{ 0 };
			std::uint32_t uncleared{ 0 };
			std::uint32_t absent{ 0 };  // without the way to her controller
			std::uint32_t air{ 0 };
			std::uint32_t raw{ 0 };      // times the material or the layer under her changed
			std::uint32_t settled{ 0 };
			std::uint32_t written{ 0 };  // times the ground's global was written
			std::uint32_t landings{ 0 };
			std::uint32_t offered{ 0 };
			Clock::duration took{};       // by the clock: all of its passes,
			Clock::duration guards{};     // the guard's part of that,
			Clock::duration longest{};    // and the longest pass
		};

		[[nodiscard]] bool  Look(Reading& a_reading);
		[[nodiscard]] bool  Cleared(Address a_player);
		[[nodiscard]] bool  Controls(Address a_controller);
		[[nodiscard]] bool  Moved(Address a_player, float& a_height);
		[[nodiscard]] Under Judge(const Reading& a_reading) const;
		void                Lose();                                      // she can't be read: no reading, and nothing under way
		void                Set(Globals::Which a_which, float a_value);  // one that can't be written ends the session, and nothing's written after it
		void                Follow(float a_serial, float a_seen);
		[[nodiscard]] std::optional<float> Value(Globals::Which a_which);
		[[nodiscard]] float Counts(const Ground::Fall& a_fall);
		void                Withdraw(float a_seen);
		void                Say(const Reading& a_reading, const Under& a_under);
		void                Meet(const Reading& a_reading, const Under& a_under);
		void                Land(const Reading& a_reading);
		void                Write();
		void                Hear();                       // the page's answer
		void                Show(const Feet::Stranger* a_thing);  // what the page asks about
		void                Match(Clock::duration a_ran);
		void                EndMinute(Clock::time_point a_now);
		[[nodiscard]] bool        Body(std::uint32_t a_material, std::int32_t a_layer) const;
		[[nodiscard]] std::string About(std::uint32_t a_material, std::int32_t a_layer) const;

		Sources            sources;
		Materials::Teller  tell;
		Memory::Reader     reader;
		std::string        broken;  // what ends the session, if it isn't a fault
		bool               unwritten{ false };  // a write has failed, in this pass

		Materials::Catalog catalog;
		Globals::Shelf     shelf;
		bool               known{ false };  // the records have been read

		Guard::Asker  asker;
		Guard::Answer guard;  // at the last pass
		Address       hers{ 0 };  // the player, if the guard has cleared her in this very pass

		Feet::Runner               feet;
		Feet::Stranger             shown;   // what the page asks about, as the globals have it. Its ID is 0 if there's nothing
		std::optional<Marks::Mark> marked;

		Ground::Settler                   settler;
		Ground::Faller                    faller;
		Address                           controller{ 0 };  // as it was at the last pass, to be compared with
		std::string                       kind;             // of controller, told in the log
		std::uint32_t                     lastMaterial{ 0 };
		std::int32_t                      lastLayer{ 0 };
		std::uint32_t                     changes{ 0 };  // of the two, since the ground's last line
		std::optional<Place>              place;         // where she was at the last pass
		Clock::duration                   step{};        // from that pass to this one, a tenth of a second at most
		Clock::duration                   astray{};      // for how long on end her controller has made no sense
		std::unordered_set<std::int32_t>  ways;          // of moving that this build doesn't know, each told once
		std::unordered_set<std::uint32_t> strangers;     // materials that no form has, each told once
		std::vector<std::uint32_t>        threads;
		std::uint32_t                     landings{ 0 };
		bool                              recorded{ false };  // the game's own record of a fall has agreed with ours, in this session
		bool                              offered{ false };  // one of them waits for the scripts
		float                             last{ 0.0F };      // the highest number of one so far: none is used twice
		std::optional<float>              withdrawn;         // the number of one that nobody took in time
		Clock::duration                   waited{};          // for how long the one on offer has waited, while the world runs
		std::uint32_t                     steps{ 0 };        // the physics' steps, at the last pass that saw them
		std::optional<Clock::time_point>  passed;            // and when that was
		Minute                            minute;
	};
}

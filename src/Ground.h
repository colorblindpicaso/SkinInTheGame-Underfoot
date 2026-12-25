#pragma once

// What's under her, in the few words the scripts need, and when that has truly changed; and her falls:
// where one begins, where it ends, and how far down that was. Nothing here touches the game, so all of
// it is tested outside it.

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>

namespace Ground
{
	using Clock = std::chrono::steady_clock;

	inline constexpr float kUnitsPerMeter = 70.0F;  // the game's units in a meter: what turns the physics' heights into the world's

	// The ground, as the global has it. The scripts read 1 to 3 as hard.
	enum class Kind : std::int32_t
	{
		kNone = -1,    // no reading
		kSoft = 0,
		kStone = 1,
		kWood = 2,
		kMetal = 3,
		kWet = 4,
		kOther = 5,
		kUnknown = 6   // a material that no form of the game's carries
	};
	[[nodiscard]] std::string_view NameOf(Kind a_kind) noexcept;

	// How a thing takes a landing: what the chance of a broken leg is multiplied by is the scripts' own.
	enum class Landing : std::uint32_t
	{
		kHard = 0,
		kSomeGive = 1,
		kSoft = 2,
		kCushioning = 3,
		kWater = 4,  // deep enough to break the fall
		kBody = 5    // someone, whoever it is: rolled as soft
	};
	[[nodiscard]] std::string_view NameOf(Landing a_landing) noexcept;

	// How she moves, by her controller (the library's hknpCharacterState).
	enum class Motion : std::int32_t
	{
		kOnGround = 0,
		kJumping = 1,
		kInAir = 2,
		kClimbing = 3,
		kFlying = 4,
		kSwimming = 5,
		kFloating = 6
	};
	[[nodiscard]] constexpr bool Airborne(Motion a_motion) noexcept { return a_motion == Motion::kJumping || a_motion == Motion::kInAir; }
	[[nodiscard]] constexpr bool Afloat(Motion a_motion) noexcept { return a_motion == Motion::kSwimming || a_motion == Motion::kFloating; }
	[[nodiscard]] std::string_view NameOf(Motion a_motion) noexcept;

	// The ground follows a new kind only once that kind has held for this long under her feet. A door's
	// threshold flips between two every few hundredths of a second and never holds that long, so it
	// changes nothing.
	inline constexpr auto kSettles = std::chrono::milliseconds(250);
	inline constexpr auto kLongestStep = std::chrono::milliseconds(100);  // a pause between two passes counts as no more than this

	class Settler
	{
	public:
		// What a pass found under her, or nothing if she's in the air or on something that says nothing.
		// True if the ground has settled on another kind than before.
		bool Feed(std::optional<Kind> a_kind, Clock::time_point a_now) noexcept;

		// No reading, from here on: what comes next has to settle anew.
		void Forget() noexcept;

		[[nodiscard]] Kind Settled() const noexcept { return settled; }

	private:
		Kind                settled{ Kind::kNone };
		std::optional<Kind> next;            // what's under her now, as long as it holds
		bool                stood{ false };  // the last pass had something under her
		Clock::time_point   last{};
		Clock::duration     held{};
	};

	// A fall, from the highest she was to where she landed.
	struct Fall
	{
		double                 top{ 0.0 };
		double                 low{ 0.0 };
		double                 seconds{ 0.0 };  // off the ground
		bool                   intoWater{ false };
		std::optional<Landing> on;             // what she landed on, or nothing if she touched nothing in time
		std::uint32_t          material{ 0 };  // and what that was
		std::int32_t           layer{ 0 };
		float                  gameStart{ 0.0F };  // the game's own record of it: where it began, in the physics' own meters
		float                  gameTime{ 0.0F };   // and how long

		[[nodiscard]] double Drop() const noexcept { return top > low ? top - low : 0.0; }
	};

	// What a pass tells the watcher of falls.
	struct Step
	{
		Motion                 motion{ Motion::kOnGround };
		double                 height{ 0.0 };  // hers in the world
		std::optional<Landing> under;          // how what's under her takes a landing, if there's something under her
		std::uint32_t          material{ 0 };
		std::int32_t           layer{ 0 };
		float                  gameStart{ 0.0F };
		float                  gameTime{ 0.0F };
	};

	// How far she can rise or fall between two passes, in units: as fast as anything falls, in no more than the longest
	// step, and never less than the first. More is no fall but a change of place: a script, or the console, has put her
	// there.
	inline constexpr double kLongestLeap = 250.0;
	inline constexpr double kFastestFall = 8000.0;  // units a second
	inline constexpr auto   kTouches = std::chrono::milliseconds(100);  // how long a landing waits to learn what it's on

	class Faller
	{
	public:
		enum class Did : std::uint32_t
		{
			kNothing,
			kLanded,   // a fall is over: Last() has it
			kDropped,  // one was forgotten: she flies, or was moved somewhere else
		};

		// The next pass.
		Did Feed(const Step& a_step, Clock::time_point a_now) noexcept;

		// Forgets a fall that's under way, or one that waits for its ground.
		void Forget() noexcept;

		[[nodiscard]] const Fall& Last() const noexcept { return fall; }
		[[nodiscard]] bool        UnderWay() const noexcept { return falling || waiting; }

	private:
		bool              falling{ false };
		bool              waiting{ false };  // down, but nothing under her has been seen yet
		Clock::time_point from{};
		Clock::time_point landed{};
		Clock::time_point last{};
		double            height{ 0.0 };  // at the last pass
		Fall              fall;
	};
}

#include "Ground.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Ground
{
	std::string_view NameOf(Kind a_kind) noexcept
	{
		switch (a_kind) {
		case Kind::kNone:
			return "no reading";
		case Kind::kSoft:
			return "soft";
		case Kind::kStone:
			return "stone";
		case Kind::kWood:
			return "wood";
		case Kind::kMetal:
			return "metal";
		case Kind::kWet:
			return "wet";
		case Kind::kOther:
			return "other";
		default:
			return "unknown";
		}
	}

	std::string_view NameOf(Landing a_landing) noexcept
	{
		switch (a_landing) {
		case Landing::kHard:
			return "hard";
		case Landing::kSomeGive:
			return "some give";
		case Landing::kSoft:
			return "soft";
		case Landing::kCushioning:
			return "cushioning";
		case Landing::kWater:
			return "deep water";
		default:
			return "a body";
		}
	}

	std::string_view NameOf(Motion a_motion) noexcept
	{
		constexpr std::array<std::string_view, 7> kNames{ "on the ground", "jumping", "in the air", "climbing", "flying", "swimming", "floating" };
		const auto                                which = static_cast<std::size_t>(a_motion);
		return which < kNames.size() ? kNames[which] : "a state that isn't known";
	}

	bool Settler::Feed(std::optional<Kind> a_kind, Clock::time_point a_now) noexcept
	{
		const auto step = std::clamp<Clock::duration>(a_now - last, Clock::duration::zero(), kLongestStep);
		const bool steady = stood;  // time counts only between two passes that both had something under her
		last = a_now;
		stood = a_kind.has_value();
		if (!a_kind) {
			return false;  // in the air nothing counts, and nothing's lost
		}
		if (next != a_kind) {
			next = a_kind;
			held = Clock::duration::zero();
		} else if (steady) {
			held += step;
		}
		if (held < kSettles || settled == *a_kind) {
			return false;
		}
		settled = *a_kind;
		return true;
	}

	void Settler::Forget() noexcept { *this = Settler{}; }

	Faller::Did Faller::Feed(const Step& a_step, Clock::time_point a_now) noexcept
	{
		const auto before = std::exchange(height, a_step.height);
		const auto since = std::chrono::duration<double>(std::min<Clock::duration>(a_now - std::exchange(last, a_now), kLongestStep)).count();
		const bool leapt = std::abs(a_step.height - before) > std::max(kLongestLeap, kFastestFall * since);
		const auto ends = [&](const Step& a_on) {
			fall.on = a_on.under;
			fall.material = a_on.material;
			fall.layer = a_on.layer;
			waiting = false;
			return Did::kLanded;
		};
		if (Airborne(a_step.motion)) {
			// Up again before anything was seen under her: the landing is told as it stands, and the next pass opens the next fall.
			if (waiting) {
				return ends(Step{});
			}
			if (!falling) {
				falling = true;
				from = a_now;
				fall = {};
				fall.top = fall.low = a_step.height;
			} else if (leapt) {
				Forget();
				height = a_step.height;
				last = a_now;
				return Did::kDropped;
			}
			fall.top = std::max(fall.top, a_step.height);
			fall.gameStart = a_step.gameStart;
			fall.gameTime = a_step.gameTime;
			return Did::kNothing;
		}
		if (falling) {
			falling = false;
			if (leapt || (a_step.motion != Motion::kOnGround && !Afloat(a_step.motion))) {
				return Did::kDropped;
			}
			fall.low = a_step.height;
			fall.seconds = std::chrono::duration<double>(a_now - from).count();
			fall.intoWater = Afloat(a_step.motion);
			landed = a_now;
			waiting = true;
		}
		if (waiting && (a_step.under || fall.intoWater || a_now - landed >= kTouches)) {
			return ends(a_step);
		}
		return Did::kNothing;
	}

	void Faller::Forget() noexcept { *this = Faller{}; }
}

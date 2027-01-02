#include "Underfoot.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <string_view>
#include <utility>

namespace Underfoot
{
	using Ground::Kind;
	using Ground::Landing;
	using Ground::Motion;
	using Globals::Which;

	namespace
	{
		constexpr float         kNoWater = -1.0e9F;  // the physics' height for "no water here" is far below this
		constexpr float         kFurthest = 1.0e7F;  // units from the world's origin
		constexpr float         kLongestStride = 500.0F;  // units to the side from one pass to the next: past that she was put there
		constexpr std::uint8_t  kSlides = 1;              // of kSupport: she slides on what holds her up
		constexpr std::uint8_t  kStands = 2;
		constexpr std::int32_t  kLastMotion = 6;      // of the ways that Ground.h knows
		constexpr std::int32_t  kLastOfAll = 10;      // the physics has room for eleven, and a game may use any of them
		constexpr std::uint32_t kStrangersTold = 64;  // a session
		constexpr std::size_t   kThreadsTold = 8;
		constexpr auto          kAstray = std::chrono::seconds(1);  // a controller that's being made may read as anything, but not for this long on end
		constexpr float         kLastSerial = 1.6e7F;  // a float counts by ones a little past this
		constexpr float         kPassedOver = 100.0F;  // landings' numbers, at a load
		constexpr float         kLeastToProve = 140.0F;  // a fall that shows whether the game's own record is one: two meters
		constexpr auto          kWaits = std::chrono::seconds(10);  // how long a landing is on offer while the world runs
		constexpr int           kUnseen = 6;           // while she can't be read the game may be paused, so that time counts for so much less
	}

	Runner::Runner(const Sources& a_sources, Materials::Teller a_tell) :
		sources(a_sources), tell(std::move(a_tell)), feet(tell)
	{}

	void Runner::Learn(Address a_handler)
	{
		known = false;
		auto problem = shelf.Find(reader, sources.image, a_handler, tell);  // first, so that a plugin that stops can still say so in this data's own globals
		tell(asker.Prove(reader, sources.image, a_handler));
		if (problem.empty()) {
			problem = catalog.Read(reader, sources.image, a_handler, tell);
		}
		if (!problem.empty()) {
			broken = std::format("the game's records don't read as they should: {}", problem);
			return;
		}
		known = true;
		Restart();
	}

	void Runner::Restart()
	{
		// The next pass asks the guard anew, and since its answer is another one then, reads nothing more. So
		// that pass forgets all that a pass without a reading forgets: what had settled, a fall, nonsense.
		guard = {};
		place.reset();
		lastMaterial = 0;
		lastLayer = 0;
		withdrawn.reset();
		feet.Restart();
		marked.reset();
		Quiet(feet.Settled());
		// A number that was withdrawn is in no save, and a script that was saved while it took one still has
		// it. So the numbers go on from the highest so far, this session's and the save's, with some to spare.
		last += kPassedOver;
	}

	void Runner::Quiet(Feet::Kind a_feet)
	{
		unwritten = false;
		Set(Which::kGround, static_cast<float>(std::to_underlying(Kind::kNone)));
		Set(Which::kFootwear, static_cast<float>(Kinds::Number(a_feet)));
		shown = {};
		for (const auto which : { Which::kThingHigh, Which::kThingLow, Which::kThingSlot, Which::kMark }) {  // an answer from before could be about another thing
			Set(which, 0.0F);
		}
		offered = false;
		const auto serial = shelf.Get(reader, sources.image, Which::kFallSerial);
		const auto seen = shelf.Get(reader, sources.image, Which::kFallSeen);
		if (serial && seen) {
			last = std::max({ last, *serial, *seen });
			if (*serial != *seen) {
				Withdraw(*seen);
			}
		}
	}

	// A number above the highest so far can only be a save's own, that has come after the word that it had loaded. The next
	// one goes past that, with some to spare.
	void Runner::Follow(float a_serial, float a_seen)
	{
		if (const auto highest = std::max(a_serial, a_seen); highest > last) {
			last = highest + kPassedOver;
			tell(std::format("landing: the numbers have come to stand at {:g} and {:g}, which is no landing of this session's. The next goes above {:g}", a_serial, a_seen, last));
		}
	}

	// One of our globals. If it was there and it doesn't answer any more, the session ends: something else may lie there now.
	std::optional<float> Runner::Value(Which a_which)
	{
		auto value = shelf.Get(reader, sources.image, a_which);
		if (!value && shelf.Has(a_which) && broken.empty()) {
			broken = std::format("{} isn't there any more, or holds no number", shelf.NameOf(a_which));
		}
		return value;
	}

	void Runner::FindGlobals(Address a_handler)
	{
		static_cast<void>(shelf.Find(reader, sources.image, a_handler, [](std::string_view) {}));
	}

	void Runner::Set(Which a_which, float a_value)
	{
		if (unwritten || !shelf.Has(a_which) || shelf.Put(reader, sources.image, a_which, a_value)) {
			return;
		}
		unwritten = true;
		if (broken.empty()) {
			broken = "one of our own globals can't be written";
		}
	}

	void Runner::Lose()
	{
		settler.Forget();
		faller.Forget();
		controller = 0;
	}

	std::string Runner::Pass(Clock::time_point a_now, std::uint32_t a_thread)
	{
		if (!minute.from) {
			minute.from = a_now;
		} else if (a_now - *minute.from >= std::chrono::minutes(1)) {
			EndMinute(a_now);
		}
		// How long it takes, for the minute's line.
		struct Watch
		{
			Minute&           minute;
			Clock::time_point from{ Clock::now() };
			~Watch()
			{
				const auto took = Clock::now() - from;
				minute.took += took;
				minute.longest = std::max(minute.longest, took);
			}
		};
		const Watch watch{ minute };
		unwritten = false;
		++minute.passes;
		minute.main += a_thread == sources.mainThread ? 1 : 0;
		if (threads.size() < kThreadsTold && std::ranges::find(threads, a_thread) == threads.end()) {
			threads.push_back(a_thread);
			tell(std::format("passes come on thread {}, {}", a_thread, a_thread == sources.mainThread ? std::string{ "the game's main thread" } : std::format("not the game's main thread, which is {}", sources.mainThread)));
		}
		if (!known) {
			return reader.Fault().empty() ? broken : reader.Fault();
		}

		step = passed ? std::clamp<Clock::duration>(a_now - *passed, Clock::duration::zero(), Ground::kLongestStep) : Clock::duration::zero();
		passed = a_now;
		auto    ran = step / kUnseen;  // the time that an offer has waited
		Reading reading;
		hers = 0;
		if (Look(reading)) {
			ran = reading.runs ? step : Clock::duration::zero();  // the world stands still in menus, and her controller's steps with it
			const auto under = Judge(reading);
			if (under.held && (reading.material != lastMaterial || reading.layer != lastLayer)) {
				++minute.raw;
				++changes;
				lastMaterial = reading.material;
				lastLayer = reading.layer;
			}
			Meet(reading, under);
			if (settler.Feed(under.kind, a_now)) {
				++minute.settled;
				Say(reading, under);
			}
			minute.air += Ground::Airborne(reading.motion) ? 1 : 0;
			switch (faller.Feed({ reading.motion, reading.height, under.landing, reading.material, reading.layer, reading.fallStart, reading.fallTime }, a_now)) {
			case Ground::Faller::Did::kLanded:
				Land(reading);
				break;
			case Ground::Faller::Did::kDropped:
				tell(std::format("fall: forgotten, since she's {} or was moved somewhere else", Ground::NameOf(reading.motion)));
				break;
			default:
				break;
			}
		} else {
			Lose();
		}
		if (shelf.Has(Which::kFootwear)) {
			if (guard.says != Guard::Says::kClear) {
				feet.Lose();
			} else if (hers != 0 && a_thread == sources.mainThread) {
				feet.Look(sources.image, hers, a_now);
			}
		}
		const auto stops = [&] { return reader.Fault().empty() ? broken : reader.Fault(); };
		if (auto why = stops(); !why.empty()) {
			return why;  // a pass that went wrong writes nothing more
		}
		Write();
		if (shelf.HasMarks() && a_thread == sources.mainThread) {  // an answer has the lists read again, and the game's records with them
			Hear();
			Show(feet.Unplaced());
		}
		if (auto why = stops(); !why.empty()) {
			return why;
		}
		Match(ran);
		return stops();
	}

	// --- Her.

	// The player, if she's there to be read: first the child guard's word, and then the way to her
	// controller, one step after another, each looked at before it's followed.
	bool Runner::Look(Reading& a_reading)
	{
		const auto strayed = std::exchange(astray, Clock::duration::zero());  // a look that comes to anything else begins it anew
		Address    player = 0;
		if (!reader.Load(sources.playerSlot, player, "the player's slot") || player == 0) {
			++minute.absent;
			return false;
		}
		if (const auto& her = reader.ClassAt(sources.image, player); her.name != "PlayerCharacter") {
			if (reader.Fault().empty()) {
				broken = std::format("the player's slot holds an object of class \"{}\"", her.name);
			}
			return false;
		}
		if (!Cleared(player)) {
			++minute.uncleared;
			return false;
		}
		hers = player;
		Address process = 0;
		Address middle = 0;
		Address now = 0;
		if (!reader.Load(player + At::kProcess, process, "her process") || process == 0 || !reader.Load(process + At::kMiddleHigh, middle, "her process's middle-high data") || middle == 0 ||
			!reader.Load(middle + At::kController, now, "her controller") || now == 0) {
			++minute.absent;
			return false;
		}
		if (!Controls(now)) {
			return false;
		}
		if (now != controller) {
			faller.Forget();  // a fall is hers in one controller, from its top to its end
			controller = now;
		}
		Memory::Block<At::kEnd - At::kFirst> bytes;
		if (!reader.Load(now + At::kFirst, bytes, "her controller")) {
			return false;
		}
		if (Moved(player, a_reading.height)) {
			if (faller.UnderWay()) {
				tell("fall: forgotten, since she was moved somewhere else");
			}
			faller.Forget();
		}
		if (!reader.Fault().empty()) {
			return false;
		}
		const auto motion = bytes.At<std::int32_t>(At::kMotion - At::kFirst);
		a_reading.support = bytes.At<std::uint8_t>(At::kSupport - At::kFirst);
		a_reading.motionFor = bytes.At<std::uint32_t>(At::kMotionCount - At::kFirst);
		a_reading.runs = std::exchange(steps, a_reading.motionFor) != a_reading.motionFor;
		a_reading.water = bytes.At<float>(At::kWaterHeight - At::kFirst);
		a_reading.fallStart = bytes.At<float>(At::kFallStart - At::kFirst);
		a_reading.fallTime = bytes.At<float>(At::kFallTime - At::kFirst);
		a_reading.contacts = bytes.At<std::int32_t>(At::kContacts - At::kFirst);
		a_reading.material = bytes.At<std::uint32_t>(At::kMaterial - At::kFirst);
		a_reading.layer = bytes.At<std::int32_t>(At::kLayer - At::kFirst);
		a_reading.motion = static_cast<Motion>(motion);
		if (motion < 0 || motion > kLastOfAll || a_reading.support > kStands) {
			astray = strayed + (a_reading.runs ? step : Clock::duration::zero());  // a paused game leaves it as it is
			if (astray >= kAstray) {
				broken = std::format("her controller says that she moves in way {} and is held up in way {}, and there are no such ways", motion, a_reading.support);
			}
			return false;
		}
		if (motion > kLastMotion) {
			if (ways.insert(motion).second) {
				tell(std::format("ground: she moves in way {}, which this build doesn't know. There's no reading while she does", motion));
			}
			return false;
		}
		return std::isfinite(a_reading.height) && std::abs(a_reading.height) < kFurthest;
	}

	// Whether the child guard clears her, asked in full at every pass. The pass that finds another answer than
	// the last one's says so in the log, and reads nothing more: nothing comes between a clear answer and the
	// reads it allows.
	bool Runner::Cleared(Address a_player)
	{
		const auto from = Clock::now();
		auto       answer = asker.Ask(reader, sources.image, a_player);
		minute.guards += Clock::now() - from;
		if (!reader.Fault().empty()) {
			return false;
		}
		if (answer != guard) {
			tell(std::format("child guard: {}{}", Guard::Words(answer), answer.says == Guard::Says::kClear ? "" : ". There's no reading for her"));
			guard = std::move(answer);
			return false;
		}
		return guard.says == Guard::Says::kClear;
	}

	// Whether that's one of the game's two character controllers. The way to hers leads to the part of it
	// that's a bhkCharacterController, and that needn't be where the whole object begins.
	bool Runner::Controls(Address a_controller)
	{
		const auto& its = reader.ClassAt(sources.image, a_controller);
		const auto  whole = std::string_view{ its.name }.substr(0, its.name.find('+'));
		const auto  part = its.Where("bhkCharacterController");
		if (!reader.Fault().empty()) {
			return false;
		}
		if ((whole != "bhkCharProxyController" && whole != "bhkCharRigidBodyController") || (part && *part != its.within)) {
			broken = std::format("where her character controller should be there's an object of class \"{}\"", its.name);
			return false;
		}
		if (its.name != kind) {
			kind = its.name;
			tell(std::format("her controller is a {}", kind));
		}
		return true;
	}

	// Where she stands, and whether she was put there: another world, another room, or further off to the
	// side than a pass can take her. Under the open sky she goes from cell to cell and stays in her world.
	bool Runner::Moved(Address a_player, float& a_height)
	{
		std::array<float, 3> at{};
		Address              cell = 0;
		Address              world = 0;
		if (!reader.Load(a_player + At::kPosition, at, "where she stands") || !reader.Load(a_player + At::kCell, cell, "her cell")) {
			return false;
		}
		a_height = at[2];
		if (cell != 0 && reader.ClassAt(sources.image, cell).name == "TESObjectCELL" && reader.Load(cell + At::kCellWorld, world, "her cell's world") && world == 0) {
			world = cell;
		}
		const auto was = std::exchange(place, Place{ world, at[0], at[1] });
		if (!was) {
			return false;
		}
		if (world == 0) {
			place->world = was->world;  // between two places she's in none
		}
		return place->world != was->world || !(std::abs(at[0] - was->x) <= kLongestStride && std::abs(at[1] - was->y) <= kLongestStride);
	}

	// --- The ground.

	// What a reading comes to. Water outranks what lies under it, and a body is a body whatever it's
	// made of: so nothing here can tell one from another.
	Runner::Under Runner::Judge(const Reading& a_reading) const
	{
		Under under;
		under.held = (a_reading.support == kStands || a_reading.support == kSlides) && (a_reading.material != 0 || a_reading.layer != 0);
		if (a_reading.water > kNoWater && std::isfinite(a_reading.water)) {
			under.depth = a_reading.water * Ground::kUnitsPerMeter - a_reading.height;
		}
		const bool afloat = Ground::Afloat(a_reading.motion);
		if (under.held) {
			under.material = catalog.Find(a_reading.material);
			under.body = Body(a_reading.material, a_reading.layer);
			if (under.body) {
				under.kind = Kind::kSoft;
				under.landing = Landing::kBody;
			} else {
				under.kind = under.material ? under.material->kind : Kind::kUnknown;
				under.landing = under.material ? under.material->landing : Landing::kHard;
				// The game's ramps over its stairs mostly carry the stairs' own material. One that doesn't says nothing.
				if (a_reading.layer == Materials::kStairs && (under.kind == Kind::kOther || under.kind == Kind::kUnknown)) {
					under.kind.reset();
				}
			}
		}
		if (afloat || (under.depth && *under.depth >= kWetDepth)) {
			under.kind = Kind::kWet;
		}
		if (afloat || (under.depth && *under.depth >= kBreaksFall)) {
			under.landing = Landing::kWater;
		}
		return under;
	}

	bool Runner::Body(std::uint32_t a_material, std::int32_t a_layer) const
	{
		const auto material = catalog.Find(a_material);
		return catalog.Body(a_layer) || (material && material->landing == Landing::kBody);
	}

	// What it is, for the log. A body is that and no more: not even what it's made of.
	std::string Runner::About(std::uint32_t a_material, std::int32_t a_layer) const
	{
		if (Body(a_material, a_layer)) {
			return "a body";
		}
		const auto material = catalog.Find(a_material);
		return material ? std::format("{:08X} \"{}\" ({}), layer {}", material->form, material->name, material->how, a_layer) : std::format("material 0x{:08X}, which no form has, layer {}", a_material, a_layer);
	}

	// A material that no form has, told once, so that it can be looked up whose it is.
	void Runner::Meet(const Reading& a_reading, const Under& a_under)
	{
		if (a_under.held && !a_under.body && !a_under.material && strangers.size() < kStrangersTold && strangers.insert(a_reading.material).second) {
			tell(std::format("ground: she's on material 0x{:08X}, layer {}, which no form of the game's has", a_reading.material, a_reading.layer));
		}
	}

	void Runner::Say(const Reading& a_reading, const Under& a_under)
	{
		const auto settled = settler.Settled();
		tell(std::format("ground: {}, {} | on {} | water: {} | {}, held up in way {} by {} contacts | {} changes under her since the last such line", std::to_underlying(settled), Ground::NameOf(settled),
			a_under.held ? About(a_reading.material, a_reading.layer) : std::string{ "nothing" }, !a_under.depth ? std::string{ "none here" } : *a_under.depth >= 0.0F ? std::format("{:.1f} units deep", *a_under.depth) : std::format("{:.1f} units below her feet", -*a_under.depth),
			Ground::NameOf(a_reading.motion), a_reading.support, a_reading.contacts, std::exchange(changes, 0)));
	}

	// The global follows what's settled, whoever wrote into it last.
	void Runner::Write()
	{
		const auto value = static_cast<float>(std::to_underlying(settler.Settled()));
		if (const auto now = Value(Which::kGround); now && *now != value) {
			Set(Which::kGround, value);
			++minute.written;
		}
		const auto feetNow = static_cast<float>(Kinds::Number(feet.Settled()));
		if (const auto now = Value(Which::kFootwear); now && *now != feetNow) {
			Set(Which::kFootwear, feetNow);
		}
	}

	// The page's answer is about the thing that the globals named when it came: so it's taken before they name another.
	void Runner::Hear()
	{
		const auto number = Value(Which::kMark);
		if (!number || *number == 0.0F || *number == Marks::kRefused) {
			return;
		}
		const auto said = Marks::Hear(*number);
		const bool clear = guard.says == Guard::Says::kClear;
		const bool about = said && (said->answer == Marks::Answer::kBack || (shown.id != 0 && said->low == (shown.id & 0xFFFF)));
		if (!clear || !about) {
			RefuseMark();
			tell(std::format("mark: {:.0f} came from the page, and {}", *number, !clear ? "she may not be read" : said ? "it's not about what the page has now" : "that's no answer"));
			return;
		}
		Set(Which::kMark, 0.0F);
		marked = Marks::Mark{ said->answer, shown.id, shown.name };
	}

	// A global holds sixteen bits exactly, and a whole ID not always.
	void Runner::Show(const Feet::Stranger* a_thing)
	{
		if (const auto id = a_thing ? a_thing->id : 0U; id != shown.id) {
			shown = a_thing ? *a_thing : Feet::Stranger{};
		}
		for (const auto& [which, value] : { std::pair{ Which::kThingHigh, shown.id >> 16 }, std::pair{ Which::kThingLow, shown.id & 0xFFFF }, std::pair{ Which::kThingSlot, shown.slot } }) {
			if (const auto now = Value(which); now && *now != static_cast<float>(value)) {
				Set(which, static_cast<float>(value));
			}
		}
	}

	// --- Falls.

	// The landing's number and the number the scripts last took differ only while one of this session's is on
	// offer, and then the number is the one it was offered under. A save made while they were taking one could
	// bring back two that differ, and with them a landing from another day: then the plugin's own follows theirs.
	// So it does when nobody takes a landing: the scripts are woken by the difference, and one that never ended
	// would never wake them again. Its number isn't used again, so scripts that come to it late can't take the
	// next one for it.
	void Runner::Match(Clock::duration a_ran)
	{
		if (!shelf.HasFalls()) {
			return;
		}
		const auto serial = Value(Which::kFallSerial);
		const auto seen = Value(Which::kFallSeen);
		if (!serial || !seen) {
			return;
		}
		const bool ours = offered && *serial == last;
		Follow(*serial, *seen);
		if (*serial == *seen) {
			offered = false;
			return;
		}
		waited += a_ran;
		if (ours && waited < kWaits) {
			return;
		}
		offered = false;
		if (ours) {
			tell(std::format("landing: number {:g} wasn't taken in ten seconds, so it's withdrawn", *serial));
			withdrawn = serial;
		} else if (withdrawn && *seen == *withdrawn) {
			tell(std::format("landing: number {:g} was taken after all, late", *seen));
			withdrawn.reset();
		}
		Withdraw(*seen);
	}

	// Nothing's on offer: the two numbers agree, and what was on offer has no height any more, should a
	// script be halfway through taking it.
	void Runner::Withdraw(float a_seen)
	{
		Set(Which::kFallUnits, 0.0F);
		Set(Which::kFallSerial, a_seen);
	}

	// How far the landing counts for. The game keeps its own record of where a fall began. If something carried her through
	// the air, ours has the ride in it, and the game's may not: so it's never more than the game's own, and nothing if the
	// game has her begin no higher than she landed. That record counts once it has shown what it is, though: once in this
	// session, in a fall of two meters or more, it has begun nearer to where ours did than to where she landed.
	float Runner::Counts(const Ground::Fall& a_fall)
	{
		const auto  ours = static_cast<float>(a_fall.Drop());
		const float theirs = a_fall.gameStart * Ground::kUnitsPerMeter - static_cast<float>(a_fall.low);
		if (!std::isfinite(theirs)) {
			return ours;
		}
		if (!recorded && ours >= kLeastToProve && std::abs(ours - theirs) < ours / 2) {
			recorded = true;
			tell(std::format("landing: the game's own record of a fall agrees with ours, {:.1f} units and {:.1f}. From here on none counts for more than the game's", theirs, ours));
		}
		return recorded ? std::clamp(theirs, 0.0F, ours) : ours;
	}

	// She's down. From high enough, and if the scripts have taken the last one, the landing is offered: how
	// far, onto what, and last of all its number, which is what they look at.
	void Runner::Land(const Reading& a_reading)
	{
		const auto& fall = faller.Last();
		const auto  drop = static_cast<float>(fall.Drop());
		const float counts = Counts(fall);
		const bool  less = counts < drop - 1.0F;  // worth a word in the log
		const auto  on = fall.intoWater ? Landing::kWater : fall.on.value_or(Landing::kHard);
		++landings;
		++minute.landings;

		std::string offer;
		const auto  floor = Value(Which::kFallFloor);
		const auto  serial = Value(Which::kFallSerial);
		const auto  seen = Value(Which::kFallSeen);
		if (!shelf.HasFalls() || !floor || !serial || !seen) {
			offer = "not offered: there are no globals to offer it in";
		} else if (counts < *floor) {
			offer = std::format("not offered: {} under {:g} units", less ? std::format("by the game's own it's {:.1f},", counts) : std::string{ "it's" }, *floor);
		} else if (*serial != *seen) {
			offer = std::format("not offered: number {:g} hasn't been taken yet", *serial);
		} else if (Follow(*serial, *seen); last >= kLastSerial) {
			offer = "not offered: there are no numbers left";
		} else {
			last = std::floor(last) + 1.0F;
			Set(Which::kFallUnits, counts);
			Set(Which::kFallClass, static_cast<float>(std::to_underlying(on)));
			Set(Which::kFallSerial, last);
			offered = !unwritten;
			waited = {};
			minute.offered += offered ? 1 : 0;
			offer = !offered ? std::string{ "not offered: one of the globals can't be written" } : std::format("offered as number {:g}{}", last, less ? std::format(", for the {:.1f} units of the game's own", counts) : std::string{});
		}
		if (drop < kLeastToTell) {
			return;
		}
		const auto onto = on == Landing::kWater ? std::string{} : fall.on ? ", on " + About(fall.material, fall.layer) : std::string{ ", on nothing that was seen" };
		const auto own = [](float a_meters) { return std::isfinite(a_meters) ? std::format("{:.2f} m ({:.1f} units)", a_meters, a_meters * Ground::kUnitsPerMeter) : std::string{ "nothing" }; };
		tell(std::format("landing {}: {:.2f} m ({:.1f} units), from {:.1f} to {:.1f} in {:.2f} s | the game's own: from {}, {:.2f} s | {} ({}){} | now {}, held up in way {}, for {} steps | {}", landings, drop / Ground::kUnitsPerMeter, drop, fall.top, fall.low, fall.seconds, own(fall.gameStart),
			fall.gameTime, std::to_underlying(on), Ground::NameOf(on), onto, Ground::NameOf(a_reading.motion), a_reading.support, a_reading.motionFor, offer));
	}

	void Runner::EndMinute(Clock::time_point a_now)
	{
		const auto& m = minute;
		const auto  micro = [](Clock::duration a_time) { return std::chrono::duration<double, std::micro>(a_time).count(); };
		const auto  each = [&](Clock::duration a_all) { return micro(a_all) / std::max(m.passes, 1U); };
		tell(std::format("minute: {:.1f} seconds, {} passes, {} of them on the game's main thread; {} while a save loaded, {} without the guard's word, {} without the way to her controller, {} in the air; under her {} changes and {} settled, the global written {} times; {} landings, {} offered; {:.1f} microseconds a pass, {:.1f} of them the guard's, and {:.1f} the longest",
			std::chrono::duration<double>(a_now - *m.from).count(), m.passes, m.main, m.paused, m.uncleared, m.absent, m.air, m.raw, m.settled, m.written, m.landings, m.offered, each(m.took), each(m.guards), micro(m.longest)));
		minute = {};
		minute.from = a_now;
	}
}

#include "Globals.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <vector>

namespace Globals
{
	using Memory::Address;

	namespace
	{
		constexpr std::uint32_t kMostGlobals = 262144;  // more than this: a misread
		constexpr std::uint16_t kLongestName = 256;
		constexpr std::uint32_t kConstant = 0x40;  // of a global's flags

		// The mod's own names, and the ones its test records have until it's released.
		constexpr std::array<std::string_view, 2>      kFamilies{ "SITG_GroundUnderfoot", "DMT_GroundUnderfoot1" };
		constexpr std::array<std::string_view, 6>      kEnds{ "", "_FallUnits", "_FallClass", "_FallSerial", "_FallSeen", "_FallFloorUnits" };
		constexpr std::array<std::array<std::string_view, 5>, 2> kFootwears{ {
			{ "SITG_FootwearKind", "SITG_FootwearThingHigh", "SITG_FootwearThingLow", "SITG_FootwearThingSlot", "SITG_FootwearMark" },
			{ "DMT_FootwearKind1", "DMT_FootwearThingHigh1", "DMT_FootwearThingLow1", "DMT_FootwearThingSlot1", "DMT_FootwearMark1" },
		} };

		[[nodiscard]] std::string FullName(std::size_t a_family, std::size_t a_which)
		{
			return a_which < kEnds.size() ? std::format("{}{}", kFamilies[a_family], kEnds[a_which]) : std::string{ kFootwears[a_family][a_which - kEnds.size()] };
		}
	}

	bool Shelf::HasFalls() const noexcept
	{
		return std::ranges::all_of(found.begin() + 1, found.begin() + kEnds.size(), [](Address a_at) { return a_at != 0; });
	}

	bool Shelf::HasMarks() const noexcept
	{
		return std::ranges::all_of(found.begin() + kEnds.size(), found.end(), [](Address a_at) { return a_at != 0; });
	}

	std::string Shelf::Find(Memory::Reader& a_reader, const Memory::Image& a_image, Address a_handler, const Materials::Teller& a_tell)
	{
		found = {};
		ids = {};
		if (a_handler == 0) {
			return "TESDataHandler isn't there";
		}
		std::vector<Address> forms;
		if (auto problem = Materials::ReadArray(a_reader, a_handler + Materials::At::kForms + At::kKind * Materials::At::kArrayBytes, kMostGlobals, "the game's list of globals", forms); !problem.empty()) {
			return problem;
		}
		std::array<std::array<std::string, kCount>, kFamilies.size()> names;
		for (std::size_t of = 0; of < names.size(); ++of) {
			for (std::size_t i = 0; i < kCount; ++i) {
				names[of][i] = Materials::Small(FullName(of, i));
			}
		}
		std::array<std::array<Address, kCount>, kFamilies.size()>       all{};
		std::array<std::array<std::uint32_t, kCount>, kFamilies.size()> numbers{};
		std::array<std::array<std::uint32_t, kCount>, kFamilies.size()> times{};
		std::size_t                                                     odd = 0;
		std::string                                                     first;  // what the first of those is
		for (const auto form : forms) {
			if (form == 0) {
				continue;
			}
			if (const auto& its = a_reader.ClassAt(a_image, form); its.name != "TESGlobal") {
				if (!a_reader.Fault().empty()) {
					return a_reader.Fault();
				}
				first = odd++ == 0 ? its.name : first;
				continue;  // left alone, as long as nearly all of them are what they should be
			}
			Address       text = 0;
			std::uint16_t length = 0;
			if (!a_reader.Load(form + At::kName, text, "a global's name") || !a_reader.Load(form + At::kNameLength, length, "a global's name")) {
				return a_reader.Fault();
			}
			if (text == 0 || length == 0 || length > kLongestName) {
				continue;  // the game has some without a name
			}
			std::string name(length, '\0');
			if (!a_reader.Load(text, name.data(), name.size(), "a global's name")) {
				return a_reader.Fault();
			}
			name = Materials::Small(name.c_str());
			for (std::size_t of = 0; of < names.size(); ++of) {
				const auto which = static_cast<std::size_t>(std::ranges::find(names[of], name) - names[of].begin());
				if (which == kCount) {
					continue;
				}
				std::uint32_t flags = 0;
				if (!a_reader.Load(form + At::kFlags, flags, "a global's flags") || !a_reader.Load(form + At::kFormID, numbers[of][which], "a global's number")) {
					return a_reader.Fault();
				}
				all[of][which] = ++times[of][which] == 1 && (flags & kConstant) == 0 ? form : 0;
			}
		}
		if (odd * 10 > forms.size()) {
			return std::format("{} of the {} in the game's list of globals aren't any: the first is a \"{}\"", odd, forms.size(), first);
		}
		// All of them from one family: the mod's own if it has the ground's, and otherwise the tests'.
		family = times[0][0] != 0 ? 0 : 1;
		found = all[family];
		ids = numbers[family];
		std::string missing;
		std::string alone;
		for (std::size_t i = 0; i < kCount; ++i) {
			if (times[family][i] == 0) {
				missing += std::format("{}{}", missing.empty() ? "; not there: " : ", ", FullName(family, i));
			} else if (found[i] == 0) {
				alone += std::format("; {} is {}, so it's left alone", FullName(family, i), times[family][i] > 1 ? "there more than once" : "constant");
			}
		}
		if (odd != 0) {
			alone += std::format("; {} in the list aren't globals and are left alone, the first a \"{}\"", odd, first);
		}
		if (family == 0 && times[1][0] != 0) {
			alone += std::format("; {} is there too, and is left alone", kFamilies[1]);
		}
		a_tell(std::format("globals: {} looked through{}{}{}{}", forms.size(), Has(Which::kGround) && HasFalls() ? std::format("; the ground's six are there, as {}", kFamilies[family]) : std::string{}, missing, alone,
			std::format("{}{}", !Has(Which::kGround) ? ". The ground goes unwritten" : HasFalls() ? "" : ". No landing is offered", !Has(Which::kFootwear) ? ". What she has on isn't read" : HasMarks() ? "" : ". No page asks about a thing that nobody can place")));
		return {};
	}

	std::string Shelf::NameOf(Which a_which) const { return FullName(family, Index(a_which)); }

	bool Shelf::Still(Memory::Reader& a_reader, const Memory::Image& a_image, std::size_t a_which) const
	{
		const auto    at = found[a_which];
		std::uint32_t id = 0;
		return at != 0 && a_reader.ClassAt(a_image, at).name == "TESGlobal" && a_reader.Load(at + At::kFormID, id, "one of our globals") && id == ids[a_which];
	}

	std::optional<float> Shelf::Get(Memory::Reader& a_reader, const Memory::Image& a_image, Which a_which) const
	{
		float value = 0.0F;
		if (!Still(a_reader, a_image, Index(a_which)) || !a_reader.Load(found[Index(a_which)] + At::kValue, value, "one of our globals") || !std::isfinite(value)) {
			return std::nullopt;
		}
		return value;
	}

	bool Shelf::Put(Memory::Reader& a_reader, const Memory::Image& a_image, Which a_which, float a_value) const
	{
		return Still(a_reader, a_image, Index(a_which)) && Memory::Store(found[Index(a_which)] + At::kValue, a_value);
	}
}

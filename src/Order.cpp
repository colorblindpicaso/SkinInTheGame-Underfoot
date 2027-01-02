#include "Order.h"

#include <algorithm>
#include <format>
#include <vector>

namespace Order
{
	namespace
	{
		using Memory::Address;

		// Past these, a number is a misread and nothing more is read by it.
		constexpr std::uint32_t kMostFull = 0xFE;  // FE and FF begin the IDs of light plugins, and of what the game makes itself
		constexpr std::uint32_t kMostLight = 0x1000;
		constexpr std::uint32_t kMostForms = 500000;

		// One of the handler's arrays of pointers, whole.
		[[nodiscard]] std::string ReadArray(Memory::Reader& a_reader, Address a_at, std::uint32_t a_most, std::string_view a_what, std::vector<Address>& a_pointers)
		{
			Memory::Block<At::kArrayBytes> array;
			if (!a_reader.Load(a_at, array, a_what)) {
				return a_reader.Fault();
			}
			const auto data = array.At<Address>(0x00);
			const auto size = array.At<std::uint32_t>(At::kArraySize);
			if (size > a_most) {
				return std::format("{} reads as {} long", a_what, size);
			}
			if (size != 0 && data == 0) {
				return std::format("{} isn't there", a_what);
			}
			a_pointers.resize(size);
			return size == 0 || a_reader.Load(data, a_pointers.data(), size * sizeof(Address), a_what) ? std::string{} : a_reader.Fault();
		}

		// Each file knows its own place in the load order, and that's what its items' IDs are made of (as in
		// F4SE's own ModInfo). It should be the place it's found in, too: how many aren't is for the log.
		[[nodiscard]] std::string ReadFiles(Memory::Reader& a_reader, Address a_at, bool a_light, Lists::LoadOrder& a_files, std::uint32_t& a_count, std::uint32_t& a_astray)
		{
			const auto           what = a_light ? std::string_view{ "the game's list of light plugins" } : std::string_view{ "the game's list of full plugins" };
			std::vector<Address> files;
			if (auto problem = ReadArray(a_reader, a_at, a_light ? kMostLight : kMostFull, what, files); !problem.empty()) {
				return problem;
			}
			for (std::uint32_t i = 0; i < files.size(); ++i) {
				std::array<char, At::kFileNameBytes> name{};
				std::uint8_t                         index = 0;
				std::uint16_t                        lightIndex = 0;
				if (!a_reader.Load(files[i] + At::kFileName, name.data(), name.size(), "a plugin's name") || !a_reader.Load(files[i] + At::kFileIndex, index, "a plugin's place") || !a_reader.Load(files[i] + At::kLightIndex, lightIndex, "a plugin's place")) {
					return a_reader.Fault();
				}
				name.back() = '\0';
				const std::string_view text{ name.data() };
				const auto             place = a_light ? std::uint32_t{ lightIndex } : std::uint32_t{ index };
				if (text.size() < 5 || text[text.size() - 4] != '.') {
					return std::format("{}: number {} has no name", what, i);
				}
				if (place >= (a_light ? kMostLight : kMostFull)) {
					return std::format("{}: number {} says that it's number {}", what, i, place);
				}
				a_astray += place != i ? 1 : 0;
				a_files.insert_or_assign(Lists::Small(text), Lists::Loaded{ a_light, place });
			}
			a_count = static_cast<std::uint32_t>(files.size());
			return {};
		}

		// The IDs of all forms of one kind. The first of them shows whether they're of the class they should be.
		[[nodiscard]] std::string ReadForms(Memory::Reader& a_reader, const Memory::Image& a_image, Address a_handler, std::uint32_t a_kind, std::string_view a_class, std::string_view a_what, std::unordered_set<std::uint32_t>& a_ids)
		{
			std::vector<Address> forms;
			if (auto problem = ReadArray(a_reader, a_handler + At::kForms + a_kind * At::kArrayBytes, kMostForms, a_what, forms); !problem.empty()) {
				return problem;
			}
			std::erase(forms, Address{ 0 });
			if (!forms.empty()) {
				if (const auto& first = a_reader.ClassAt(a_image, forms.front()); first.name != a_class) {
					return a_reader.Fault().empty() ? std::format("{} begins with a \"{}\"", a_what, first.name) : a_reader.Fault();
				}
			}
			a_ids.reserve(forms.size());
			for (const auto form : forms) {
				std::uint32_t id = 0;
				if (!a_reader.Load(form + At::kFormID, id, "a form's ID")) {
					return a_reader.Fault();
				}
				a_ids.insert(id);
			}
			return {};
		}
	}

	std::string Read(Memory::Reader& a_reader, const Memory::Image& a_image, Address a_handler, Loaded& a_loaded)
	{
		if (auto problem = ReadFiles(a_reader, a_handler + At::kFiles, false, a_loaded.files, a_loaded.full, a_loaded.astray); !problem.empty()) {
			return problem;
		}
		if (auto problem = ReadFiles(a_reader, a_handler + At::kLightFiles, true, a_loaded.files, a_loaded.light, a_loaded.astray); !problem.empty()) {
			return problem;
		}
		if (a_loaded.full == 0) {
			return "the game says it has no plugins";
		}
		if (auto problem = ReadForms(a_reader, a_image, a_handler, At::kArmorKind, "TESObjectARMO", "the game's list of armors", a_loaded.armors); !problem.empty()) {
			return problem;
		}
		return ReadForms(a_reader, a_image, a_handler, At::kKeywordKind, "BGSKeyword", "the game's list of keywords", a_loaded.keywords);
	}
}

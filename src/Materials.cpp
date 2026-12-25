#include "Materials.h"

#include "MaterialTable.h"

#include <algorithm>
#include <array>
#include <format>
#include <utility>
#include <vector>

namespace Materials
{
	using Memory::Address;

	namespace
	{
		// Past these, a number is a misread and nothing more is read by it.
		constexpr std::uint32_t kMostFull = 0xFE;  // FE and FF begin the IDs of light plugins, and of what the game makes itself
		constexpr std::uint32_t kMostMaterials = 4096;
		constexpr std::uint32_t kMostLayers = 1024;
		constexpr std::size_t   kMostParents = 16;
		constexpr std::size_t   kTold = 12;  // names in one line of the log

		// The layers that are someone's body, if the game's records don't name them: the biped, the
		// character controller, the dead biped, and the biped without a controller.
		constexpr std::array<std::int32_t, 4> kUsualBodies{ 8, 30, 32, 33 };

		// "L_BIPED_NO_CC" and "Biped No CC" to "lbipednocc" and "bipednocc".
		[[nodiscard]] std::string Letters(std::string_view a_text)
		{
			auto text = Small(a_text);
			std::erase_if(text, [](char a_letter) { return a_letter < 'a' || a_letter > 'z'; });
			return text;
		}
	}

	std::string Small(std::string_view a_text)
	{
		std::string text{ a_text };
		std::ranges::transform(text, text.begin(), [](char a_letter) { return a_letter >= 'A' && a_letter <= 'Z' ? static_cast<char>(a_letter - 'A' + 'a') : a_letter; });
		return text;
	}

	std::string ReadArray(Memory::Reader& a_reader, Address a_at, std::uint32_t a_most, std::string_view a_what, std::vector<Address>& a_pointers)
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

	std::string Catalog::Read(Memory::Reader& a_reader, const Memory::Image& a_image, Address a_handler, const Teller& a_tell)
	{
		materials.clear();
		bodies.clear();
		if (a_handler == 0) {
			return "TESDataHandler isn't there";
		}
		Rows rows;
		auto problem = ReadFiles(a_reader, a_handler, rows, a_tell);
		if (problem.empty()) {
			problem = ReadMaterials(a_reader, a_image, a_handler, rows, a_tell);
		}
		if (problem.empty()) {
			problem = ReadLayers(a_reader, a_image, a_handler, a_tell);
		}
		if (!problem.empty()) {
			materials.clear();
			bodies.clear();
		}
		return problem;
	}

	const Material* Catalog::Find(std::uint32_t a_number) const
	{
		const auto known = materials.find(a_number);
		return known == materials.end() ? nullptr : std::addressof(known->second);
	}

	// Where each file of the table's stands in this game's load order, and so its rows by their form IDs.
	std::string Catalog::ReadFiles(Memory::Reader& a_reader, Address a_handler, Rows& a_rows, const Teller& a_tell)
	{
		constexpr std::string_view what = "the game's list of full plugins";
		std::vector<Address>       files;
		if (auto problem = ReadArray(a_reader, a_handler + At::kFiles, kMostFull, what, files); !problem.empty()) {
			return problem;
		}
		if (files.empty()) {
			return "the game says it has no plugins";
		}
		std::unordered_map<std::string, std::uint32_t> places;
		for (std::size_t i = 0; i < files.size(); ++i) {
			std::array<char, At::kFileNameBytes> name{};
			std::uint8_t                         index = 0;
			if (!a_reader.Load(files[i] + At::kFileName, name.data(), name.size(), "a plugin's name") || !a_reader.Load(files[i] + At::kFileIndex, index, "a plugin's place")) {
				return a_reader.Fault();
			}
			name.back() = '\0';
			const std::string_view text{ name.data() };
			if (text.size() < 5 || text[text.size() - 4] != '.' || index >= kMostFull) {
				return std::format("{}: number {} has no name, or no place", what, i);
			}
			places.insert_or_assign(Small(text), index);
		}
		std::string said;
		std::vector<std::string_view> told;
		for (const auto& entry : MaterialTable::kEntries) {
			const auto place = places.find(Small(entry.file));
			if (std::ranges::find(told, entry.file) == told.end()) {
				told.push_back(entry.file);
				said += std::format("{}{} {}", said.empty() ? "" : "; ", entry.file, place == places.end() ? std::string{ "isn't loaded" } : std::format("is number 0x{:02X}", place->second));
			}
			if (place != places.end()) {
				a_rows.emplace((place->second << 24) | entry.localID, Row{ entry.group, entry.landing, entry.editorID });
			}
		}
		a_tell(std::format("materials: {} full plugins; of the table's: {}", files.size(), said));
		return {};
	}

	std::string Catalog::ReadMaterials(Memory::Reader& a_reader, const Memory::Image& a_image, Address a_handler, const Rows& a_rows, const Teller& a_tell)
	{
		std::vector<Address> forms;
		if (auto problem = ReadArray(a_reader, a_handler + At::kForms + At::kMaterialKind * At::kArrayBytes, kMostMaterials, "the game's list of materials", forms); !problem.empty()) {
			return problem;
		}
		std::unordered_set<std::uint32_t> met;  // the table's rows that a material has
		std::size_t                       byTable = 0;
		std::size_t                       byParent = 0;
		std::size_t                       byNeither = 0;
		std::string                       shared;
		std::size_t                       sharing = 0;
		std::size_t                       strays = 0;  // parents that aren't one of the game's materials
		const std::unordered_set<Address> all(forms.begin(), forms.end());
		for (const auto form : forms) {
			if (form == 0) {
				continue;
			}
			if (const auto& its = a_reader.ClassAt(a_image, form); its.name != "BGSMaterialType") {
				return a_reader.Fault().empty() ? std::format("the game's list of materials has a \"{}\" in it", its.name) : a_reader.Fault();
			}
			Material      material;
			Address       entry = 0;
			std::uint32_t number = 0;
			if (!a_reader.Load(form + At::kFormID, material.form, "a material's ID") || !a_reader.Load(form + At::kName, entry, "a material's name") || !a_reader.Load(form + At::kNumber, number, "a material's number")) {
				return a_reader.Fault();
			}
			material.name = a_reader.NameAt(entry);
			// Its own row, or the nearest parent's that has one.
			const Row*    row = nullptr;
			std::uint32_t from = material.form;
			Address       step = form;
			for (std::size_t up = 0; up <= kMostParents; ++up) {
				if (const auto found = a_rows.find(from); found != a_rows.end()) {
					row = std::addressof(found->second);
					break;
				}
				if (!a_reader.Load(step + At::kParent, step, "a material's parent")) {
					return a_reader.Fault();
				}
				if (step == 0 || !all.contains(step)) {
					strays += step != 0 ? 1 : 0;
					break;
				}
				if (!a_reader.Load(step + At::kFormID, from, "a material's parent")) {
					return a_reader.Fault();
				}
			}
			if (row) {
				material.kind = static_cast<Ground::Kind>(row->group);
				material.landing = static_cast<Ground::Landing>(row->landing);
				material.how = from == material.form ? std::string{ row->name } : std::format("by its parent {:08X}, {}", from, row->name);
				++(from == material.form ? byTable : byParent);
			} else {
				material.how = "in no table";
				++byNeither;
			}
			if (a_rows.contains(material.form)) {
				met.insert(material.form);
			}
			if (!a_reader.Fault().empty()) {
				return a_reader.Fault();
			}
			if (const auto [known, fresh] = materials.try_emplace(number, material); !fresh && ++sharing <= kTold) {
				shared += std::format("; 0x{:08X} is {:08X} \"{}\" and {:08X} \"{}\", and the first is kept", number, known->second.form, known->second.name, material.form, material.name);
			}
		}
		if (materials.empty()) {
			return "the game says it has no materials";
		}
		a_tell(std::format("materials: {} of them, {} in the table, {} by a parent, {} in neither; {} numbers, {} shared{}{}", byTable + byParent + byNeither, byTable, byParent, byNeither, materials.size(), sharing, shared, strays == 0 ? std::string{} : std::format("; {} have a parent that isn't one of them", strays)));
		std::string gone;
		std::size_t missing = 0;
		for (const auto& [id, row] : a_rows) {
			if (!met.contains(id) && ++missing <= kTold) {
				gone += std::format("{}{:08X} {}", gone.empty() ? ": " : ", ", id, row.name);
			}
		}
		if (missing != 0) {
			a_tell(std::format("materials: {} rows of the table that this game has no material for{}{}", missing, gone, missing > kTold ? ", and more" : ""));
		}
		return {};
	}

	std::string Catalog::ReadLayers(Memory::Reader& a_reader, const Memory::Image& a_image, Address a_handler, const Teller& a_tell)
	{
		std::vector<Address> forms;
		if (auto problem = ReadArray(a_reader, a_handler + At::kForms + At::kLayerKind * At::kArrayBytes, kMostLayers, "the game's list of collision layers", forms); !problem.empty()) {
			return problem;
		}
		std::string said;
		std::string stairs = "nothing";
		std::size_t count = 0;
		for (const auto form : forms) {
			if (form == 0) {
				continue;
			}
			if (const auto& its = a_reader.ClassAt(a_image, form); its.name != "BGSCollisionLayer") {
				return a_reader.Fault().empty() ? std::format("the game's list of collision layers has a \"{}\" in it", its.name) : a_reader.Fault();
			}
			std::uint32_t number = 0;
			Address       entry = 0;
			if (!a_reader.Load(form + At::kLayerNumber, number, "a layer's number") || !a_reader.Load(form + At::kLayerName, entry, "a layer's name")) {
				return a_reader.Fault();
			}
			const auto name = a_reader.NameAt(entry);
			const auto letters = Letters(name);
			++count;
			if (number < kMostLayers && (letters.contains("biped") || letters.contains("deadbip") || letters.contains("charcontroller") || letters.contains("charactercontroller"))) {
				bodies.insert(static_cast<std::int32_t>(number));
				said += std::format("{}{} \"{}\"", said.empty() ? "" : ", ", number, name);
			}
			if (number == static_cast<std::uint32_t>(kStairs)) {
				stairs = std::format("\"{}\"", name);
			}
			if (!a_reader.Fault().empty()) {
				return a_reader.Fault();
			}
		}
		const bool named = !bodies.empty();
		if (!named) {
			bodies.insert(kUsualBodies.begin(), kUsualBodies.end());
		}
		a_tell(std::format("layers: {} of them; {}; number {} is {}", count, named ? "someone's body is on " + said : std::string{ "none is named for a body, so it's 8, 30, 32 and 33 as usual" }, kStairs, stairs));
		return {};
	}
}

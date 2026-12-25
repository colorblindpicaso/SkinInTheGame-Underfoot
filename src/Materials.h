#pragma once

// What the game calls the things under her feet. Its physics gives a material's number and a layer's,
// and the game's own records say what they stand for. They're read once, when the game's data has
// loaded, and again if it's loaded again.
//
// No form ID is written down for this game's load order: the table's rows name a file and an ID within
// it (MaterialTable.h), and the layers are known by their names.

#include "Ground.h"
#include "Memory.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace Materials
{
	// The game's layouts, next-gen's (1.10.984), as alandtse's CommonLibF4 has them at 15f504e (MIT).
	// Layout.cpp checks each against the library's own headers when the plugin is built.
	namespace At
	{
		// TESDataHandler: an array for each kind of form, and the full plugins. An array is its data, its
		// room and its size.
		inline constexpr std::size_t   kForms = 0x68;
		inline constexpr std::size_t   kFiles = 0xFC0;
		inline constexpr std::size_t   kArrayBytes = 0x18;
		inline constexpr std::size_t   kArraySize = 0x10;
		inline constexpr std::uint32_t kMaterialKind = 0x66;
		inline constexpr std::uint32_t kLayerKind = 0x88;
		// TESFile: its name, and its place among the full plugins
		inline constexpr std::size_t   kFileName = 0x70;
		inline constexpr std::size_t   kFileNameBytes = 260;
		inline constexpr std::size_t   kFileIndex = 0x370;
		// Any form's ID; a BGSMaterialType; a BGSCollisionLayer
		inline constexpr std::size_t   kFormID = 0x14;
		inline constexpr std::size_t   kParent = 0x50;
		inline constexpr std::size_t   kName = 0x60;
		inline constexpr std::size_t   kNumber = 0x68;
		inline constexpr std::size_t   kLayerNumber = 0x38;
		inline constexpr std::size_t   kLayerName = 0x48;
	}

	inline constexpr std::int32_t kStairs = 31;  // the layer of the ramps that the game lays over its stairs

	using Teller = std::function<void(std::string_view)>;  // takes a line for the log

	struct Material
	{
		std::uint32_t   form{ 0 };
		std::string     name;
		std::string     how;  // for the log: where its kind comes from
		Ground::Kind    kind{ Ground::Kind::kOther };
		Ground::Landing landing{ Ground::Landing::kHard };
	};

	class Catalog
	{
	public:
		// Reads all of it from TESDataHandler, which has no class record of its own, so it's judged by
		// what's in it. Empty if it worked. Otherwise what wasn't as it should be, and nothing is known.
		[[nodiscard]] std::string Read(Memory::Reader& a_reader, const Memory::Image& a_image, Memory::Address a_handler, const Teller& a_tell);

		// The material by the physics' number, or nothing if no form of the game's has it.
		[[nodiscard]] const Material* Find(std::uint32_t a_number) const;

		// Whether a layer is someone's body, alive or dead.
		[[nodiscard]] bool Body(std::int32_t a_layer) const { return bodies.contains(a_layer); }

		[[nodiscard]] std::size_t Size() const noexcept { return materials.size(); }

	private:
		struct Row  // of the table, by this game's form IDs
		{
			std::int32_t     group{ 0 };
			std::uint32_t    landing{ 0 };
			std::string_view name;
		};
		using Rows = std::unordered_map<std::uint32_t, Row>;

		[[nodiscard]] std::string ReadFiles(Memory::Reader& a_reader, Memory::Address a_handler, Rows& a_rows, const Teller& a_tell);
		[[nodiscard]] std::string ReadMaterials(Memory::Reader& a_reader, const Memory::Image& a_image, Memory::Address a_handler, const Rows& a_rows, const Teller& a_tell);
		[[nodiscard]] std::string ReadLayers(Memory::Reader& a_reader, const Memory::Image& a_image, Memory::Address a_handler, const Teller& a_tell);

		std::unordered_map<std::uint32_t, Material> materials;
		std::unordered_set<std::int32_t>            bodies;
	};

	// One of the handler's arrays of pointers, whole. Empty if it worked.
	[[nodiscard]] std::string ReadArray(Memory::Reader& a_reader, Memory::Address a_at, std::uint32_t a_most, std::string_view a_what, std::vector<Memory::Address>& a_pointers);

	// Small letters, and only the English ones change: for names that may be written either way.
	[[nodiscard]] std::string Small(std::string_view a_text);
}

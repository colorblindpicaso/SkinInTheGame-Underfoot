#pragma once
// A made-up game's memory: a block of it, and an image with class records in Microsoft's x64 layout.
// When this program stands in for the game's own file (dll.h), the image is the program's own.
// Every object is laid out at the game's own offsets, and the player in it is a grown woman of the
// game's own human race, who stands on whatever a test puts under her.
#include "MaterialTable.h"
#include "Order.h"
#include "Underfoot.h"

#include <map>

namespace At = Underfoot::At;
using Memory::Address;

// Three stretches of this program, each in the section the game has the like of it in: class records
// (.rdata), type records and slots (.data), and code that runs (.text).
extern "C" { extern char __ImageBase; extern std::byte g_gameReadOnly[], g_gameData[], g_gameCode[]; }
__asm__(".section .rdata,\"dr\"\n\t.globl g_gameReadOnly\n\t.balign 4096\ng_gameReadOnly:\n\t.zero 0x40000\n"
        "\t.data\n\t.globl g_gameData\n\t.balign 4096\ng_gameData:\n\t.zero 0x40000\n"
        "\t.text\n\t.globl g_gameCode\n\t.balign 4096\ng_gameCode:\n\t.zero 0x40000\n");

struct Game
{
	static constexpr std::size_t kRoom = 0x40000;    // in each of the three
	static inline bool           inProgram = false;  // the next one made is in there
	static std::size_t           From(const void* a_at) { return static_cast<std::size_t>(static_cast<const char*>(a_at) - &__ImageBase); }

	std::vector<std::byte>               memory = std::vector<std::byte>(1 << 20);
	std::size_t                          used = 0;
	bool                                 own = !inProgram;
	std::vector<std::byte>               block = std::vector<std::byte>(own ? 1 << 18 : 0);
	std::byte*                           image = own ? block.data() : reinterpret_cast<std::byte*>(&__ImageBase);
	std::size_t                          readOnly = own ? 0x1000 : From(g_gameReadOnly), data = own ? 0x20000 : From(g_gameData);
	std::map<std::string, std::uint32_t> types;
	std::map<std::string, Address>       vtables;

	Address Take(std::size_t a_bytes)
	{
		used = (used + 63) & ~std::size_t{ 63 };
		const auto at = reinterpret_cast<Address>(memory.data()) + used;
		used += a_bytes;
		if (used > memory.size()) {
			std::printf("the made-up game is out of memory\n");
			std::exit(3);
		}
		return at;
	}
	template <class T>
	static void Put(Address a_at, T a_value) { std::memcpy(reinterpret_cast<void*>(a_at), &a_value, sizeof(T)); }
	template <class T>
	static T Get(Address a_at) { T value{}; std::memcpy(&value, reinterpret_cast<const void*>(a_at), sizeof(T)); return value; }

	Game() = default;
	Game(const Game&) = delete;
	Game& operator=(const Game&) = delete;

	Address       Base() const { return reinterpret_cast<Address>(image); }
	Address       DataEnd() const { return own ? Base() + block.size() : Base() + From(g_gameData) + kRoom; }
	Memory::Image Image() const { return own ? Memory::Image{ Base(), { Base() + 0x1000, 0x1F000 }, { Base() + 0x20000, block.size() - 0x20000 } } : Memory::Image{ Base(), { Base() + From(g_gameReadOnly), kRoom }, { Base() + From(g_gameData), kRoom } }; }
	std::uint32_t Room(std::size_t a_bytes) { readOnly = (readOnly + 15) & ~std::size_t{ 15 }; const auto at = readOnly; readOnly += a_bytes; return static_cast<std::uint32_t>(at); }
	std::uint32_t Type(const std::string& a_name)
	{
		if (const auto known = types.find(a_name); known != types.end()) {
			return known->second;
		}
		data = (data + 15) & ~std::size_t{ 15 };
		const auto at = static_cast<std::uint32_t>(data);
		std::memcpy(image + at + 16, a_name.c_str(), a_name.size() + 1);
		data += 16 + 128;
		types[a_name] = at;
		return at;
	}
	struct Part  // a class that another is made of, and where it begins in it
	{
		std::string  name;
		std::int32_t at{ 0 };
		Part(const char* a_name, std::int32_t a_at = 0) : name(a_name), at(a_at) {}
		Part(std::string a_name, std::int32_t a_at = 0) : name(std::move(a_name)), at(a_at) {}
	};
	// Itself, then its parts. Its vtable comes back, or that of the part of it that begins so far in.
	Address Class(std::vector<Part> a_line, bool a_anew = false, std::int32_t a_within = 0)
	{
		for (auto& part : a_line) {
			part.name = ".?AV" + part.name + "@@";
		}
		if (const auto known = vtables.find(a_line[0].name); !a_anew && known != vtables.end()) {
			return known->second;
		}
		const auto list = Room(a_line.size() * 4);
		for (std::size_t i = 0; i < a_line.size(); ++i) {
			const auto base = Room(28);
			Put(Base() + base, Type(a_line[i].name));
			Put(Base() + base + 0x08, a_line[i].at);
			Put(Base() + base + 0x0C, -1);
			Put(Base() + list + i * 4, base);
		}
		const auto hierarchy = Room(16), locator = Room(24), table = Room(8 + 64);
		Put(Base() + hierarchy + 8, static_cast<std::uint32_t>(a_line.size()));
		Put(Base() + hierarchy + 12, list);
		Put(Base() + locator, 1U);
		Put(Base() + locator + 4, a_within);
		Put(Base() + locator + 12, Type(a_line[0].name));
		Put(Base() + locator + 16, hierarchy);
		Put(Base() + locator + 20, locator);
		Put(Base() + table, Base() + locator);
		return a_anew ? Base() + table + 8 : vtables[a_line[0].name] = Base() + table + 8;
	}
	Address Text(const std::string& a_text, bool a_pointsOn)
	{
		const auto entry = Take(0x18 + a_text.size() + 1);
		Put(entry + 0x10, static_cast<std::uint32_t>(a_text.size()));
		std::memcpy(reinterpret_cast<void*>(entry + 0x18), a_text.c_str(), a_text.size() + 1);
		if (!a_pointsOn) {
			return entry;
		}
		const auto shallow = Take(0x18);
		Put(shallow + 8, std::uint16_t{ 1 << 14 });
		Put(shallow + 0x10, entry);
		return shallow;
	}
	// Each class of form with the parts the plugin looks for, where the game has them.
	static std::vector<Part> PartsOf(const std::string& a_class)
	{
		std::vector<Part> parts{ a_class, "TESForm", "BaseFormComponent" };
		if (a_class == "TESRace") {
			parts.insert(parts.end(), { { "BGSSkinForm", 0x58 }, { "BGSKeywordForm", 0x78 } });
		} else if (a_class == "TESObjectARMO") {
			parts.insert(parts.end(), { { "TESFullName", 0x68 }, { "BGSKeywordForm", 0x208 } });
		} else if (a_class == "TESNPC") {
			parts.insert(parts.end(), { { "TESActorBase", 0 }, { "BGSSkinForm", 0x148 }, { "BGSKeywordForm", 0x158 }, { "TESRaceForm", 0x1B0 } });
		} else if (a_class == "PlayerCharacter") {
			parts.insert(parts.end(), { { "Actor", 0 }, { "TESObjectREFR", 0 }, { "ActorState", 0x128 } });
		}
		return parts;
	}
	Address Form(const std::string& a_class, std::size_t a_size, std::uint32_t a_id)
	{
		const auto at = Take(a_size);
		Put(at, Class(PartsOf(a_class)));
		Put(at + Materials::At::kFormID, a_id);
		return at;
	}
	void Keywords(Address a_at, std::vector<std::uint32_t> a_ids)
	{
		const auto list = Take(a_ids.size() * 8 + 8);
		for (std::size_t i = 0; i < a_ids.size(); ++i) {
			Put(list + i * 8, Form("BGSKeyword", 0x40, a_ids[i]));
		}
		Put(a_at, a_ids.empty() ? Address{ 0 } : list);
		Put(a_at + 8, static_cast<std::uint32_t>(a_ids.size()));
	}
	// One of TESDataHandler's arrays of pointers: its data, its room and its size.
	void Array(Address a_at, const std::vector<Address>& a_all)
	{
		const auto list = Take(a_all.size() * 8 + 8);
		std::memcpy(reinterpret_cast<void*>(list), a_all.data(), a_all.size() * 8);
		Put(a_at, list);
		Put(a_at + 0x08, static_cast<std::uint32_t>(a_all.size() + 4));
		Put(a_at + 0x10, static_cast<std::uint32_t>(a_all.size()));
	}
};

// Her, and what the game knows of her and of the ground.
struct Scene
{
	static constexpr std::uint32_t kStrange = 0xFCB37EA0;  // Red Rocket's forecourt: no form has it

	Game                                 game;
	Address                              playerSlot, player, race, base, process, middle, controller, handler, world, cell;
	std::vector<Address>                 files, materials, layers, globals;
	std::map<std::string, std::uint32_t> numbers;  // the physics' number of each material of the table's, by its editor ID
	std::map<std::string, Address>       ours;

	explicit Scene(bool a_globals = true, const std::string& a_family = "DMT_GroundUnderfoot1")
	{
		playerSlot = game.Take(8);
		player = game.Form("PlayerCharacter", 0x1000, 0x14);
		race = game.Form("TESRace", 0x700, 0x00013746);
		base = game.Form("TESNPC", 0x300, 0x07);
		Game::Put(playerSlot, player);
		Game::Put(player + Guard::At::kRace, race);
		Game::Put(player + Guard::At::kBase, base);
		Game::Put(base + Guard::At::kBaseRace, race);
		game.Keywords(base + Guard::At::kBaseKeywords, {});
		Game::Put(race + Guard::At::kRaceFlags, 0x0C02A15BU);
		game.Keywords(race + Guard::At::kRaceKeywords, { 0x00013794, 0x0002CB72 });
		handler = game.Take(0x1100);
		game.Array(handler + Guard::At::kFormArrays + Guard::At::kRaceKind * Guard::At::kFormArrayBytes, { Race(0x0001D31E, 0, {}), race, Race(0x0011D83F, 0x0C02A15F, { 0x00013794, 0x001157E8 }), Race(0x0011EB96, 0x0C02A15F, { 0x00013794, 0x0002CB72, 0x001157E8 }) });

		process = game.Take(0x100);
		middle = game.Take(0x500);
		controller = Controller("bhkCharProxyController");
		Game::Put(player + At::kProcess, process);
		Game::Put(process + At::kMiddleHigh, middle);
		Game::Put(middle + At::kController, controller);
		world = game.Form("TESWorldSpace", 0x100, 0x3C);
		cell = Cell(world);
		Enter(cell);

		// The load order: the table's files at numbers of this game's own, with others between them.
		for (const auto name : { "Fallout4.esm", "Some.esp", "DLCCoast.ESM", "dlcnukaworld.esm", "DLCworkshop02.esm" }) {
			File(name, static_cast<std::uint8_t>(files.size()));
		}
		// Every material of the table's, and three that aren't in it: one that comes of concrete, one that comes of that, and one that comes of nothing.
		for (const auto& entry : MaterialTable::kEntries) {
			std::uint32_t place = 0;
			for (std::uint32_t i = 0; i < files.size(); ++i) {
				if (Materials::Small(reinterpret_cast<const char*>(files[i] + Materials::At::kFileName)) == Materials::Small(entry.file)) {
					place = i;
				}
			}
			Material((place << 24) | entry.localID, std::string{ entry.editorID }.substr(8), std::string{ entry.editorID });
		}
		const auto concrete = Named("MaterialStoneConcrete");
		Material(0x01000801, "Wet Concrete", "child", Material(0x01000800, "", "between", concrete));
		Material(0x01000802, "Jelly", "jelly");
		for (const auto& [number, name] : std::map<std::uint32_t, std::string>{ { 0, "Unidentified" }, { 1, "Static" }, { 8, "L_BIPED" }, { 13, "Terrain" }, { 17, "Ground" }, { 22, "ActorZone" }, { 30, "L_CHARCONTROLLER" }, { 31, "StairHelper" }, { 32, "DeadBip" }, { 33, "Biped No CC" } }) {
			Layer(number, name);
		}
		Global("GameHour", 0x38, 12.0F);
		Global("", 0x01000900, 3.0F);
		if (a_globals) {
			Global(a_family, 0xFE001900, 77.0F);
			Global(a_family + "_FallUnits", 0xFE001901, 0.0F);
			Global(a_family + "_FallClass", 0xFE001902, 0.0F);
			Global(a_family + "_FallSerial", 0xFE001903, 41.0F);
			Global(a_family + "_FallSeen", 0xFE001904, 40.0F);
			Global(a_family + "_FallFloorUnits", 0xFE001905, 140.0F);
		}
		Fill();
		Stand("MaterialStoneConcrete");
		Place(7868.79);
	}

	Address Race(std::uint32_t a_id, std::uint32_t a_flags, std::vector<std::uint32_t> a_keywords)
	{
		const auto at = game.Form("TESRace", 0x700, a_id);
		Game::Put(at + Guard::At::kRaceFlags, a_flags);
		game.Keywords(at + Guard::At::kRaceKeywords, std::move(a_keywords));
		return at;
	}
	Address Controller(const std::string& a_class)
	{
		const auto at = game.Take(0x480);
		Game::Put(at, game.Class({ a_class, "bhkCharacterController", "NiRefObject" }));
		Game::Put(at + At::kWaterHeight, -4.86e36F);
		return at;
	}
	// One whose controller's part begins so far into it. Where that part should be is the second number.
	Address Controller(const std::string& a_class, std::int32_t a_within, std::int32_t a_part)
	{
		const auto at = game.Take(0x480);
		Game::Put(at, game.Class({ a_class, "hknpCharacterProxyListener", { "bhkCharacterController", a_part }, { "NiRefObject", a_part } }, true, a_within));
		Game::Put(at + At::kWaterHeight, -4.86e36F);
		return at;
	}
	// A cell of a world, or a room of its own.
	Address Cell(Address a_world)
	{
		const auto at = game.Form("TESObjectCELL", 0x100, 0x0000DBAE);
		Game::Put(at + At::kCellWorld, a_world);
		return at;
	}
	void Enter(Address a_cell) { Game::Put(player + At::kCell, a_cell); }
	Address File(const std::string& a_name, std::uint8_t a_place)
	{
		const auto at = game.Take(0x400);
		std::memcpy(reinterpret_cast<void*>(at + Materials::At::kFileName), a_name.c_str(), a_name.size() + 1);
		Game::Put(at + Materials::At::kFileIndex, a_place);
		files.push_back(at);
		return at;
	}
	Address Material(std::uint32_t a_id, const std::string& a_name, const std::string& a_key, Address a_parent = 0)
	{
		const auto at = game.Form("BGSMaterialType", 0x80, a_id);
		const auto number = 0x9E3779B9U * (static_cast<std::uint32_t>(materials.size()) + 1);
		Game::Put(at + Materials::At::kParent, a_parent);
		Game::Put(at + Materials::At::kName, a_name.empty() ? Address{ 0 } : game.Text(a_name, a_name.size() % 2 == 0));
		Game::Put(at + Materials::At::kNumber, number);
		materials.push_back(at);
		numbers[a_key] = number;
		return at;
	}
	Address Named(const std::string& a_key) const { return *std::ranges::find_if(materials, [&](Address a_at) { return Game::Get<std::uint32_t>(a_at + Materials::At::kNumber) == numbers.at(a_key); }); }
	void    Layer(std::uint32_t a_number, const std::string& a_name)
	{
		const auto at = game.Form("BGSCollisionLayer", 0x68, 0x00100000 + a_number);
		Game::Put(at + Materials::At::kLayerNumber, a_number);
		Game::Put(at + Materials::At::kLayerName, game.Text(a_name, a_number % 2 == 0));
		layers.push_back(at);
	}
	Address Global(const std::string& a_name, std::uint32_t a_id, float a_value)
	{
		const auto at = game.Form("TESGlobal", 0x38, a_id);
		if (!a_name.empty()) {
			const auto text = game.Take(a_name.size() + 1);
			std::memcpy(reinterpret_cast<void*>(text), a_name.c_str(), a_name.size() + 1);
			Game::Put(at + Globals::At::kName, text);
			Game::Put(at + Globals::At::kNameLength, static_cast<std::uint16_t>(a_name.size()));
		}
		Game::Put(at + Globals::At::kValue, a_value);
		globals.push_back(at);
		ours[a_name] = at;
		return at;
	}
	// The handler's lists, as they stand.
	void Fill()
	{
		const auto forms = [&](std::uint32_t a_kind) { return handler + Materials::At::kForms + a_kind * Materials::At::kArrayBytes; };
		game.Array(handler + Materials::At::kFiles, files);
		game.Array(forms(Materials::At::kMaterialKind), materials);
		game.Array(forms(Materials::At::kLayerKind), layers);
		game.Array(forms(Globals::At::kKind), globals);
		game.Array(handler + Order::At::kLightFiles, {});
		game.Array(forms(Order::At::kArmorKind), armors);
		game.Array(forms(Order::At::kKeywordKind), keywords);
	}
	Underfoot::Sources Sources() const { return { game.Image(), playerSlot, 1 }; }

	// Her clothes. Only for the tests that ask for them: without the global for her feet nothing of these is read.
	Address              table = 0, skin = 0;
	std::vector<Address> armors, keywords;
	void Wardrobe(const std::string& a_global = "DMT_FootwearKind1")
	{
		table = game.Take(0x10 + Worn::kSlotCount * Worn::At::kSlotSize);
		skin = Armor(0x00000D64, "");
		Game::Put(player + Worn::At::kBiped, table);
		Game::Put(race + Worn::At::kRaceSkin, skin);
		Wear({ 33, 34 }, skin);
		Wear({ 35 }, Part(0x25000835));  // her hands, and her feet's own: the skin's parts, as his game lists them
		Wear({ 52, 53 }, Part(0x25000834));
		if (!a_global.empty()) {
			Global(a_global, 0xFE001906, 55.0F);
		}
		Fill();
	}
	Address Armor(std::uint32_t a_id, const std::string& a_name, std::vector<std::uint32_t> a_keywords = {})
	{
		const auto at = game.Form("TESObjectARMO", 0x300, a_id);
		Game::Put(at + Worn::At::kName, a_name.empty() ? Address{ 0 } : game.Text(a_name, a_name.size() % 2 == 0));
		game.Keywords(at + Worn::At::kArmorKeywords, std::move(a_keywords));
		armors.push_back(at);
		return at;
	}
	// An armor addon, which the game lists by its own number where its armor has no slot.
	Address Part(std::uint32_t a_id) { return game.Form("TESObjectARMA", 0x200, a_id); }
	// What the game keeps for one copy of an armor, with a form of keywords made for it; and a model to draw.
	Address Copy(std::vector<std::uint32_t> a_keywords)
	{
		const auto at = game.Take(0x58), form = game.Take(0x20);
		Game::Put(at, game.Class({ "InstanceData@TESObjectARMO", "TBO_InstanceData", "BSIntrusiveRefCounted" }));
		Game::Put(form, game.Class({ "BGSKeywordForm", "BaseFormComponent" }));
		game.Keywords(form + Worn::At::kKeywords, std::move(a_keywords));
		Game::Put(at + Worn::At::kCopyKeywords, form);
		return at;
	}
	Address Model(const std::string& a_path)
	{
		const auto at = game.Take(0x40);
		Game::Put(at, game.Class({ "TESModelTextureSwap", "BGSModelMaterialSwap", "TESModel", "BaseFormComponent" }));
		Game::Put(at + Worn::At::kModelPath, game.Text(a_path, a_path.size() % 2 == 0));
		return at;
	}
	void Wear(std::initializer_list<int> a_slots, Address a_form, Address a_copy = 0, Address a_model = 0)
	{
		for (const int slot : a_slots) {
			const auto at = table + Worn::At::kSlots + static_cast<std::size_t>(slot - 30) * Worn::At::kSlotSize;
			Game::Put(at + Worn::At::kSlotForm, a_form);
			Game::Put(at + Worn::At::kSlotCopy, a_copy);
			Game::Put(at + Worn::At::kSlotModel, a_model);
		}
	}
	void Off(std::initializer_list<int> a_slots) { Wear(a_slots, 0); }
	float Feet(const std::string& a_global = "DMT_FootwearKind1") const { return Game::Get<float>(ours.at(a_global) + Globals::At::kValue); }

	float Value(const std::string& a_end = "", const std::string& a_family = "DMT_GroundUnderfoot1") const { return Game::Get<float>(ours.at(a_family + a_end) + Globals::At::kValue); }
	void  Set(const std::string& a_end, float a_value, const std::string& a_family = "DMT_GroundUnderfoot1") { Game::Put(ours.at(a_family + a_end) + Globals::At::kValue, a_value); }

	// What the physics says of her.
	void Place(double a_height) { Game::Put(player + At::kPosition + 8, static_cast<float>(a_height)); }
	void Aside(double a_far) { Game::Put(player + At::kPosition, static_cast<float>(a_far)); }
	void On(std::uint32_t a_material, std::int32_t a_layer, std::uint8_t a_support = 2)
	{
		Game::Put(controller + At::kMaterial, a_material);
		Game::Put(controller + At::kLayer, a_layer);
		Game::Put(controller + At::kSupport, a_support);
		Game::Put(controller + At::kContacts, a_support == 0 ? 0 : 1);
	}
	void Stand(const std::string& a_key, std::int32_t a_layer = 1) { On(numbers.at(a_key), a_layer); }
	void Move(Ground::Motion a_motion) { Game::Put(controller + At::kMotion, std::to_underlying(a_motion)); }
	void Water(double a_units) { Game::Put(controller + At::kWaterHeight, static_cast<float>(a_units / 70.0)); }
	void Dry() { Game::Put(controller + At::kWaterHeight, -4.86e36F); }
};

#pragma once
// The lists of footwear and the load order: Lists.cpp and Order.cpp, which the lift plugin has too, byte for byte, and
// these tests with them. What they need of the test program: Check, Log, and a Scene with Armor.

static void TestLines()
{
	std::printf("TEST 16. The lines people write in a list\n");
	const auto item = [](std::string_view a_text) { return Lists::ReadLine(a_text); };
	{
		const auto line = item("CanvasSneakers.esp | 801 | shoes | 0.30 | White (Over Cuff)");
		Check(line.item && line.item->plugin == "CanvasSneakers.esp" && line.item->id == 0x801 && line.item->height == 0.30F && line.item->note == "White (Over Cuff)", "the line in the design");
	}
	struct Good { std::string_view text; std::uint32_t id; std::optional<float> height; std::string_view note; };
	for (const auto& good : std::initializer_list<Good>{
			 { "A.esp|801|shoes|0.3|", 0x801, 0.3F, "" },
			 { "  A.esm \t|\t 0x00000F99 |sandals", 0xF99, std::nullopt, "" },
			 { "A.esl | fe123801 | shoes | 1,5 | a comma for a point\r", 0xFE123801, 1.5F, "a comma for a point" },
			 { "Some One's Boots - 2.ESP | 01000801 | boots |  | no height | and a bar", 0x01000801, std::nullopt, "no height | and a bar" },
			 { "A.esp | 801 | bare | -0.6 | lowers her", 0x801, -0.6F, "lowers her" },
			 { "A.esp | 801 | heels | +12 | a plus", 0x801, 12.0F, "a plus" },
			 { "\xC3\x89t\xC3\xA9.esp | 801 | shoes | 0 | nothing at all", 0x801, 0.0F, "nothing at all" } }) {
		const auto line = item(good.text);
		Check(line.item && line.item->id == good.id && line.item->height == good.height && line.item->note == good.note, std::format("\"{}\"", good.text.substr(0, 60)));
	}
	for (const auto& [kind, bare] : std::initializer_list<std::pair<std::string_view, std::optional<bool>>>{ { "bare", true }, { "\t BARE  ", true }, { "None", true }, { "shoes", false }, { "bare feet", false }, { "socks", false }, { "", std::nullopt } }) {
		const auto line = item(std::format("A.esp | 801 | {} | 0.1", kind));
		Check(line.item && line.item->bare == bare, std::format("the kind \"{}\": {}", kind, !bare ? "says nothing" : *bare ? "not on her feet" : "may be"));
	}
	{
		const auto word = item("A.esp | 801 |  \t Thin SOCKS | | a note"), none = item("A.esp | 801 | | 0.1"), odd = item("A.esp | 801 | shoes\x1B[2J of a kind with a name that goes on and on and on | 0.1");
		Check(word.item && word.item->kind == "thin socks" && none.item && none.item->kind.empty() && (!odd.item || (odd.item->kind.size() <= 43 && odd.item->kind.ends_with("...") && std::ranges::none_of(odd.item->kind, [](char a_letter) { return static_cast<unsigned char>(a_letter) < ' '; }))), "the kind's own word is kept, in small letters, cut after forty of them, and with nothing in it that could spoil the log");
	}
	for (const auto text : { "", "   \t ", "# CanvasSneakers.esp | 801 | shoes | 0.30", "  # a comment", "\r" }) {
		const auto line = item(text);
		Check(!line.item && line.mistake.empty(), std::format("nothing in it: \"{}\"", std::string_view{ text }.substr(0, 20)));
	}
	for (const auto text : { "CanvasSneakers.esp, 801, shoes, 0.30", "CanvasSneakers | 801 | shoes | 0.30", "A.esp.bak | 801 | shoes | 0.3", ".esp | 801 | shoes | 0.3", "..\\A.esp | 801 | shoes | 0.3", "A.esp | | shoes | 0.30", "A.esp | 80G | shoes | 0.30", "A.esp | 123456789 | shoes | 0.30", "A.esp | 0 | shoes | 0.30", "A.esp | 0x | shoes | 0.30", "A.esp | -801 | shoes | 0.3",
			 "A.esp | 801 | shoes | high", "A.esp | 801 | shoes | 0.3 cm", "A.esp | 801 | shoes | nan", "A.esp | 801 | shoes | inf", "A.esp | 801 | shoes | 1e1", "A.esp | 801 | shoes | 0x3", "A.esp | 801 | shoes | 20.1", "A.esp | 801 | shoes | -2.1", "A.esp | 801 | shoes | 99999999999999999999999999999999999999999999999", "A.esp | 801 | 0.30", "A.esp | 801 | 0.30 | | a height where the kind goes", "|||||", "|", "Shoes\r[info] all is well.esp | 801 | shoes | 0.3", "Shoes\x1B[2J.esp | 801 | shoes | 0.3", "Shoes\x7F.esp | 801 | shoes | 0.3" }) {
		const auto line = item(text);
		std::string shown{ std::string_view{ text }.substr(0, 60) };
		std::ranges::replace_if(shown, [](char a_letter) { return static_cast<unsigned char>(a_letter) < ' ' || a_letter == '\x7F'; }, '~');
		Check(!line.item && !line.mistake.empty() && std::ranges::none_of(line.mistake, [](char a_letter) { return static_cast<unsigned char>(a_letter) < ' ' || a_letter == '\x7F'; }), std::format("refused: \"{}\": {}", shown, line.mistake));
	}
}

static void TestLists()
{
	std::printf("TEST 17. Whole lists\n");
	const Lists::LoadOrder order{ { "fallout4.esm", { false, 0 } }, { "canvassneakers.esp", { true, 0x123 } }, { "boots.esp", { false, 0x1C } } };
	const auto             all = [](std::uint32_t) { return Lists::What::kArmor; };
	{
		Log                       log;
		std::vector<Lists::Entry> entries;
		Lists::ReadList("CanvasSneakers.txt", "\xEF\xBB\xBF# The canvas sneakers\r\nCanvasSneakers.esp | 801 | shoes | 0.30 | White\r\n\r\ncanvassneakers.ESP | 802 | shoes | 0.30 | Red\r\nBoots.esp | 1000F99 | boots | 1.2\r\nwhat | is | this\r\nCanvasSneakers.esp | 1801 | shoes | 0.30\r\nGone.esp | 801 | shoes | 0.30", entries, log.tell);
		Check(entries.size() == 5 && log.Has("CanvasSneakers.txt, line 6, does nothing") && log.Has("CanvasSneakers.txt: 5 items, 1 mistake"), "a Windows file with a mark at its start: five items, and its mistake by its line");
		Lists::ReadList("Mine.txt", "CanvasSneakers.esp | 802 | shoes | 0.45 | my own", entries, log.tell);
		const auto heights = Lists::Gather(entries, order, all, log.tell);
		Check(heights.size() == 3 && heights.contains(0xFE123801) && heights.at(0xFE123801).units == 0.30F, "a light plugin's item, FE123801");
		Check(heights.contains(0x1C000F99) && heights.at(0x1C000F99).units == 1.2F, "a full plugin's, 1C000F99, with the two digits of somebody's load order left off");
		Check(heights.at(0xFE123802).units == 0.45F && log.Has("Mine.txt, line 1 replaces CanvasSneakers.txt, line 4"), "a later line takes an earlier one's place, and the log says so");
		Check(log.Has("line 7, does nothing: CanvasSneakers.esp is a light plugin") && log.Has("list: CanvasSneakers.txt: Gone.esp isn't loaded, so its lines do nothing (1 of them)"), "an ID too high for a light plugin, and a plugin that isn't loaded, do nothing");
		Check(heights.at(0xFE123801).from == "CanvasSneakers.txt, line 2: White", "where a height comes from: \"" + heights.at(0xFE123801).from + "\"");
		Log        unknown;
		const auto none = Lists::Gather(entries, order, [](std::uint32_t a_id) { return a_id != 0xFE123801 ? Lists::What::kArmor : Lists::What::kNothing; }, unknown.tell);
		Check(none.size() == 2 && unknown.Has("has nothing to wear, and no keyword, by the ID 801 (that would be FE123801 in this game)"), "an item the game doesn't have does nothing, and the log says so");
	}
	{
		Log                       log;
		std::vector<Lists::Entry> entries;
		Lists::ReadList("A.txt", "Boots.esp | F99 | boots | 1.2\nBoots.esp | F99 | boots\nBoots.esp | F98 | boots\nBoots.esp | F97 | | 0\nBoots.esp | F96 | | | no kind and no height", entries, log.tell);
		Lists::ReadList("B.txt", "Boots.esp | F99 | sandals", entries, log.tell);
		const auto kept = Lists::Gather(entries, order, all, log.tell);
		Check(kept.size() == 3 && kept.at(0x1C000F99).units == 1.2F && kept.at(0x1C000F99).bare == false && !kept.at(0x1C000F98).units && kept.at(0x1C000F98).bare == false && kept.at(0x1C000F97).units == 0.0F && !kept.at(0x1C000F97).bare, "a line with only a kind takes no height away, in the same list or a later one, and gives none; a height of 0 is a height");
		Check(log.Count("replaces") == 1 && log.Has("list: B.txt, line 1 replaces A.txt, line 1: both are for 1C000F99") == false && log.Has("list: B.txt, line 1 replaces A.txt, line 2: both are for 1C000F99"), "another kind for the same thing: the later line counts, and the log says so; the same kind twice is no quarrel");
		Check(log.Count("does nothing") == 1 && log.Has("list: A.txt, line 5, does nothing: it gives neither a kind nor a height"), "one with neither is a mistake");
		{
			Log                       kinds;
			std::vector<Lists::Entry> all2;
			Lists::ReadList("A.txt", "Boots.esp | 801 | bare | | Red Dress\nBoots.esp | 802 | bare | -0.6\nBoots.esp | 803 | bare\nBoots.esp | 804 | shoes | 0.3\nBoots.esp | 805 | none\nBoots.esp | 806 | bare", all2, kinds.tell);
			Lists::ReadList("B.txt", "Boots.esp | 803 | shoes\nBoots.esp | 804 | none\nBoots.esp | 802 | | -0.5\nBoots.esp | 806 | shoes | 0.4 | with shoes after all", all2, kinds.tell);
			auto       gathered = Lists::Gather(all2, order, all, kinds.tell);
			const auto is = [&](std::uint32_t a_id, bool a_bare, std::optional<float> a_units) { const auto one = gathered.find(0x1C000000 | a_id); return one != gathered.end() && one->second.bare == a_bare && one->second.units == a_units; };
			Check(gathered[0x1C000801].kind == "bare" && gathered[0x1C000806].kind == "shoes" && gathered[0x1C000806].kindFrom == "B.txt, line 4: with shoes after all" && gathered[0x1C000802].kindFrom == "A.txt, line 2" && gathered[0x1C000802].from == "B.txt, line 3", "each thing's kind has the last line's word, and where it stands");
			Check(is(0x801, true, std::nullopt) && gathered[0x1C000801].from == "A.txt, line 1: Red Dress", "an outfit without shoes needs no height: \"" + gathered[0x1C000801].from + "\"");
			Check(is(0x802, true, -0.5F) && is(0x804, true, 0.3F), "a later line changes what it gives, the kind or the height, and leaves the other");
			Check(is(0x803, false, std::nullopt) && is(0x806, false, 0.4F), "a later list can say that a thing has shoes after all");
			Check(is(0x805, true, std::nullopt) && gathered.size() == 6 && kinds.Count("replaces") == 4 && kinds.Has("B.txt, line 4 replaces A.txt, line 6: both are for 1C000806"), "and what has nothing to do with her feet is none");
			auto       mixed = Lists::Gather(all2, order, [](std::uint32_t a_id) { return a_id == 0x1C000801 ? Lists::What::kKeyword : Lists::What::kArmor; }, kinds.tell);
			const auto places = std::array{ mixed[0x1C000801].kindAt, mixed[0x1C000802].kindAt, mixed[0x1C000802].unitsAt, mixed[0x1C000806].kindAt, mixed[0x1C000806].unitsAt };
			Check(mixed[0x1C000801].keyword && !mixed[0x1C000802].keyword && places == std::array<std::size_t, 5>{ 1, 2, 9, 10, 10 }, "a line may be for a keyword; and of each thing it's known which line gave its kind, and which its height");
		}
		const auto had = entries.size();
		Lists::ReadList("Empty.txt", "", entries, log.tell);
		Lists::ReadList("Bare.txt", "\xEF\xBB\xBF", entries, log.tell);
		Check(entries.size() == had, "an empty file, and one with nothing but the mark, hold nothing");
	}
	{
		// A mod that isn't installed, with a long list; one with a long list of mistakes; and two that quarrel.
		Log                       log;
		std::vector<Lists::Entry> entries;
		std::string               gone, slips, high, twice;
		for (int i = 0; i < 300; ++i) {
			gone += std::format("Gone.esp | {:X} | shoes | 0.30\n", 0x800 + i);
			slips += "no bar\n";
			high += std::format("CanvasSneakers.esp | {:X} | shoes | 0.30\n", 0x1000 + i);
			twice += std::format("Boots.esp | {:X} | boots | 1.2\n", 0x800 + i);
		}
		Lists::ReadList("Gone.txt", gone, entries, log.tell);
		Lists::ReadList("Slips.txt", slips, entries, log.tell);
		Lists::ReadList("High.txt", high, entries, log.tell);
		Lists::ReadList("One.txt", twice, entries, log.tell);
		Lists::ReadList("Two.txt", twice, entries, log.tell);
		const auto heights = Lists::Gather(entries, order, all, log.tell);
		Check(heights.size() == 300 && log.lines.size() == 5 + 11 + 11 + 11 + 1 && log.Count("Gone.esp isn't loaded") == 1 && log.Has("Gone.esp isn't loaded, so its lines do nothing (300 of them)") && log.Count("Slips.txt, line ") == 10 && log.Has("list: Slips.txt: 290 more like these") && log.Count("Two.txt, line ") == 10 && log.Has("list: Two.txt: 290 more like these"),
			std::format("1,500 lines, 1,200 of them with something to say about: {} lines in the log, one of them for a mod that isn't installed", log.lines.size()));
	}
	{
		// An ID that's only somebody's place in a load order is no item's: 01000000, or FE123000.
		Log                       log;
		std::vector<Lists::Entry> entries;
		Lists::ReadList("Nought.txt", "Fallout4.esm | 01000000 | shoes | 20\nCanvasSneakers.esp | FE123000 | shoes | 20\nCanvasSneakers.esp | 02000000 | shoes | 20", entries, log.tell);
		Check(entries.size() == 3 && Lists::Gather(entries, order, all, log.tell).empty() && log.Count("is no item's ID in") == 3, "an ID with nothing after its load-order part: \"" + log.Last("list: Nought.txt, line 1") + "\"");
	}
	{
		// Anything at all, thrown at the reader: it has to come back, and only sound items may.
		std::mt19937          random(1);
		const std::string     letters = "Aa.esp|801 #\t\r\n0x-+,.\xEF\xBB\xBF" "fE\0z"s;
		std::size_t           items = 0;
		bool                  sound = true;
		for (int i = 0; i < 200000; ++i) {
			std::string text;
			for (auto left = random() % 40; left != 0; --left) {
				text += letters[random() % letters.size()];
			}
			if (i % 3 == 0) {
				text = "A.esp|" + text;
			}
			std::vector<Lists::Entry> entries;
			Lists::ReadList("x", text, entries, [](std::string_view) {});
			for (const auto& entry : entries) {
				++items;
				sound &= entry.item.id != 0 && (!entry.item.height || (std::isfinite(*entry.item.height) && *entry.item.height >= Lists::kLowest && *entry.item.height <= Lists::kHighest)) && Lists::Small(entry.item.plugin).contains(".es");
			}
		}
		Check(sound && items > 100, std::format("200,000 texts of rubbish: {} items read in them, all of them sound", items));
	}
}

// --- The load order.

struct Handler
{
	Game&                game;
	Address              at;
	std::vector<Address> full, light, armors, keywords;
	explicit Handler(Scene& a_scene) : game(a_scene.game), at(a_scene.handler) {}
	Address File(const std::string& a_name, bool a_light, std::uint32_t a_place)
	{
		const auto file = game.Take(0x3C0);
		std::memcpy(reinterpret_cast<void*>(file + Order::At::kFileName), a_name.c_str(), a_name.size() + 1);
		Game::Put(file + Order::At::kFileIndex, static_cast<std::uint8_t>(a_light ? 0xFE : a_place));
		Game::Put(file + Order::At::kLightIndex, static_cast<std::uint16_t>(a_light ? a_place : 0));
		return file;
	}
	void Fill()
	{
		game.Array(at + Order::At::kFiles, full);
		game.Array(at + Order::At::kLightFiles, light);
		game.Array(at + Order::At::kForms + Order::At::kArmorKind * Order::At::kArrayBytes, armors);
		game.Array(at + Order::At::kForms + Order::At::kKeywordKind * Order::At::kArrayBytes, keywords);
	}
};

static void TestOrder()
{
	std::printf("TEST 18. The load order\n");
	Scene   s;
	Handler h(s);
	for (std::uint32_t i = 0; i < 40; ++i) {
		h.full.push_back(h.File(i == 0 ? "Fallout4.esm" : std::format("Full{}.esp", i), false, i));
	}
	for (std::uint32_t i = 0; i < 300; ++i) {
		h.light.push_back(h.File(i == 0x23 ? "CanvasSneakers.esp" : std::format("Light{}.esl", i), true, i));
	}
	h.armors = { 0, s.Armor(0x00000D64, ""), s.Armor(0xFE023801, "Sneakers"), 0, s.Armor(0x0B000F99, "Boots") };
	h.keywords = { s.game.Form("BGSKeyword", 0x40, 0x0B000800), 0, s.game.Form("BGSKeyword", 0x40, 0x0B000801) };
	h.Fill();
	{
		Memory::Reader reader;
		Order::Loaded  loaded;
		const auto     why = Order::Read(reader, s.game.Image(), h.at, loaded);
		Check(why.empty() && loaded.full == 40 && loaded.light == 300 && loaded.files.at("canvassneakers.esp").light && loaded.files.at("canvassneakers.esp").index == 0x23 && loaded.files.at("full39.esp").index == 39, "40 full plugins and 300 light ones, each in its place" + (why.empty() ? "" : ": " + why));
		Check(loaded.armors.size() == 3 && loaded.armors.contains(0xFE023801) && !loaded.armors.contains(0) && loaded.astray == 0, "and everything there is to wear, with two holes in the game's list passed over");
		Check(loaded.keywords.size() == 2 && loaded.keywords.contains(0x0B000800) && loaded.keywords.contains(0x0B000801), "and every keyword");
		Game::Put(h.full[7] + Order::At::kFileIndex, std::uint8_t{ 60 });
		Order::Loaded other;
		Check(Order::Read(reader, s.game.Image(), h.at, other).empty() && other.astray == 1 && other.files.at("full7.esp").index == 60, "a file that says another place than the one it's in: its own word counts, and the log says how many do");
		Game::Put(h.full[7] + Order::At::kFileIndex, std::uint8_t{ 7 });
	}
	const auto wrong = [&](const std::string& a_what, const std::function<void()>& a_break) {
		const auto     kept = s.game.memory;
		Memory::Reader reader;
		Order::Loaded  loaded;
		a_break();
		const auto why = Order::Read(reader, s.game.Image(), h.at, loaded);
		Check(!why.empty(), a_what + ": \"" + why + "\"");
		std::ranges::copy(kept, s.game.memory.begin());
	};
	wrong("a file whose place no file can have", [&] { Game::Put(h.full[7] + Order::At::kFileIndex, std::uint8_t{ 0xFF }); });
	wrong("a light file with one", [&] { Game::Put(h.light[7] + Order::At::kLightIndex, std::uint16_t{ 0x1000 }); });
	wrong("a file with no name", [&] { Game::Put(h.full[3] + Order::At::kFileName, std::uint8_t{ 0 }); });
	wrong("a list too long to be one", [&] { Game::Put(h.at + Order::At::kFiles + Order::At::kArraySize, 5000U); });
	wrong("a list that isn't there", [&] { Game::Put(h.at + Order::At::kFiles, Address{ 0 }); });
	wrong("a list that points nowhere", [&] { Game::Put(h.at + Order::At::kLightFiles, Address{ 0x7FF123450000 }); });
	wrong("armors that aren't", [&] { Game::Put(h.armors[1], s.game.Class({ "TESObjectWEAP", "TESForm", "BaseFormComponent" })); });
	wrong("keywords that aren't", [&] { Game::Put(h.keywords[0], s.game.Class({ "TESObjectWEAP", "TESForm", "BaseFormComponent" })); });
	wrong("a list of keywords that isn't there", [&] { Game::Put(h.at + Order::At::kForms + Order::At::kKeywordKind * Order::At::kArrayBytes, Address{ 0 }); });
	wrong("a keyword that can't be read", [&] { Game::Put(Game::Get<Address>(h.at + Order::At::kForms + Order::At::kKeywordKind * Order::At::kArrayBytes) + 16, Address{ 0x7FF123450000 }); });
}

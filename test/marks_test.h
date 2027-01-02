#pragma once
// The player's own word for a thing that nobody can place: the line for it, the globals between it and the page, and
// his list on a real disk.

#include "Marks.h"

static void TestMarks()
{
	std::printf("TEST 19. The player's own word: its line, and the globals between it and the page\n");
	using Marks::Answer;
	{
		// Every thing's lower half with every last digit, as a script's float has it, and what's no whole number between.
		bool right = true;
		for (std::uint32_t low = 0; low <= 0xFFFF; ++low) {
			for (std::uint32_t digit = 0; digit < 10; ++digit) {
				const float number = static_cast<float>(low) * 10.0F + static_cast<float>(digit);
				const auto  said = Marks::Hear(number);
				const bool  answer = (digit >= 1 && digit <= 4) || (digit == 9 && low == 0);
				right &= answer ? said && said->low == low && static_cast<std::uint32_t>(said->answer) == digit : !said;
				right &= !Marks::Hear(number + 0.5F);
			}
		}
		for (const float none : { -1.0F, -11.0F, 655360.0F, 655361.0F, 16777217.0F, 1e30F, -1e30F, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity() }) {
			right &= !Marks::Hear(none);
		}
		Check(right, "four answers about each of 65,536 things, and one about none: no other number is an answer");
	}
	const Lists::LoadOrder order{ { "fallout4.esm", { false, 0 } }, { "a light one.esl", { true, 0x00B } }, { "a full one.esp", { false, 0x42 } }, { "agathas dress.esp", { false, 0x0B } }, { "#1 shoes.esp", { false, 0x0C } }, { "wedges.esl", { true, 0x042 } }, { "last.esp", { true, 0xFFF } } };
	const auto             line = [&](Answer a_answer, std::uint32_t a_id, std::string a_name) { return Marks::LineFor({ a_answer, a_id, std::move(a_name) }, order); };
	const auto             says = [&](const Marks::Line& a_line, std::string_view a_text, const std::string& a_what) { Check(a_line.text && *a_line.text == a_text, a_what + ": \"" + a_line.text.value_or("no line: " + a_line.why) + "\""); };
	says(line(Answer::kShoes, 0x0B000952, "Leather Thing"), "agathas dress.esp | 952 | shoes | | Leather Thing [said in the game]", "a thing of a full plugin");
	says(line(Answer::kNothing, 0xFE042805, "Belt"), "wedges.esl | 805 | none | | Belt [said in the game]", "of a light one");
	says(line(Answer::kSocks, 0xFEFFF00A, "Stockings"), "last.esp | 00A | socks | | Stockings [said in the game]", "of the last there can be");
	says(line(Answer::kBare, 0x0BABCDEF, ""), "agathas dress.esp | ABCDEF | bare | |  [said in the game]", "a long number, and no name");
	says(line(Answer::kShoes, 0x0B000952, "A | b\r\nc\td"), "agathas dress.esp | 952 | shoes | | A   b  c d [said in the game]", "a name with a bar and the ends of lines in it");
	{
		const std::string letter = "\xC3\xA4";  // one letter of two bytes
		std::string       name = "x";
		for (int i = 0; i < 40; ++i) {
			name += letter;
		}
		const auto text = line(Answer::kShoes, 0x0B000952, name).text.value_or("");
		const auto note = text.substr(text.rfind("| ") + 2);
		Check(note == "x" + name.substr(1, 48) + " [said in the game]", std::format("a long name is cut between two letters, and not in one: {} bytes of it", note.size() - 19));
	}
	for (const auto& [id, what, why] : { std::tuple{ 0xFF000812U, "a thing that the game has made itself", "it comes from no plugin file" }, std::tuple{ 0x0D000812U, "one of a plugin that isn't in the load order", "it comes from no plugin file" }, std::tuple{ 0xFE043812U, "of a light one that isn't", "it comes from no plugin file" },
			 std::tuple{ 0x0C000812U, "one of a plugin whose name would make its line a comment", "no line can hold it" }, std::tuple{ 0x0B000000U, "a number that's none", "no line can hold it" } }) {
		const auto none = line(Answer::kShoes, id, "Thing");
		Check(!none.text && none.why.starts_with(why), std::format("{}: no line, since {}", what, none.why));
	}
	{
		// The list, letter for letter.
		const auto        one = *line(Answer::kShoes, 0x0B000952, "Straps").text, two = *line(Answer::kNothing, 0xFE042805, "Belt").text;
		const std::string first = Marks::With("", one);
		std::vector<Lists::Entry> read;
		Log                       log;
		Lists::ReadList("Footwear.txt", first, read, log.tell);
		Check(first.starts_with("# Your own list") && first.ends_with(one + "\r\n") && read.size() == 1 && read[0].item.id == 0x952 && read[0].item.kind == "shoes" && read[0].item.bare == false && log.Has("1 item, 0 mistakes"), "a list that isn't there yet begins with three lines about itself, and the lists' own reader takes it: \"" + log.Last("list: ") + "\"");
		const std::string unix = "a.esp | 1 | boots\nb.esp | 2 | none";
		Check(Marks::With(unix, one) == unix + "\n" + one + "\n", "a list with other ends of lines keeps them, and a last line without one gets it");
		const std::string windows = "\xEF\xBB\xBF# mine\r\na.esp | 1 | boots | | my own words\r\n\r\n";
		Check(Marks::With(windows, one) == windows + one + "\r\n" && Marks::With("\n", one) == "\n" + one + "\n", "and nothing else in it changes");
		const auto both = Marks::With(Marks::With(windows, one), two);
		const auto back = Marks::WithoutLast(both);
		Check(back && back->list == windows + one + "\r\n" && back->line == two, "taken back: the last answer goes, and only that");
		const auto again = Marks::WithoutLast(back->list);
		Check(again && again->list == windows && again->line == one && !Marks::WithoutLast(again->list), "then the one before it, and never a line that he has written himself");
		const auto middle = Marks::WithoutLast(windows + one + "\r\nc.esp | 3 | socks\r\n# c.esp | 4 | socks | | x [said in the game]\r\n");
		Check(middle && middle->list == windows + "c.esp | 3 | socks\r\n# c.esp | 4 | socks | | x [said in the game]\r\n" && middle->line == one, "one that stands between his own lines goes from there, and a comment is his own");
		const auto open = Marks::WithoutLast(unix + "\n" + one);
		Check(open && open->list == unix + "\n" && open->line == one && !Marks::WithoutLast("") && !Marks::WithoutLast("\n"), "and one at the very end, without an end of its line");
		Check(Marks::IsPlain(windows) && Marks::IsPlain("") && !Marks::IsPlain(std::string_view{ "a\0b\0", 4 }), "a file in letters of two bytes each isn't written into");
	}
	const auto page = [](Scene& a_scene) {
		a_scene.Wardrobe();
		std::uint32_t id = 0xFE001910;
		for (const auto name : { "DMT_FootwearThingHigh1", "DMT_FootwearThingLow1", "DMT_FootwearThingSlot1", "DMT_FootwearMark1" }) {
			a_scene.Global(name, id++, 7.0F);
		}
		a_scene.Fill();
	};
	const auto asks = [](const Scene& a_scene) { return std::format("{:08X} on {:g}", static_cast<std::uint32_t>(a_scene.Feet("DMT_FootwearThingHigh1")) << 16 | static_cast<std::uint32_t>(a_scene.Feet("DMT_FootwearThingLow1")), a_scene.Feet("DMT_FootwearThingSlot1")); };
	const auto answers = [](Scene& a_scene, float a_number, std::uint32_t a_about = 0) { Game::Put(a_scene.ours.at("DMT_FootwearMark1") + Globals::At::kValue, static_cast<float>(a_about & 0xFFFF) * 10.0F + a_number); };
	const auto refused = [](const Scene& a_scene) { return a_scene.Feet("DMT_FootwearMark1") == -1.0F; };
	const auto says_what = [](std::string a_kind, std::size_t a_at) { return Lists::Height{ std::nullopt, "somewhere else", a_kind == "bare" || a_kind == "none", false, 0, a_at, a_kind, "Mine.txt, line " + std::to_string(a_at) }; };
	{
		Dressed p;
		page(p.s);
		p.r.Learn(p.s.handler);
		p.r.Give({}, { 0x00 });
		Check(asks(p.s) == "00000000 on 0" && p.s.Feet("DMT_FootwearMark1") == 0.0F && !p.log.Has("No page asks"), "the page's globals begin at 0");
		const auto straps = p.s.Armor(0xFE042805, "Leather Thing"), spikes = p.s.Armor(0x8B0F0F01, "Riveted Thing"), shoes = p.s.Armor(0x0B000001, "Boots");
		p.s.Wear({ 57, 58 }, straps);
		p.Pass(20);
		const bool early = asks(p.s) == "00000000 on 0";
		p.Pass(20);
		Check(early && p.s.Feet() == 900.0F && asks(p.s) == "FE042805 on 57", "a thing that nobody can place: once that has settled, the globals name it, " + asks(p.s));
		p.s.Wear({ 54 }, shoes);
		p.Pass(40);
		Check(p.s.Feet() == 300.0F && asks(p.s) == "00000000 on 0", "with a pair of shoes there's nothing to ask about");
		p.s.Off({ 54 });
		p.s.Wear({ 55 }, spikes);
		p.Pass(40);
		Check(asks(p.s) == "8B0F0F01 on 55", "of two such things the first is asked about, " + asks(p.s));
		Game::Put(p.s.ours.at("DMT_FootwearThingHigh1") + Globals::At::kValue, 3.0F);
		p.Pass();
		Check(asks(p.s) == "8B0F0F01 on 55", "whoever else writes there, the next pass puts it right");
		answers(p.s, 1.0F, 0x8B0F0F01);
		p.Pass();
		auto mark = p.r.TakeMark();
		Check(mark && mark->answer == Answer::kShoes && mark->id == 0x8B0F0F01 && mark->name == "Riveted Thing" && p.s.Feet("DMT_FootwearMark1") == 0.0F && !p.r.TakeMark(), "an answer: it's given out once, with the thing that it's about, and the global is 0 again");
		p.r.Give({ { 0x8B0F0F01, says_what("none", 1) } }, { 0x00 });
		p.Pass(40);
		Check(p.s.Feet() == 900.0F && asks(p.s) == "FE042805 on 57", "and with a line for it, the other one is asked about");
		answers(p.s, 1.0F, 0x8B0F0F01);
		p.Pass();
		Check(!p.r.TakeMark() && refused(p.s) && p.log.Has("mark: 38411 came from the page, and it's not about what the page has now"), "an answer that comes too late, about the one before: \"" + p.log.Last("mark: ") + "\"");
		p.Pass(40);
		Check(refused(p.s) && p.log.Count("mark: ") == 1, "        the page finds a -1 there, for as long as it takes, and the log has it once");
		p.s.Wear({ 55 }, shoes);  // in the very pass in which the answer comes, and it's time for a look at her clothes
		answers(p.s, 4.0F, 0xFE042805);
		p.now += 100ms;
		p.Pass();
		mark = p.r.TakeMark();
		Check(mark && mark->answer == Answer::kNothing && mark->id == 0xFE042805 && p.s.Feet("DMT_FootwearMark1") == 0.0F, "she changes in the very moment of an answer: it's about what the page has shown");
		p.r.RefuseMark();
		Check(refused(p.s), "and if it can't be written, the page finds a -1 as well");
		p.Pass();
		Check(asks(p.s) == "00000000 on 0" && p.s.Feet() == 900.0F, "and from then on it isn't asked about, though the number is still to settle");
		p.Pass(40);
		for (const std::uint32_t about : { 0x00000000U, 0xFE042805U }) {
			answers(p.s, 1.0F, about);
			p.Pass();
			Check(!p.r.TakeMark() && refused(p.s) && p.log.Last("mark: ").ends_with("and it's not about what the page has now"), std::format("an answer about {}, when there's nothing to ask about: \"{}\"", about == 0 ? "nothing" : "something", p.log.Last("mark: ")));
		}
		answers(p.s, 9.0F);
		p.Pass();
		mark = p.r.TakeMark();
		Check(mark && mark->answer == Answer::kBack, "but the last one can be taken back at any time");
		p.s.Off({ 55 });
		p.Pass(40);
		answers(p.s, 7.0F, 0xFE042805);
		p.Pass();
		Check(!p.r.TakeMark() && refused(p.s) && p.log.Has("mark: 102457 came from the page, and that's no answer"), "a number that's no answer: \"" + p.log.Last("mark: ") + "\"");
		answers(p.s, 2.0F, 0xFE042805);
		p.r.Restart();
		Check(asks(p.s) == "00000000 on 0" && p.s.Feet("DMT_FootwearMark1") == 0.0F, "a load: they're all 0, an answer from before with them");
		p.Pass(40);
		Check(!p.r.TakeMark() && asks(p.s) == "FE042805 on 57", "and then the thing is asked about anew");
		answers(p.s, 3.0F, 0xFE042805);
		p.Pass();
		p.r.Restart();
		Check(!p.r.TakeMark(), "an answer that a load comes after isn't given out any more");
		p.Pass(40);
		answers(p.s, 3.0F, 0xFE042805);
		p.Pass(3, 2);
		const bool waits = !p.r.TakeMark() && p.s.Feet("DMT_FootwearMark1") == 102453.0F;
		p.Pass();
		Check(waits && p.r.TakeMark(), "one that comes with a pass on another thread waits for the game's main one");
		const auto child = p.s.Race(0x00012345, 0x0C02A15F, {});
		Game::Put(p.s.player + Guard::At::kRace, child);
		p.Pass();
		answers(p.s, 1.0F, 0xFE042805);
		p.Pass(3);
		Check(!p.r.TakeMark() && refused(p.s) && asks(p.s) == "00000000 on 0" && p.log.Has("mark: 102451 came from the page, and she may not be read") && p.stopped.empty(), "a child: nothing is asked about, and no answer counts");
		answers(p.s, 9.0F);
		p.Pass();
		Check(!p.r.TakeMark() && refused(p.s) && p.log.Has("mark: 9 came from the page, and she may not be read"), "nor is one taken back");
	}
	{
		// This copy has lost the keyword that said what it is: then a line for the thing does, if its words don't.
		Dressed p;
		page(p.s);
		p.r.Learn(p.s.handler);
		constexpr std::uint32_t kWord = 0x0B000801;
		Lists::Heights          lines{ { kWord, says_what("wedges", 1) } };
		lines[kWord].keyword = true;
		p.r.Give(lines, { 0x00 });
		const auto pair = p.s.Armor(0x0B000950, "Thing", { kWord }), boots = p.s.Armor(0x0B000951, "Boots", { kWord });
		p.s.Wear({ 54 }, pair, p.s.Copy({}));
		p.Pass(40);
		const bool unknown = p.s.Feet() == 900.0F;
		lines[0x0B000950] = says_what("socks", 2);
		lines[0x0B000951] = says_what("socks", 3);
		p.r.Give(lines, { 0x00 });
		p.Pass(40);
		const bool his = p.s.Feet() == 100.0F;
		p.s.Wear({ 54 }, boots, p.s.Copy({}));
		p.Pass(40);
		Check(unknown && his && p.s.Feet() == 300.0F, "a copy that has lost its keyword: by its words, or else by a line for the thing, so an answer always settles it");
	}
	for (const std::string gone : { "DMT_FootwearThingHigh1", "DMT_FootwearThingLow1", "DMT_FootwearThingSlot1", "DMT_FootwearMark1" }) {
		Dressed p;
		page(p.s);
		std::erase(p.s.globals, p.s.ours.at(gone));
		p.s.Fill();
		p.r.Learn(p.s.handler);
		p.r.Give({}, { 0x00 });
		p.s.Wear({ 57 }, p.s.Armor(0xFE042805, "Leather Thing"));
		answers(p.s, 1.0F);
		p.Pass(40);
		const float still = gone == "DMT_FootwearMark1" ? 1.0F : 0.0F;  // it's put to 0 as the data loads, and never read
		Check(p.stopped.empty() && p.s.Feet() == 900.0F && !p.r.TakeMark() && p.log.Has("not there: " + gone + ". No page asks about a thing that nobody can place") && (still == 1.0F || p.s.Feet("DMT_FootwearMark1") == 1.0F), "without " + gone + " there's no page, and all the rest goes on");
	}
	{
		Dressed q;
		page(q.s);
		q.r.Learn(q.s.handler);
		q.s.Wear({ 57 }, q.s.Armor(0xFE042805, "A name that's too long to lie in a string itself"));
		q.Pass(100);
		const auto before = g_asked.load();
		q.Pass(1000);
		Check(g_asked.load() == before && asks(q.s) == "FE042805 on 57", "a thousand passes with a thing to ask about: the heap is asked for nothing");
	}
}

static void TestHisList()
{
	std::printf("TEST 20. The player's own word, on a real disk, in a whole session\n");
	const auto folder = *PluginsFolder(), lists = folder / "Footwear", own = std::filesystem::current_path() / "own" / "Footwear.txt";
	std::error_code problem;
	std::filesystem::remove_all(lists, problem);
	std::filesystem::remove_all(own.parent_path(), problem);
	std::filesystem::create_directories(own.parent_path(), problem);
	const auto text = [&] { std::ifstream in(own, std::ios::binary); return std::string{ std::istreambuf_iterator<char>{ in }, {} }; };
	// As the page does it, by what the globals say.
	const auto answers = [](Loaded& l, float a_number) {
		Game::Put(l.s.ours.at("DMT_FootwearMark1") + Globals::At::kValue, a_number == 9.0F ? a_number : l.s.Feet("DMT_FootwearThingLow1") * 10.0F + a_number);
		l.Play(500ms);
	};
	const auto refused = [](const Loaded& l) { return l.s.Feet("DMT_FootwearMark1") == -1.0F; };
	const auto begin = [&](Loaded& l) {
		l.s.Wardrobe();
		std::uint32_t id = 0xFE001910;
		for (const auto name : { "DMT_FootwearThingHigh1", "DMT_FootwearThingLow1", "DMT_FootwearThingSlot1", "DMT_FootwearMark1" }) {
			l.s.Global(name, id++, 0.0F);
		}
		const std::array things{ l.s.Armor(0x01000801, "Leather Thing"), l.s.Armor(0x01000802, "Riveted Thing") };
		l.s.Fill();
		g_ownList = own;
		Start();
		l.Ready();
		return things;
	};
	{
		Loaded     l;
		const auto [straps, spikes] = begin(l);
		l.s.Wear({ 57 }, straps);
		l.Play(500ms);
		const bool asked = l.s.Feet() == 900.0F && !std::filesystem::exists(own);
		answers(l, 1.0F);
		Check(asked && l.s.Feet() == 300.0F && l.s.Feet("DMT_FootwearMark1") == 0.0F && text().ends_with("some.esp | 801 | shoes | | Leather Thing [said in the game]\r\n") && Told::Has("mark: written into Footwear.txt: some.esp | 801 | shoes | | Leather Thing [said in the game]") && !std::filesystem::exists(own.string() + ".new"),
			"shoes: the line is on the disk, and the number follows at once; \"" + Told::Last("mark: ") + "\"");
		l.s.Off({ 57 });
		l.s.Wear({ 55 }, spikes);
		l.Play(500ms);
		answers(l, 4.0F);
		Check(l.s.Feet() == 0.0F && text().ends_with("Leather Thing [said in the game]\r\nsome.esp | 802 | none | | Riveted Thing [said in the game]\r\n"), "another, that has nothing to do with her feet: after the first");
		answers(l, 9.0F);
		Check(l.s.Feet() == 900.0F && text().ends_with("Leather Thing [said in the game]\r\n") && Told::Last("mark: ").contains("mark: taken back from Footwear.txt: some.esp | 802 | none"), "taken back: nobody can place it again; \"" + Told::Last("mark: ") + "\"");
		answers(l, 9.0F);
		answers(l, 9.0F);
		Check(refused(l) && !text().contains("[said") && text().starts_with("# Your own list") && Told::Last("mark: ").contains("mark: nothing is taken back. No line in Footwear.txt has come from the page"), "and again, until there's none: \"" + Told::Last("mark: ") + "\"");
		WriteFile(own, "# mine\nSome.esp | 802 | boots");
		answers(l, 2.0F);
		Check(l.s.Feet() == 100.0F && text() == "# mine\nSome.esp | 802 | boots\nsome.esp | 802 | socks | | Riveted Thing [said in the game]\n", "a list that he has written in meanwhile keeps his lines, and the last one counts");
	}
	{
		Loaded     l;
		const auto [straps, spikes] = begin(l);
		l.s.Wear({ 55 }, spikes);
		l.s.Wear({ 57 }, straps);
		l.Play(500ms);
		Check(l.s.Feet() == 900.0F && l.s.Feet("DMT_FootwearThingLow1") == static_cast<float>(0x801), "the next session, or another character: what he has said still counts, and only the other thing is asked about");
		const std::string wide{ "\xFF\xFE" "a\0b\0", 6 };
		WriteFile(own, wide);
		answers(l, 1.0F);
		Check(refused(l) && text() == wide && Told::Last("mark: ").contains("mark: nothing is written. Footwear.txt is there, and it isn't plain text") && !g_idle, "a file that isn't plain text stays as it is: \"" + Told::Last("mark: ") + "\"");
		WriteFile(own, std::string(1U << 20, '#'));
		answers(l, 1.0F);
		Check(refused(l) && std::filesystem::file_size(own) == 1U << 20 && Told::Last("mark: ").contains("mark: nothing is written. Footwear.txt is there, and ") && !g_idle, "and one that's full: \"" + Told::Last("mark: ") + "\"");
		std::filesystem::remove(own);
		std::filesystem::create_directories(own / "in the way");
		answers(l, 1.0F);
		Check(refused(l) && std::filesystem::is_directory(own) && Told::Last("mark: ").contains("mark: nothing is written") && !g_idle && l.s.Feet() == 900.0F, "something else in its place: \"" + Told::Last("mark: ") + "\"");
		std::filesystem::remove_all(own);
		std::filesystem::create_directories(own.string() + ".new/in the way");
		answers(l, 1.0F);
		Check(refused(l) && !std::filesystem::exists(own) && Told::Last("mark: ").contains("mark: nothing is written. Windows won't let Footwear.txt be written") && !g_idle, "nowhere to write it: \"" + Told::Last("mark: ") + "\"");
		std::filesystem::remove_all(own.string() + ".new");
		WriteFile(own, "# mine\r\n");
		for (const auto& [share, why] : { std::pair{ 0UL, "mark: nothing is written. Footwear.txt is there, and it can't be just now" }, std::pair{ 1UL, "mark: nothing is written. Windows won't let Footwear.txt be written" } }) {
			const auto open = CreateFileW(own.wstring().c_str(), 0x80000000UL, share, nullptr, 3, 0, nullptr);  // another program has it: to read, and it lets others read it too, or nobody
			answers(l, 1.0F);
			const bool said = refused(l) && Told::Last("mark: ").contains(why) && !g_idle && !std::filesystem::exists(own.string() + ".new");
			CloseHandle(open);
			Check(said && text() == "# mine\r\n", std::format("another program has it open{}: \"{}\"", share == 0 ? ", alone" : "", Told::Last("mark: ")));
		}
		answers(l, 1.0F);
		Check(text().starts_with("# mine\r\nsome.esp") && text().ends_with("some.esp | 801 | shoes | | Leather Thing [said in the game]\r\n") && l.s.Feet() == 300.0F, "and once there is, all's well");
	}
	std::filesystem::remove_all(lists, problem);
	std::filesystem::remove_all(own.parent_path(), problem);
}

// Fallout 4 Online: the chat box in the HUD's bottom-left corner (src/game/ChatHudRules.h).

#include "Test.h"

#include "game/ChatHudRules.h"

TEST("chat box: nothing to show, no box; a fresh line shows with its name marked for coloring")
{
	using ChatHudRules::Entry;
	CHECK(!ChatHudRules::Build({}, std::nullopt, false));
	const auto panel = ChatHudRules::Build({ { "Server", "Welcome", true, 1.0 }, { "amy", "hi", false, 0.5 } }, std::nullopt, true);
	CHECK(panel.has_value());
	CHECK(panel->log == "Server: Welcome\namy: hi");
	CHECK((panel->names == std::vector<ChatHudRules::NameSpan>{ { 0, 7, true }, { 16, 20, false } }));
	CHECK(!panel->typing);
	CHECK(panel->input.empty());  // no cursor either: an idle box is the same box every time, so it isn't redrawn
	CHECK(panel == ChatHudRules::Build({ { "Server", "Welcome", true, 1.2 }, { "amy", "hi", false, 0.7 } }, std::nullopt, false));
}

TEST("chat box: a line goes after its time, unless the box is open for typing")
{
	using ChatHudRules::Entry;
	const std::vector<Entry> talk{ { "amy", "old", false, ChatHudRules::SHOW_FOR + 1.0 }, { "zed", "new", false, 2.0 } };
	CHECK(ChatHudRules::Build(talk, std::nullopt, false)->log == "zed: new");
	CHECK(!ChatHudRules::Build({ talk[0] }, std::nullopt, false));
	const auto typing = ChatHudRules::Build(talk, std::string{}, false);
	CHECK(typing->log == "amy: old\nzed: new");
	// Opened with nothing said yet: the box is there to type in.
	const auto empty = ChatHudRules::Build({}, std::string{}, true);
	CHECK(empty.has_value());
	CHECK(empty->log.empty());
	CHECK(empty->typing);
}

TEST("chat box: the line being typed shows with a blinking cursor, and a hint until something is typed")
{
	const auto empty = ChatHudRules::Build({}, std::string{}, true);
	CHECK(empty->input == "Say: _");
	CHECK(empty->hint == "Enter sends - Esc closes");
	const auto typed = ChatHudRules::Build({}, std::string{ "hello" }, true);
	CHECK(typed->input == "Say: hello_");
	CHECK(typed->hint.empty());
	const auto blink = ChatHudRules::Build({}, std::string{ "hello" }, false);
	CHECK(blink->input == "Say: hello");
	CHECK(*typed != *blink);  // a change, so the box is drawn again
}

TEST("chat box: only the newest lines, and no more rows than the box holds")
{
	using ChatHudRules::Entry;
	std::vector<Entry> talk;
	for (int i = 0; i < 20; ++i) {
		talk.push_back({ "amy", std::format("line {}", i), false, 1.0 });
	}
	const auto idle = ChatHudRules::Build(talk, std::nullopt, false);
	CHECK(std::ranges::count(idle->log, '\n') + 1 == static_cast<std::ptrdiff_t>(ChatHudRules::IDLE_LINES));
	CHECK(idle->log.ends_with("amy: line 19"));
	CHECK(idle->log.starts_with("amy: line 14"));
	CHECK(idle->names.size() == ChatHudRules::IDLE_LINES);
	const auto typing = ChatHudRules::Build(talk, std::string{}, false);
	CHECK(std::ranges::count(typing->log, '\n') + 1 == static_cast<std::ptrdiff_t>(ChatHudRules::TYPING_LINES));
	// Long lines wrap to several rows each: fewer of them fit, the newest always.
	std::vector<Entry> longTalk;
	for (int i = 0; i < 10; ++i) {
		longTalk.push_back({ "amy", std::string(160, static_cast<char>('a' + i)), false, 1.0 });
	}
	const auto wrapped = ChatHudRules::Build(longTalk, std::string{}, false);
	const auto lines = static_cast<std::size_t>(std::ranges::count(wrapped->log, '\n') + 1);
	CHECK(lines >= 1);
	CHECK(lines < ChatHudRules::TYPING_LINES);
	CHECK(wrapped->log.ends_with(std::string(160, 'j')));
	std::size_t rows = 0;
	for (std::size_t i = 0; i < lines; ++i) {
		rows += ChatHudRules::EstimateRows("amy: " + std::string(160, 'a'));
	}
	CHECK(rows <= ChatHudRules::MAX_ROWS);
	// One line too long for the whole box still shows.
	CHECK(ChatHudRules::Build({ { "amy", std::string(4000, 'a'), false, 1.0 } }, std::nullopt, false).has_value());
}

TEST("chat box: nothing a player sends can break the box's lines, and names are counted as the HUD counts")
{
	using ChatHudRules::Entry;
	const auto panel = ChatHudRules::Build({ { "bad\nname", "two\nlines\tand a tab", false, 1.0 }, { "zed", "ok", false, 1.0 } }, std::nullopt, false);
	CHECK(panel->log == "badname: twolinesand a tab\nzed: ok");
	CHECK(ChatHudRules::Build({}, std::string{ "a\nb" }, false)->input == "Say: ab");
	// A two-byte character is one unit to the HUD, an emoji two: the second name's color starts where the HUD has it.
	CHECK(ChatHudRules::Utf16Length("abc") == 3);
	CHECK(ChatHudRules::Utf16Length("\xD0\x96") == 1);
	CHECK(ChatHudRules::Utf16Length("\xF0\x9F\x98\x80") == 2);
	CHECK(ChatHudRules::Utf16Length("\xFF") == 1);  // a stray byte: one box
	const auto mixed = ChatHudRules::Build({ { "\xD0\x96\xD0\x96", "\xF0\x9F\x98\x80", false, 1.0 }, { "zed", "ok", false, 1.0 } }, std::nullopt, false);
	CHECK((mixed->names == std::vector<ChatHudRules::NameSpan>{ { 0, 3, false }, { 7, 11, false } }));
	// A very long name is cut as the players list cuts it.
	const auto longName = ChatHudRules::Build({ { std::string(60, 'n'), "hi", false, 1.0 } }, std::nullopt, false);
	CHECK(longName->names.front().end == ChatHudRules::NAME_LENGTH + 1);
}

TEST("chat box: it is as tall as its text, with the typed line under a rule")
{
	ChatHudRules::Panel idle;
	idle.log = "amy: hi";
	const auto small = ChatHudRules::LayOut(idle, 20.0, 0.0, 0.0);
	CHECK(small.height == ChatHudRules::PAD_Y * 2.0 + 20.0);
	CHECK(!small.rule);
	ChatHudRules::Panel typing = idle;
	typing.typing = true;
	const auto open = ChatHudRules::LayOut(typing, 20.0, 22.0, 0.0);
	CHECK(open.rule);
	CHECK(open.ruleTop > ChatHudRules::PAD_Y + 20.0);
	CHECK(open.inputTop > open.ruleTop);
	CHECK(open.height == open.inputTop + 22.0 + ChatHudRules::PAD_Y);
	// Nothing said yet: the typed line and its hint alone, no rule over them.
	typing.log.clear();
	const auto bare = ChatHudRules::LayOut(typing, 0.0, 22.0, 21.0);
	CHECK(!bare.rule);
	CHECK(bare.inputTop == ChatHudRules::PAD_Y);
	CHECK(bare.hintTop == ChatHudRules::PAD_Y + 22.0);
	CHECK(bare.height == ChatHudRules::PAD_Y * 2.0 + 43.0);
	// The HUD's own measure counts; without one, the estimate (a row per line, more for a line that wraps).
	CHECK(ChatHudRules::FieldHeight(40.0, "a\nb") == 40.0 + PlayersHudRules::GUTTER + 2.0);
	CHECK(ChatHudRules::FieldHeight(std::nullopt, "a\nb") == 2.0 * ChatHudRules::ROW_HEIGHT + PlayersHudRules::GUTTER + 2.0);
	CHECK(ChatHudRules::FieldHeight(0.0, "a") == ChatHudRules::ROW_HEIGHT + PlayersHudRules::GUTTER + 2.0);
	CHECK(ChatHudRules::FieldHeight(std::nullopt, std::string(400, 'a')) > 2.0 * ChatHudRules::ROW_HEIGHT);
	CHECK(ChatHudRules::FieldHeight(30.0, "") == 0.0);
}

TEST("chat box: bottom left of the screen, over the health bar, growing upwards, on any screen")
{
	ChatHudRules::Layout layout;
	layout.height = 100.0;
	const auto wide = ChatHudRules::Place({}, layout);
	CHECK(wide.x == ChatHudRules::MARGIN_X);
	CHECK(wide.y == 720.0 - ChatHudRules::BOTTOM_GAP - 100.0);
	CHECK(wide.scale == 1.0);
	layout.height = 200.0;
	CHECK(ChatHudRules::Place({}, layout).y == 720.0 - ChatHudRules::BOTTOM_GAP - 200.0);  // the bottom stays put
	// 4:3: the stage's left edge is off the screen; the box starts at the screen's edge, not the stage's.
	const auto narrow = ChatHudRules::Place({ 160.0, 0.0, 1120.0, 720.0 }, layout);
	CHECK(narrow.x == 160.0 + ChatHudRules::MARGIN_X);
	// 21:9: the screen is wider than the stage.
	CHECK(ChatHudRules::Place({ -220.0, 0.0, 1500.0, 720.0 }, layout).x == -220.0 + ChatHudRules::MARGIN_X);
	// Too tall for the room under the players list: drawn smaller, its bottom still in place, never under half size.
	layout.height = 876.0;
	const auto tall = ChatHudRules::Place({}, layout);
	CHECK(tall.scale == 0.5);
	CHECK(tall.y == 720.0 - ChatHudRules::BOTTOM_GAP - 438.0);
	layout.height = 500.0;
	const auto fits = ChatHudRules::Place({}, layout);
	CHECK(fits.scale < 1.0);
	CHECK(fits.y >= ChatHudRules::TOP_GAP - 0.001);
	// A stage that makes no sense: the whole 16:9 stage.
	layout.height = 100.0;
	const auto nan = std::numeric_limits<double>::quiet_NaN();
	CHECK(ChatHudRules::Place({ nan, nan, nan, nan }, layout).x == ChatHudRules::MARGIN_X);
	CHECK(ChatHudRules::Place({ 0.0, 0.0, 0.0, 0.0 }, layout).y == 720.0 - ChatHudRules::BOTTOM_GAP - 100.0);
}

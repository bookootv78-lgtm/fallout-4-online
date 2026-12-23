// Fallout 4 Online: the chat box in the HUD's bottom-left corner (src/game/ChatHudRules.h).

#include "Test.h"

#include "game/ChatHudRules.h"

namespace
{
	std::string Talk(const ChatHudRules::Panel& a_panel)
	{
		std::string talk;
		for (const auto& line : a_panel.lines) {
			talk += (talk.empty() ? "" : "\n") + line.Whole();
		}
		return talk;
	}
}

TEST("chat box: nothing to show, no box; a fresh line shows, and an idle box is the same box every time")
{
	using ChatHudRules::Entry;
	CHECK(!ChatHudRules::Build({}, std::nullopt, false));
	const auto panel = ChatHudRules::Build({ { "Server", "Welcome", true, 1.0 }, { "amy", "hi", false, 0.5, 7 } }, std::nullopt, true);
	CHECK(panel.has_value());
	CHECK(Talk(*panel) == "Server: Welcome\namy: hi");
	CHECK(panel->lines[0].server);
	CHECK(panel->lines[0].name == "Server:");
	CHECK(!panel->lines[1].server);
	CHECK(!panel->typing);
	CHECK(panel->input.empty());  // no cursor either, so it isn't redrawn as time passes
	CHECK(!panel->ask);
	CHECK(panel == ChatHudRules::Build({ { "Server", "Welcome", true, 1.2 }, { "amy", "hi", false, 0.7, 7 } }, std::nullopt, false));
}

TEST("chat box: a line goes after its time, unless the box is open for typing")
{
	using ChatHudRules::Entry;
	const std::vector<Entry> talk{ { "amy", "old", false, ChatHudRules::SHOW_FOR + 1.0 }, { "zed", "new", false, 2.0 } };
	CHECK(Talk(*ChatHudRules::Build(talk, std::nullopt, false)) == "zed: new");
	CHECK(!ChatHudRules::Build({ talk[0] }, std::nullopt, false));
	const auto typing = ChatHudRules::Build(talk, std::string{}, false);
	CHECK(Talk(*typing) == "amy: old\nzed: new");
	// Opened with nothing said yet: the box is there to type in.
	const auto empty = ChatHudRules::Build({}, std::string{}, true);
	CHECK(empty.has_value());
	CHECK(empty->lines.empty());
	CHECK(empty->typing);
}

TEST("chat box: the line being typed shows with a blinking cursor, and a hint until something is typed")
{
	const auto empty = ChatHudRules::Build({}, std::string{}, true);
	CHECK(empty->input == "Say: _");
	CHECK(empty->hint == "Enter sends - Esc closes - right-click for quick lines");
	const auto typed = ChatHudRules::Build({}, std::string{ "hello" }, true);
	CHECK(typed->input == "Say: hello_");
	CHECK(typed->hint.empty());
	const auto blink = ChatHudRules::Build({}, std::string{ "hello" }, false);
	CHECK(blink->input == "Say: hello");
	CHECK(*typed != *blink);  // a change, so the box is drawn again
	// With another player's line up, the hint says its name can be clicked.
	CHECK(ChatHudRules::Build({ { "amy", "hi", false, 1.0, 7 } }, std::string{}, true)->hint == "Enter sends - Esc closes - click a name to trade, right-click it for more");
}

TEST("chat box: only the newest lines, and no more rows than the box holds")
{
	using ChatHudRules::Entry;
	std::vector<Entry> talk;
	for (int i = 0; i < 20; ++i) {
		talk.push_back({ "amy", std::format("line {}", i), false, 1.0 });
	}
	const auto idle = ChatHudRules::Build(talk, std::nullopt, false);
	CHECK(idle->lines.size() == ChatHudRules::IDLE_LINES);
	CHECK(idle->lines.back().text == "line 19");
	CHECK(idle->lines.front().text == "line 14");
	const auto typing = ChatHudRules::Build(talk, std::string{}, false);
	CHECK(typing->lines.size() == ChatHudRules::TYPING_LINES);
	// Long lines wrap to several rows each: fewer of them fit, the newest always.
	std::vector<Entry> longTalk;
	for (int i = 0; i < 10; ++i) {
		longTalk.push_back({ "amy", std::string(160, static_cast<char>('a' + i)), false, 1.0 });
	}
	const auto wrapped = ChatHudRules::Build(longTalk, std::string{}, false);
	CHECK(wrapped->lines.size() >= 1);
	CHECK(wrapped->lines.size() < ChatHudRules::TYPING_LINES);
	CHECK(wrapped->lines.back().text == std::string(160, 'j'));
	std::size_t rows = 0;
	for (const auto& line : wrapped->lines) {
		rows += ChatHudRules::EstimateRows(line.Whole());
	}
	CHECK(rows <= ChatHudRules::MAX_ROWS);
	// One line too long for the whole box still shows.
	CHECK(ChatHudRules::Build({ { "amy", std::string(4000, 'a'), false, 1.0 } }, std::nullopt, false).has_value());
}

TEST("chat box: nothing a player sends can break the box's lines, and a name is counted as the HUD counts")
{
	using ChatHudRules::Entry;
	const auto panel = ChatHudRules::Build({ { "bad\nname", "two\nlines\tand a tab", false, 1.0 }, { "zed", "ok", false, 1.0 } }, std::nullopt, false);
	CHECK(Talk(*panel) == "badname: twolinesand a tab\nzed: ok");
	CHECK(ChatHudRules::Build({}, std::string{ "a\nb" }, false)->input == "Say: ab");
	// A two-byte character is one unit to the HUD, an emoji two: the name's color ends where the HUD has its end.
	CHECK(ChatHudRules::Utf16Length("abc") == 3);
	CHECK(ChatHudRules::Utf16Length("\xD0\x96") == 1);
	CHECK(ChatHudRules::Utf16Length("\xF0\x9F\x98\x80") == 2);
	CHECK(ChatHudRules::Utf16Length("\xFF") == 1);  // a stray byte: one box
	CHECK(ChatHudRules::Utf16Length(ChatHudRules::Build({ { "\xD0\x96\xD0\x96", "x", false, 1.0 } }, std::nullopt, false)->lines[0].name) == 3);
	// A very long name is cut as the players list cuts it.
	const auto longName = ChatHudRules::Build({ { std::string(60, 'n'), "hi", false, 1.0 } }, std::nullopt, false);
	CHECK(longName->lines[0].name.size() == ChatHudRules::NAME_LENGTH + 1);
}

TEST("chat box: another player's name can be clicked to trade, never the server's or our own")
{
	using ChatHudRules::Entry;
	const auto panel = ChatHudRules::Build({ { "Server", "hi", true, 1.0, 0 }, { "You", "hi", false, 1.0, 3, true }, { "amy", "hi", false, 1.0, 7 } }, std::string{}, false);
	CHECK(panel->lines[0].trade == 0);
	CHECK(panel->lines[1].trade == 0);
	CHECK(panel->lines[2].trade == 7);
	// The name's place: the line's first row, from the text's left edge, as wide as the name.
	const auto target = ChatHudRules::NameTarget(40.0, 50.0, 7);
	CHECK(target.click == ChatHudRules::Click::kTrade);
	CHECK(target.player == 7);
	CHECK(target.top == 40.0);
	CHECK(target.right - target.left == 58.0);
	// A click lands on it wherever the box is drawn: here at (28, 400) at full size on the 16:9 stage.
	const PlayersHudRules::Spot spot{ 28.0, 400.0, 1.0 };
	const auto                  x = (28.0 + ChatHudRules::ACCENT + ChatHudRules::PAD_X + 10.0) / 1280.0;
	const auto                  hit = ChatHudRules::HitTest({ target }, {}, spot, x, 450.0 / 720.0);
	CHECK(hit.click == ChatHudRules::Click::kTrade);
	CHECK(hit.player == 7);
	CHECK(ChatHudRules::HitTest({ target }, {}, spot, x, 470.0 / 720.0).click == ChatHudRules::Click::kNone);  // the row under it
	CHECK(ChatHudRules::HitTest({ target }, {}, spot, 0.5, 450.0 / 720.0).click == ChatHudRules::Click::kNone);  // the text beside it
	// On a 4:3 screen the stage's edges are off it: the same fraction of the screen is another place on the stage.
	const PlayersHudRules::Stage narrow{ 160.0, 0.0, 1120.0, 720.0 };
	const PlayersHudRules::Spot  narrowSpot{ 188.0, 400.0, 1.0 };
	const auto                   narrowX = (188.0 + ChatHudRules::ACCENT + ChatHudRules::PAD_X + 10.0 - 160.0) / 960.0;
	CHECK(ChatHudRules::HitTest({ target }, narrow, narrowSpot, narrowX, 450.0 / 720.0).player == 7);
	// A box drawn at half size: its targets are half as far from its corner.
	const PlayersHudRules::Spot half{ 28.0, 400.0, 0.5 };
	CHECK(ChatHudRules::HitTest({ target }, {}, half, (28.0 + (ChatHudRules::ACCENT + ChatHudRules::PAD_X + 10.0) / 2.0) / 1280.0, 425.0 / 720.0).player == 7);
	// A click that makes no sense, or no box: nothing.
	const auto nan = std::numeric_limits<double>::quiet_NaN();
	CHECK(ChatHudRules::HitTest({ target }, {}, spot, nan, 0.5).click == ChatHudRules::Click::kNone);
	CHECK(ChatHudRules::HitTest({ target }, {}, spot, 1.5, 0.5).click == ChatHudRules::Click::kNone);
	CHECK(ChatHudRules::HitTest({}, {}, {}, 0.1, 0.9).click == ChatHudRules::Click::kNone);
	CHECK(ChatHudRules::HitTest({ target }, {}, { 0.0, 0.0, 0.0 }, 0.1, 0.9).click == ChatHudRules::Click::kNone);
}

TEST("chat box: a trade request shows over the talk until answered, with buttons once the box is open")
{
	using ChatHudRules::Entry;
	// Nothing said, nobody typing: the request alone brings the box up, and says how to answer.
	const auto idle = ChatHudRules::Build({}, std::nullopt, false, "amy", "Y");
	CHECK(idle.has_value());
	CHECK(idle->ask->text == "amy wants to trade");
	CHECK(idle->ask->buttons.empty());
	CHECK(idle->ask->hint == "Press Y to answer");
	const auto open = ChatHudRules::Build({}, std::string{}, false, "amy", "Y");
	CHECK((open->ask->buttons == std::vector<std::string>{ "Accept", "Decline", "Block" }));
	CHECK(open->ask->hint.empty());
	CHECK(!ChatHudRules::Build({}, std::string{}, false)->ask);
	// The buttons sit side by side, each as wide as its text, in the order of what they do.
	// A name's menu: five buttons, more than one row of the box holds, each with the player it is about.
	const auto menu = ChatHudRules::MenuAsk("amy", 7);
	CHECK(menu.text == "amy");
	CHECK((menu.buttons == std::vector<std::string>{ "Trade", "Whisper", "Invite to party", "Mute", "Block trades", "Report", "Close" }));
	// An admin's menu can also take the player's lines out of everyone's chat.
	const auto adminMenu = ChatHudRules::MenuAsk("amy", 7, true);
	CHECK((adminMenu.buttons == std::vector<std::string>{ "Trade", "Whisper", "Invite to party", "Mute", "Block trades", "Report", "Delete lines", "Close" }));
	CHECK(adminMenu.clicks.size() == adminMenu.buttons.size());
	CHECK(adminMenu.clicks[5] == ChatHudRules::Click::kReport);
	CHECK(adminMenu.clicks[6] == ChatHudRules::Click::kDelete);
	CHECK(adminMenu.clicks[7] == ChatHudRules::Click::kClose);
	// Opened from a line that has a number, it can take out that line alone.
	const auto lineMenu = ChatHudRules::MenuAsk("amy", 7, true, true);
	CHECK((lineMenu.buttons == std::vector<std::string>{ "Trade", "Whisper", "Invite to party", "Mute", "Block trades", "Report", "Delete this line", "Delete lines", "Close" }));
	CHECK(lineMenu.clicks[6] == ChatHudRules::Click::kDeleteLine);
	CHECK(ChatHudRules::MenuAsk("amy", 7, false, true).buttons == menu.buttons);  // never a player's
	// A name's target carries its line's number, and a click on it brings the number back.
	const auto named = ChatHudRules::NameTarget(40.0, 30.0, 7, ChatHudRules::ROW_HEIGHT, 0xABCD);
	CHECK(named.line == 0xABCD);
	CHECK(ChatHudRules::HitTest({ named }, {}, { 0.0, 0.0, 1.0 }, (named.left + 1.0) / 1280.0, (named.top + 1.0) / 720.0).line == 0xABCD);
	CHECK(menu.clicks.size() == menu.buttons.size());
	CHECK(menu.clicks[1] == ChatHudRules::Click::kWhisper);
	// (The rows are measured without Whisper: five buttons, two rows.)
	const std::vector<double>              menuWidths{ 40.0, 110.0, 40.0, 90.0, 40.0 };
	const std::vector<ChatHudRules::Click> menuClicks{ ChatHudRules::Click::kTrade, ChatHudRules::Click::kInvite, ChatHudRules::Click::kMute, ChatHudRules::Click::kBlockTrades,
		ChatHudRules::Click::kClose };
	const auto menuTargets = ChatHudRules::ButtonTargets(30.0, menuWidths, menuClicks, menu.player);
	CHECK(menuTargets.size() == 5);
	CHECK(menuTargets[0].click == ChatHudRules::Click::kTrade);
	CHECK(menuTargets[1].click == ChatHudRules::Click::kInvite);
	CHECK(menuTargets[3].click == ChatHudRules::Click::kBlockTrades);
	CHECK(menuTargets[4].click == ChatHudRules::Click::kClose);
	for (const auto& target : menuTargets) {
		CHECK(target.player == 7);
		CHECK(target.right <= ChatHudRules::WIDTH - ChatHudRules::PAD_X);
	}
	CHECK(menuTargets[0].top == 30.0);
	CHECK(menuTargets.back().top == 30.0 + ChatHudRules::BUTTON_HEIGHT + ChatHudRules::BUTTON_ROW_GAP);  // a second row
	CHECK(menuTargets[2].top == 30.0);
	CHECK(menuTargets[3].top == menuTargets.back().top);
	CHECK(menuTargets[3].left == menuTargets[0].left);
	CHECK(ChatHudRules::ButtonsHeight(menuWidths, menuClicks) == ChatHudRules::BUTTON_HEIGHT * 2.0 + ChatHudRules::BUTTON_ROW_GAP);
	CHECK(ChatHudRules::ButtonsHeight({ 50.0, 60.0, 40.0 }) == ChatHudRules::BUTTON_HEIGHT);
	CHECK(ChatHudRules::ButtonsHeight({}) == 0.0);
	// One button wider than the box still gets a row of its own, not rows without end.
	CHECK(ChatHudRules::ButtonTargets(0.0, { 900.0, 900.0 }, menuClicks).back().top == ChatHudRules::BUTTON_HEIGHT + ChatHudRules::BUTTON_ROW_GAP);
	// The ready lines: each target says which line it is.
	const auto quick = ChatHudRules::QuickAsk();
	CHECK((quick.buttons == std::vector<std::string>{ "Help!", "Follow me", "Thanks", "Trade?", "Close" }));
	const auto quickTargets = ChatHudRules::ButtonTargets(0.0, { 40.0, 70.0, 50.0, 50.0, 40.0 }, quick.clicks, 99);
	CHECK(quickTargets[2].click == ChatHudRules::Click::kQuick);
	CHECK(quickTargets[2].player == 2);
	CHECK(quickTargets[4].click == ChatHudRules::Click::kClose);
	CHECK(ChatHudRules::QuickLine(2) == "Thanks");
	CHECK(ChatHudRules::QuickLine(4).empty());
	// A party invite: shown idle with how to answer, open with its two buttons; and it takes a trade request's place.
	const auto invitedIdle = ChatHudRules::BuildTyping({}, std::nullopt, false, {}, "Y", {}, {}, ChatHudRules::InviteAsk("amy", false, "Y"));
	CHECK(invitedIdle);
	CHECK(invitedIdle->ask->text == "amy invites you to their party");
	CHECK(invitedIdle->ask->buttons.empty());
	CHECK(invitedIdle->ask->hint == "Press Y to answer");
	const auto invitedOpen = ChatHudRules::BuildTyping({}, ChatHudRules::Typing{}, false, {}, "Y", {}, {}, ChatHudRules::InviteAsk("amy", true, "Y"));
	CHECK((invitedOpen->ask->buttons == std::vector<std::string>{ "Accept", "Decline" }));
	CHECK((invitedOpen->ask->clicks == std::vector<ChatHudRules::Click>{ ChatHudRules::Click::kPartyAccept, ChatHudRules::Click::kPartyDecline }));
	CHECK(ChatHudRules::BuildTyping({}, ChatHudRules::Typing{}, false, "bob", "Y", {}, {}, menu)->ask->text == "amy");  // the menu the player opened is on top

	const auto buttons = ChatHudRules::ButtonTargets(30.0, { 50.0, 60.0, 40.0 });
	CHECK(buttons.size() == 3);
	CHECK(buttons[0].click == ChatHudRules::Click::kAccept);
	CHECK(buttons[1].click == ChatHudRules::Click::kDecline);
	CHECK(buttons[2].click == ChatHudRules::Click::kBlock);
	CHECK(buttons[0].left == ChatHudRules::ACCENT + ChatHudRules::PAD_X);
	CHECK(buttons[0].right - buttons[0].left == 50.0 + ChatHudRules::BUTTON_PAD * 2.0);
	CHECK(buttons[1].left == buttons[0].right + ChatHudRules::BUTTON_GAP);
	CHECK(buttons[2].left == buttons[1].right + ChatHudRules::BUTTON_GAP);
	CHECK(buttons[2].right <= ChatHudRules::WIDTH);
	const PlayersHudRules::Spot spot{ 0.0, 0.0, 1.0 };
	CHECK(ChatHudRules::HitTest(buttons, {}, spot, (buttons[1].left + 5.0) / 1280.0, 40.0 / 720.0).click == ChatHudRules::Click::kDecline);
	CHECK(ChatHudRules::HitTest(buttons, {}, spot, (buttons[0].right + 2.0) / 1280.0, 40.0 / 720.0).click == ChatHudRules::Click::kNone);  // the gap between two
}

TEST("chat box: it is as tall as its parts, the request on top and the typed line at the bottom")
{
	ChatHudRules::Panel idle;
	idle.lines.push_back({ "amy:", "hi" });
	const auto small = ChatHudRules::LayOut(idle, 0.0, 0.0, { 20.0 }, 0.0, 0.0);
	CHECK(small.height == ChatHudRules::PAD_Y * 2.0 + 20.0);
	CHECK(!small.rule);
	CHECK(!small.askRule);
	CHECK((small.lineTops == std::vector<double>{ ChatHudRules::PAD_Y }));
	ChatHudRules::Panel typing = idle;
	typing.typing = true;
	const auto open = ChatHudRules::LayOut(typing, 0.0, 0.0, { 20.0, 40.0 }, 22.0, 0.0);
	CHECK((open.lineTops == std::vector<double>{ ChatHudRules::PAD_Y, ChatHudRules::PAD_Y + 20.0 }));
	CHECK(open.rule);
	CHECK(open.ruleTop > ChatHudRules::PAD_Y + 60.0);
	CHECK(open.inputTop > open.ruleTop);
	CHECK(open.height == open.inputTop + 22.0 + ChatHudRules::PAD_Y);
	// Nothing said yet: the typed line and its hint alone, no rule over them.
	typing.lines.clear();
	const auto bare = ChatHudRules::LayOut(typing, 0.0, 0.0, {}, 22.0, 21.0);
	CHECK(!bare.rule);
	CHECK(bare.inputTop == ChatHudRules::PAD_Y);
	CHECK(bare.hintTop == ChatHudRules::PAD_Y + 22.0);
	CHECK(bare.height == ChatHudRules::PAD_Y * 2.0 + 43.0);
	// A request: its text, its buttons, a rule, then the talk. Alone, no rule.
	ChatHudRules::Panel asked = idle;
	asked.ask = ChatHudRules::Ask{ "amy wants to trade", {}, "Press Y to answer" };
	const auto with = ChatHudRules::LayOut(asked, 20.0, 24.0, { 20.0 }, 0.0, 0.0);
	CHECK(with.askTop == ChatHudRules::PAD_Y);
	CHECK(with.buttonsTop == ChatHudRules::PAD_Y + 20.0 + ChatHudRules::ASK_GAP);
	CHECK(with.askRule);
	CHECK(with.askRuleTop > with.buttonsTop + 24.0);
	CHECK(with.lineTops[0] > with.askRuleTop);
	CHECK(with.height == with.lineTops[0] + 20.0 + ChatHudRules::PAD_Y);
	asked.lines.clear();
	const auto alone = ChatHudRules::LayOut(asked, 20.0, 24.0, {}, 0.0, 0.0);
	CHECK(!alone.askRule);
	CHECK(alone.height == ChatHudRules::PAD_Y * 2.0 + 20.0 + ChatHudRules::ASK_GAP + 24.0);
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

TEST("chat box: channels have their colors and labels, a whisper reads as one, and the open box shows its tab's lines")
{
	using ChatChannels::Channel;
	using ChatHudRules::Entry;
	std::vector<Entry> talk;
	talk.push_back({ "amy", "hello all", false, 9.0, 7 });
	talk.push_back({ "amy", "over here", false, 8.0, 7, false, {}, false, false, Channel::kParty });
	talk.push_back({ "bob", "raid at 8", false, 7.0, 8, false, {}, false, false, Channel::kClan });
	talk.push_back({ "bob", "selling stimpaks", false, 6.0, 8, false, {}, false, false, Channel::kTrade });
	talk.push_back({ "amy", "psst", false, 5.0, 7, false, {}, false, false, Channel::kWhisper });
	talk.push_back({ "You", "what?", false, 4.0, 1, true, {}, false, false, Channel::kWhisper, "amy" });
	talk.push_back({ "Server", "restart in 5 minutes", true, 3.5, 0, false, {}, false, false, Channel::kAnnounce });

	// Idle: everything that came, each channel in its own color with its label.
	const auto idle = ChatHudRules::BuildTyping(talk, std::nullopt, true);
	REQUIRE(idle);
	REQUIRE(idle->lines.size() == 6);  // the idle box's six newest
	CHECK(idle->tabs.empty());
	CHECK(idle->lines[0].name == "[Party] amy:");
	CHECK(idle->lines[0].color == ChatHudRules::ChannelColor(Channel::kParty));
	CHECK(!idle->lines[0].whole);
	CHECK(idle->lines[1].name == "[Clan] bob:");
	CHECK(idle->lines[2].name == "[Trade] bob:");
	CHECK(idle->lines[3].name == "amy whispers:");
	CHECK(idle->lines[3].whole);
	CHECK(idle->lines[3].trade == 7);  // still a name to click
	CHECK(idle->lines[4].name == "To amy:");
	CHECK(idle->lines[4].trade == 0);
	CHECK(idle->lines[5].name == "Server:");
	CHECK(idle->lines[5].color == ChatHudRules::ChannelColor(Channel::kAnnounce));
	CHECK(idle->lines[5].whole);
	// Every channel but plain talk has a color, and no two the same.
	std::vector<std::uint32_t> colors;
	for (std::uint8_t c = 1; c <= ChatChannels::LAST; ++c) {
		colors.push_back(ChatHudRules::ChannelColor(ChatChannels::FromWire(c)));
		CHECK(colors.back() != 0);
		CHECK(std::ranges::count(colors, colors.back()) == 1);
	}
	CHECK(ChatHudRules::ChannelColor(Channel::kAll) == 0);

	// Open: the tabs along the top, All first; each tab shows its own lines and the server's word.
	ChatHudRules::Scene scene;
	const auto          all = ChatHudRules::BuildTyping(talk, ChatHudRules::Typing{}, true, {}, {}, {}, scene);
	CHECK((all->tabs == std::vector<std::string>{ "All", "Party", "Clan", "Trade", "Whispers" }));
	CHECK(all->tab == 0);
	CHECK(all->lines.size() == 7);
	CHECK(all->input.starts_with("Say:"));
	scene.tab = Channel::kParty;
	const auto party = ChatHudRules::BuildTyping(talk, ChatHudRules::Typing{}, true, {}, {}, {}, scene);
	CHECK(party->tab == 1);
	REQUIRE(party->lines.size() == 2);
	CHECK(party->lines[0].text == "over here");
	CHECK(party->lines[1].text == "restart in 5 minutes");
	CHECK(party->input.starts_with("Party:"));
	scene.tab = Channel::kWhisper;
	const auto whispers = ChatHudRules::BuildTyping(talk, ChatHudRules::Typing{}, true, {}, {}, {}, scene);
	CHECK(whispers->tab == 4);
	CHECK(whispers->lines.size() == 3);
	CHECK(whispers->input.starts_with("Whisper back:"));
	scene.tab = Channel::kTrade;
	CHECK(ChatHudRules::BuildTyping(talk, ChatHudRules::Typing{}, true, {}, {}, {}, scene)->input.starts_with("Trade:"));
	// An idle box minds no tab: a party line shows whatever tab was left open.
	CHECK(ChatHudRules::BuildTyping(talk, std::nullopt, true, {}, {}, {}, scene)->lines.size() == 6);

	// The tabs' targets say which tab, and take room at the top of the box.
	const std::vector<ChatHudRules::Click> tabClicks(5, ChatHudRules::Click::kTab);
	const auto                             tabs = ChatHudRules::ButtonTargets(8.0, { 25.0, 40.0, 35.0, 40.0, 70.0 }, tabClicks);
	REQUIRE(tabs.size() == 5);
	CHECK(tabs[3].click == ChatHudRules::Click::kTab);
	CHECK(tabs[3].player == 3);
	CHECK(tabs[4].top == 8.0);  // one row at the box's usual width
	const auto with = ChatHudRules::LayOut(*all, 0.0, 0.0, { 20.0 }, 20.0, 0.0, 0.0, ChatHudRules::BUTTON_HEIGHT);
	const auto without = ChatHudRules::LayOut(*all, 0.0, 0.0, { 20.0 }, 20.0, 0.0);
	CHECK(with.tabsTop == ChatHudRules::PAD_Y);
	CHECK(with.lineTops[0] == without.lineTops[0] + ChatHudRules::BUTTON_HEIGHT + ChatHudRules::RULE_GAP);
	CHECK(with.height == without.height + ChatHudRules::BUTTON_HEIGHT + ChatHudRules::RULE_GAP);
}

TEST("chat box: the bar flashes for a whisper that just came, on and off with the cursor, never for our own")
{
	using ChatChannels::Channel;
	std::vector<ChatHudRules::Entry> talk;
	talk.push_back({ "amy", "psst", false, 1.0, 7, false, {}, false, false, Channel::kWhisper });
	CHECK(ChatHudRules::BuildTyping(talk, std::nullopt, true)->flash);
	CHECK(!ChatHudRules::BuildTyping(talk, std::nullopt, false)->flash);  // the off half of the blink
	talk[0].age = ChatHudRules::WHISPER_FLASH + 0.5;
	CHECK(!ChatHudRules::BuildTyping(talk, std::nullopt, true)->flash);
	talk[0] = { "You", "hi", false, 1.0, 1, true, {}, false, false, Channel::kWhisper, "amy" };
	CHECK(!ChatHudRules::BuildTyping(talk, std::nullopt, true)->flash);
	talk[0] = { "amy", "hi", false, 1.0, 7 };
	CHECK(!ChatHudRules::BuildTyping(talk, std::nullopt, true)->flash);
}

TEST("chat box: a name shows its player's level, title, tag and marks, in gold for an admin and else in a color of its own")
{
	using ChatHudRules::Entry;
	ChatBadges::Badge badge;
	badge.level = 12;
	badge.tag = "BOS";
	badge.title = "Veteran";
	badge.party = true;
	Entry amy{ "amy", "hello", false, 1.0, 7 };
	amy.badge = badge;
	Entry admin{ "bob", "behave", false, 1.0, 8 };
	admin.badge.admin = true;
	Entry server{ "Server", "welcome", true, 1.0, 0 };
	Entry me{ "amy", "waves", false, 1.0, 7 };
	me.action = true;
	me.badge = badge;
	Entry party{ "amy", "over here", false, 1.0, 7 };
	party.channel = ChatChannels::Channel::kParty;
	party.badge = badge;
	Entry whisper{ "amy", "psst", false, 1.0, 7 };
	whisper.channel = ChatChannels::Channel::kWhisper;
	whisper.badge = badge;

	const auto panel = ChatHudRules::BuildTyping({ amy, admin, server, me, party, whisper }, ChatHudRules::Typing{}, true);
	REQUIRE(panel);
	REQUIRE(panel->lines.size() == 6);
	CHECK(panel->lines[0].name == "[P] [BOS] amy L12 (Veteran):");
	CHECK(panel->lines[0].color == ChatBadges::NameColor("amy"));
	CHECK(panel->lines[1].name == "bob:");
	CHECK(panel->lines[1].color == ChatBadges::GOLD);
	CHECK(panel->lines[2].name == "Server:");
	CHECK(panel->lines[2].color == 0);  // the box's own
	CHECK(panel->lines[3].name == "* [P] [BOS] amy L12 (Veteran)");
	CHECK(panel->lines[4].name == "[Party] [P] [BOS] amy L12 (Veteran):");
	CHECK(panel->lines[4].color == ChatHudRules::ChannelColor(ChatChannels::Channel::kParty));  // a channel's color before a player's own
	CHECK(panel->lines[5].name == "amy whispers:");  // a whisper names them bare

	// Both can be turned off: bare names, all in the box's color (an admin still gold).
	ChatHudRules::Look plain;
	plain.details = false;
	plain.nameTint = false;
	const auto bare = ChatHudRules::BuildTyping({ amy, admin }, ChatHudRules::Typing{}, true, {}, {}, plain);
	CHECK(bare->lines[0].name == "amy:");
	CHECK(bare->lines[0].color == 0);
	CHECK(bare->lines[1].color == ChatBadges::GOLD);
}

TEST("chat box: who is typing shows under the talk, by itself when there is no talk, and not while the talk is hidden")
{
	CHECK(ChatHudRules::TypingNote({}).empty());
	CHECK(ChatHudRules::TypingNote({ "amy" }) == "amy is typing...");
	CHECK(ChatHudRules::TypingNote({ "amy", "bob" }) == "amy and bob are typing...");
	CHECK(ChatHudRules::TypingNote({ "amy", "bob", "carol" }) == "Several players are typing...");
	ChatHudRules::Scene scene;
	scene.typingNow = { "amy" };
	const auto alone = ChatHudRules::BuildTyping({}, std::nullopt, false, {}, "Y", {}, scene);
	REQUIRE(alone);
	CHECK(alone->lines.empty());
	CHECK(alone->badge == "amy is typing...");
	const auto open = ChatHudRules::BuildTyping({ { "bob", "hi", false, 1.0, 8 } }, ChatHudRules::Typing{}, true, {}, "Y", {}, scene);
	REQUIRE(open);
	CHECK(open->badge == "amy is typing...");
	scene.hidden = true;
	CHECK(!ChatHudRules::BuildTyping({}, std::nullopt, false, {}, "Y", {}, scene));
	scene.hidden = false;
	scene.busy = true;
	CHECK(!ChatHudRules::BuildTyping({}, std::nullopt, false, {}, "Y", {}, scene));
}

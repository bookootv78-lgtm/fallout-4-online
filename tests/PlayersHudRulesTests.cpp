// Fallout 4 Online: the players online list in the HUD's top-left corner (src/game/PlayersHudRules.h).

#include "Test.h"

#include "game/PlayersHudRules.h"

TEST("players online: a count, then our own player first and the rest by name, each with their level")
{
	using PlayersHudRules::Player;
	const auto panel = PlayersHudRules::Build({ { "zed", 3, false }, { "Mic", 12, true }, { "amy", std::nullopt, false } });
	CHECK(panel.title == "PLAYERS ONLINE");
	CHECK(panel.count == "3");
	CHECK((panel.rows == std::vector<PlayersHudRules::Row>{ { "Mic", "Lv 12", true }, { "amy", "", false }, { "zed", "Lv 3", false } }));
	CHECK(panel.more.empty());
	const auto alone = PlayersHudRules::Build({ { "Mic", 1, true } });
	CHECK(alone.count == "1");
	CHECK((alone.rows == std::vector<PlayersHudRules::Row>{ { "Mic", "Lv 1", true } }));
	CHECK(alone != panel);  // a change is seen, so the panel is drawn again
}

TEST("players online: long names are cut and a crowd ends in +N more")
{
	using PlayersHudRules::Player;
	CHECK(PlayersHudRules::Cut(std::string(40, 'a')).size() == PlayersHudRules::NAME_LENGTH);
	CHECK(PlayersHudRules::Cut(std::string(40, 'a')).ends_with("..."));
	CHECK(PlayersHudRules::Cut(std::string(PlayersHudRules::NAME_LENGTH, 'a')) == std::string(PlayersHudRules::NAME_LENGTH, 'a'));  // a name that fits is whole
	CHECK(PlayersHudRules::Cut("") == "?");
	CHECK(PlayersHudRules::Cut("bad\nname\t") == "badname");  // a name can't break the list's lines
	CHECK(PlayersHudRules::Cut("\r\n") == "?");
	std::vector<Player> crowd;
	for (int i = 0; i < 13; ++i) {
		crowd.push_back({ std::format("p{:02}", i), 5, false });
	}
	const auto panel = PlayersHudRules::Build(crowd);
	CHECK(panel.count == "13");
	CHECK(panel.rows.size() == PlayersHudRules::MAX_ROWS);
	CHECK(panel.more == "+3 more");
}

TEST("players online: a name is counted and cut in characters, never inside one")
{
	// 24 two-byte characters: 48 bytes, but it fits and is shown whole.
	std::string cyrillic;
	for (int i = 0; i < 24; ++i) {
		cyrillic += "\xD0\x96";
	}
	CHECK(PlayersHudRules::Cut(cyrillic) == cyrillic);
	// 30 of them: 21 whole characters and the dots, every byte still UTF-8.
	std::string longer;
	for (int i = 0; i < 30; ++i) {
		longer += "\xD0\x96";
	}
	const auto cut = PlayersHudRules::Cut(longer);
	CHECK(cut.size() == 21 * 2 + 3);
	CHECK(cut.ends_with("..."));
	CHECK(Name::ValidUtf8(cut));
}

TEST("players online: the panel is as wide as its longest name and level, so nothing in it is cut")
{
	using namespace PlayersHudRules;
	const auto panel = Build({ { "Mic", 12, true }, { "A Very Long Player Name", 107, false } });
	// The HUD measured nothing: the estimate stands in, and a measured width wins when there is one.
	CHECK(FieldWidth(std::nullopt, "abcd", 10.0) > EstimateWidth("abcd", 10.0));
	CHECK(FieldWidth(0.0, "abcd", 10.0) == FieldWidth(std::nullopt, "abcd", 10.0));
	CHECK(FieldWidth(200.0, "abcd", 10.0) > 200.0);
	Widths widths{ 110.0, 12.0, 230.0, 52.0 };
	const auto size = SizeOf(panel, widths);
	CHECK(size.width >= ACCENT + PAD_X + widths.name + COLUMN_GAP + widths.level + PAD_X);
	CHECK(size.height == PAD_Y * 2.0 + HEADER_HEIGHT + RULE_GAP + 2 * ROW_HEIGHT);
	// Short names: never narrower than the smallest panel.
	CHECK(SizeOf(panel, { 110.0, 12.0, 30.0, 0.0 }).width == MIN_WIDTH);
	// "+N more" takes a line of its own.
	std::vector<Player> crowd(13, Player{ "p", 5, false });
	const auto          full = Build(crowd);
	CHECK(SizeOf(full, widths).height == PAD_Y * 2.0 + HEADER_HEIGHT + RULE_GAP + (MAX_ROWS + 1) * ROW_HEIGHT);
	CHECK(RowTop(1) - RowTop(0) == ROW_HEIGHT);
}

TEST("players online: the panel sits inside the part of the HUD that is on the screen")
{
	using namespace PlayersHudRules;
	const Size size{ 220.0, 120.0 };
	// 16:9: the whole stage is on the screen.
	auto spot = Place({ 0.0, 0.0, 1280.0, 720.0 }, size);
	CHECK(spot.x == MARGIN_X);
	CHECK(spot.y == MARGIN_Y);
	CHECK(spot.scale == 1.0);
	// 16:10 and 4:3: the stage's left edge is off the screen, and the panel moves in with the screen's edge.
	spot = Place({ 64.0, 0.0, 1216.0, 720.0 }, size);
	CHECK(spot.x == 64.0 + MARGIN_X);
	spot = Place({ 160.0, 0.0, 1120.0, 720.0 }, size);
	CHECK(spot.x == 160.0 + MARGIN_X);
	// 21:9: the screen is wider than the stage, and the panel goes out to the screen's corner.
	spot = Place({ -213.0, 0.0, 1493.0, 720.0 }, size);
	CHECK(spot.x == -213.0 + MARGIN_X);
	// A screen shown as a band (top cut): down with it.
	spot = Place({ 0.0, 40.0, 1280.0, 680.0 }, size);
	CHECK(spot.y == 40.0 + MARGIN_Y);
	// A stage that makes no sense: the plain 16:9 spot.
	spot = Place({ 0.0, 0.0, 0.0, 0.0 }, size);
	CHECK(spot.x == MARGIN_X);
	CHECK(spot.y == MARGIN_Y);
	spot = Place({ std::nan(""), 0.0, std::nan(""), 720.0 }, size);
	CHECK(spot.x == MARGIN_X);
	// A panel too wide for the screen is drawn smaller, never under half size.
	spot = Place({ 0.0, 0.0, 400.0, 720.0 }, { 688.0, 120.0 });
	CHECK(spot.scale == 0.5);
	spot = Place({ 0.0, 0.0, 1280.0, 720.0 }, { 5000.0, 120.0 });
	CHECK(spot.scale == 0.5);
}

TEST("players online: a player looking for a group is marked after their name")
{
	PlayersHudRules::Player amy{ "amy", 4, false };
	amy.lfg = true;
	const auto panel = PlayersHudRules::Build({ { "Mic", 12, true }, amy });
	REQUIRE(panel.rows.size() == 2);
	CHECK(panel.rows[0].name == "Mic");
	CHECK(panel.rows[1].name == "amy [LFG]");
}

TEST("players list: it sits beside the chat box, level with it, towards the middle of the screen")
{
	using namespace PlayersHudRules;
	const Size  size{ 200.0, 150.0 };
	const Stage stage{ 0.0, 0.0, 1280.0, 720.0 };
	// Bottom left (as it comes): right of the 400-wide box, bottoms level 132 above the screen's.
	auto spot = PlaceBeside(stage, size, {});
	CHECK(spot.x == 28.0 + 400.0 + BESIDE_GAP);
	CHECK(spot.y == 720.0 - 132.0 - 150.0);
	CHECK(spot.scale == 1.0);
	// Higher with the box in power armor.
	spot = PlaceBeside(stage, size, { false, false, 400.0, 190.0 });
	CHECK(spot.y == 720.0 - 190.0 - 150.0);
	// The box at the bottom right: the list on its left.
	spot = PlaceBeside(stage, size, { true, false, 400.0, 132.0 });
	CHECK(spot.x == 1280.0 - 28.0 - 400.0 - BESIDE_GAP - 200.0);
	// In a top corner both hang from the same line.
	spot = PlaceBeside(stage, size, { false, true, 520.0, 22.0 });
	CHECK(spot.x == 28.0 + 520.0 + BESIDE_GAP);
	CHECK(spot.y == 22.0);
	// A screen that isn't 16:9: counted from the part of the stage that is on it.
	spot = PlaceBeside({ 160.0, 0.0, 1120.0, 720.0 }, size, {});
	CHECK(spot.x == 160.0 + 28.0 + 400.0 + BESIDE_GAP);
	// No room beside the box: smaller, and never off the screen.
	spot = PlaceBeside({ 0.0, 0.0, 700.0, 720.0 }, { 600.0, 150.0 }, {});
	CHECK(spot.scale == 0.5);
	CHECK(spot.x + 600.0 * spot.scale <= 700.0);
	CHECK(spot.x >= 0.0);
	// Nonsense in: still on the stage.
	spot = PlaceBeside({ 0.0, 0.0, 0.0, 0.0 }, size, { false, false, std::nan(""), std::nan("") });
	CHECK(spot.x == 28.0 + 400.0 + BESIDE_GAP);
	CHECK(std::isfinite(spot.y));
	// The names get the room the estimate says even when the HUD measured them narrower.
	CHECK(FieldWidth(10.0, "Lux Flare", 15.0) == FieldWidth(std::nullopt, "Lux Flare", 15.0));
	CHECK(FieldWidth(500.0, "Lux Flare", 15.0) > 500.0);
}


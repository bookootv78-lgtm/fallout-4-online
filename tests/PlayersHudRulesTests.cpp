// Fallout 4 Online: the players online list in the HUD's top-left corner (src/game/PlayersHudRules.h).

#include "Test.h"

#include "game/PlayersHudRules.h"

TEST("players online: a count, then our own player first and the rest by name, each with their level")
{
	using PlayersHudRules::Player;
	const auto text = PlayersHudRules::Lines({ { "zed", 3, false }, { "Mic", 12, true }, { "amy", std::nullopt, false } });
	CHECK(text == "Players online: 3\nMic - Lvl 12\namy\nzed - Lvl 3");
	CHECK(PlayersHudRules::Lines({ { "Mic", 1, true } }) == "Players online: 1\nMic - Lvl 1");
}

TEST("players online: on a server with parties, the others have their number, a party member says so, and how to ask")
{
	using PlayersHudRules::Player;
	const std::vector<Player> players{ { "zed", 3, false, 7, false }, { "Mic", 12, true, 1, false }, { "amy", std::nullopt, false, 4, true } };
	CHECK(PlayersHudRules::Lines(players, true) ==
		  "Players online: 3\nMic - Lvl 12\n[4] amy (party)\n[7] zed - Lvl 3\nParty: type !party invite and a [number] in chat");
	// Everyone else in our party already: nobody left to ask, so no last line. Our own row never has a number.
	CHECK(PlayersHudRules::Lines({ { "Mic", 12, true, 1, true }, { "amy", 2, false, 4, true } }, true) == "Players online: 2\nMic - Lvl 12\n[4] amy - Lvl 2 (party)");
	CHECK(PlayersHudRules::Lines({ { "Mic", 12, true, 1, false } }, true) == "Players online: 1\nMic - Lvl 12");
	// A server without parties (one shared story): as before.
	CHECK(PlayersHudRules::Lines(players) == "Players online: 3\nMic - Lvl 12\namy\nzed - Lvl 3");
}

TEST("players online: long names are cut and a crowd ends in +N more")
{
	using PlayersHudRules::Player;
	CHECK(PlayersHudRules::Cut(std::string(40, 'a')).size() == PlayersHudRules::NAME_LENGTH);
	CHECK(PlayersHudRules::Cut("") == "?");
	CHECK(PlayersHudRules::Cut("bad\nname\t") == "badname");  // a name can't break the list's lines
	CHECK(PlayersHudRules::Cut("\r\n") == "?");
	std::vector<Player> crowd;
	for (int i = 0; i < 13; ++i) {
		crowd.push_back({ std::format("p{:02}", i), 5, false });
	}
	const auto text = PlayersHudRules::Lines(crowd);
	CHECK(text.starts_with("Players online: 13\n"));
	CHECK(text.ends_with("\n+3 more"));
	CHECK(std::ranges::count(text, '\n') == static_cast<long>(PlayersHudRules::MAX_ROWS) + 1);
}

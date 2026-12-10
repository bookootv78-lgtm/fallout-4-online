#pragma once

#include <algorithm>
#include <cstddef>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Text.h"

// Fallout 4 Online: the players online list in the HUD's top-left corner (PlayersHud), kept free of the game so it
// can be tested: a title with the count, then one row per player with their level, our own player first.
namespace PlayersHudRules
{
	inline constexpr std::size_t MAX_ROWS = 10;      // more than this: the rest as "+N more"
	inline constexpr std::size_t NAME_LENGTH = 24;   // longer names are cut

	struct Player
	{
		std::string                  name;
		std::optional<std::uint16_t> level;  // not known yet (no status heard from them)
		bool                         self = false;
	};

	// A name as it shows: control characters (a line break from a player's name would break the list) dropped, and cut.
	[[nodiscard]] inline std::string Cut(std::string a_name)
	{
		std::erase_if(a_name, [](unsigned char c) { return c < 0x20 || c == 0x7F; });
		if (a_name.size() > NAME_LENGTH) {
			a_name.resize(NAME_LENGTH - 3);
			a_name += "...";
		}
		return a_name.empty() ? std::string{ "?" } : a_name;
	}

	// The whole text, lines joined by \n.
	[[nodiscard]] inline std::string Lines(std::vector<Player> a_players)
	{
		std::ranges::stable_sort(a_players, [](const Player& a, const Player& b) {
			if (a.self != b.self) {
				return a.self;
			}
			return std::ranges::lexicographical_compare(a.name, b.name, [](unsigned char x, unsigned char y) { return std::tolower(x) < std::tolower(y); });
		});
		std::string out = ::Text::Format("online.players_title", { { "n", a_players.size() } });
		const auto shown = (std::min)(a_players.size(), MAX_ROWS);
		for (std::size_t i = 0; i < shown; ++i) {
			const auto& player = a_players[i];
			out += "\n";
			out += player.level ? ::Text::Format("online.players_row", { { "player", Cut(player.name) }, { "level", *player.level } }) :
			                      ::Text::Format("online.players_row_nolevel", { { "player", Cut(player.name) } });
		}
		if (a_players.size() > shown) {
			out += "\n" + ::Text::Format("online.players_more", { { "n", a_players.size() - shown } });
		}
		return out;
	}
}

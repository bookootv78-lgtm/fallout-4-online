#pragma once

#include <optional>
#include <string>
#include <string_view>

// The line the server sends a player who is invited to a party. The server writes it and the game's chat box reads
// it (to show the invite with its buttons), so both take it from here.
namespace PartyInvite
{
	inline constexpr std::string_view TAIL = " invites you to their party: type !party accept within 2 minutes.";
	inline constexpr double           SECONDS = 120.0;  // how long the server keeps an invite

	[[nodiscard]] inline std::string Line(std::string_view a_inviter)
	{
		return std::string{ a_inviter } + std::string{ TAIL };
	}

	// Who invites, from a line of the server's; none for any other line.
	[[nodiscard]] inline std::optional<std::string> InviterOf(std::string_view a_line)
	{
		if (a_line.size() <= TAIL.size() || !a_line.ends_with(TAIL)) {
			return std::nullopt;
		}
		return std::string{ a_line.substr(0, a_line.size() - TAIL.size()) };
	}
}

#pragma once

#include <cstddef>

// Fallout 4 Online: who a full server turns away. Kept free of the server so it can be tested.
//
// --max-players is the places for people. A bot player (the server keeper's own program, its identity in the bots file:
// Server::Options::botsFile) has a place of its own, one for each identity in that file, and never takes a person's: a
// server for 15 people with 5 bots holds 20. A person is turned away when the people's places are taken, however few
// bots are on; a bot only when every bot's place is (a second connection under an identity already in the session).
namespace PlayerPlaces
{
	[[nodiscard]] constexpr bool Full(bool a_joinerIsBot, std::size_t a_peopleOn, std::size_t a_botsOn, std::size_t a_peoplePlaces, std::size_t a_botPlaces)
	{
		return a_joinerIsBot ? a_botsOn >= a_botPlaces : a_peopleOn >= a_peoplePlaces;
	}
}

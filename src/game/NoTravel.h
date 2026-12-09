#pragma once

#include <string>

// Fallout 4 Online: no fast travel on a dedicated server (the public server's rule). While our game is in a session on a
// server with no host's game (Welcome::hostId 0), the map's fast travel is turned off (the console's EnableFastTravel,
// said again now and then, as a quest's script can turn it back on) and the teleport to a friend (F7) is refused. On
// leaving that session fast travel is turned back on. Main thread only.
namespace NoTravel
{
	// The welcome: a_dedicated is a server with no host's game.
	void OnWelcome(bool a_dedicated);

	// Call every frame while welcomed.
	void Frame();

	// The session ended (or we left it): fast travel back on, if we turned it off.
	void Reset();

	// Travel is refused: no fast travel, no teleport to a friend.
	[[nodiscard]] bool Active();

	[[nodiscard]] std::string Describe();
}

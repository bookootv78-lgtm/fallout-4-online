#pragma once

#include <cstdint>
#include <string_view>

// Fallout 4 Online karma, the game's side (the rules: common/KarmaBook.h). Our player's attacks on, and murders of, people
// who weren't hostile are reported to the server with who saw them: people (no animals or creatures) close by with a line
// of sight, fewer when our player sneaks. Our follower's affinity changes are reported too, and where our player is (the
// "community": the place under the Commonwealth, like Diamond City). The server's karma lines (Karma::MARK) come back
// here, never shown: how the place our player is in sees them (a notice on the way in, and Charisma down a little while
// they're there, as a temporary modifier the game never saves), and why a follower left or won't join. Only on a server
// that answered "!kr hi". Main thread only, except OnOwnHit and OnOwnKill.
namespace Karma
{
	// Every frame in a session.
	void Frame();

	// Our player hit an actor (any thread).
	void OnOwnHit(std::uint32_t a_refId);

	// Our player killed an actor (any thread).
	void OnOwnKill(std::uint32_t a_refId);

	// A server line; true if it was a karma line (eaten: never shown).
	bool OnServerLine(std::string_view a_text);

	// A follower the server just let go of, or refused, for karma: the server's own line says why, so the companion's
	// usual "fell" notice is left out. Asked once per refusal (consumes it).
	bool Explains(std::uint32_t a_refId);

	// Our player died (DeathPenalty): they start over as somebody new, so the server forgets them, and so do we.
	void OnOwnDeath();

	// A save was loaded: the temporary Charisma change is gone with the old world.
	void OnGameLoaded();

	// The session ended: the Charisma change comes off, the server forgotten.
	void Reset();
}

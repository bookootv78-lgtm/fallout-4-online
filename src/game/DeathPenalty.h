#pragma once

#include <string>

// Fallout 4 Online: dying on a dedicated server (the public server's rule; NoTravel::Active). When a down ends in a respawn
// (Downed), our player:
//   - lets every companion and Dogmeat go (Companions::LetAllGo): anyone may recruit them, us too;
//   - leaves what they carry where they fell, as drops anyone in the session may take (Drops::DropSome; what a drop never
//     gives stays with them: keys, notes, holotapes, books, bobbleheads, magazines, quest items, the Pip-Boy);
//   - loses every perk chart perk and their S.P.E.C.I.A.L. (each back to 1) but keeps their level, with the points to spend
//     again (21 for S.P.E.C.I.A.L. at the start, and one for each level after the first);
//   - is nobody's enemy any more: crimes (bounties) in every faction forgotten, crime alarms raised, loaded NPCs fighting
//     them stop;
//   - gets basic clothes and a knife (AltStart::GiveRespawnKit), then is moved to Diamond City (Downed's respawn move).
// Main thread only.
namespace DeathPenalty
{
	// Whether a respawn here takes the death rule (a dedicated server).
	[[nodiscard]] bool Active();

	// Downed: the respawn's down is over and our player stands. The rule starts; Downed waits (MoveDue) to move them.
	void Begin();

	// Every frame while welcomed.
	void Frame();

	// Downed: whether the rule is done, so the respawn's move to Diamond City may go now (true once per Begin).
	[[nodiscard]] bool MoveDue();

	// Under way: Downed holds its own move.
	[[nodiscard]] bool Busy();

	// The session ended.
	void Reset();

	[[nodiscard]] std::string Describe();
}

#pragma once

// Fallout 4 Online: our own fast start (original code, no other mod). With the launcher (bOnlineOnly, bAutoStart) the
// main menu is skipped: the newest save of this copy's own saves is loaded, or, with none, a new game starts. A new
// game skips the whole pre-war opening: the intro quest is closed the way its own last stage closes it, Out of Time is
// set to "out of the vault" (Codsworth, Sanctuary and the Minutemen go on as usual) and the player is put at a random
// low-danger spot (a joiner then goes to the host once in the session). Then, once per character: looks, name and
// S.P.E.C.I.A.L., and one of five starter packs. A short grace period (unhittable) covers the start. Loaded saves are
// never changed. Main thread only.
namespace AltStart
{
	// F4SE's messages.
	void OnNewGame();
	void OnLoaded();

	// Every frame (main thread), main menu included.
	void Frame();

	// The welcome of a session we joined: the host's player id.
	void OnWelcome(std::uint32_t a_hostId);

	// Diamond City's map marker reference (where everyone starts and where a respawn puts you), or 0 if not found.
	// Moves our player to the start: the market inside Diamond City, or the gate outside once the market could not be
	// reached. False: nowhere to move to. StartNotReached: a caller's moves there did not take; the gate from now.
	bool MoveToStart();
	void StartNotReached();
	[[nodiscard]] std::uint32_t StartMarker();

	// Whether our player stands at the start (Diamond City), and the grace period (unhittable for 30 s) begun again:
	// for a respawn (Downed).
	[[nodiscard]] bool AtStart();
	void               Protect();

	// For the autotest (dev channel `online`): the start's phase, whether its ghost (unhittable) is on, the seconds of grace
	// left, the starter pack, and what the launcher's loading screen was last told. One line of key=value words.
	[[nodiscard]] std::string Describe();

	// The start is still setting up (the menus waiting or open): the server list waits.
	[[nodiscard]] bool Busy();

	// Co-save: whether this character took its starter pack, and a grace period under way.
	[[nodiscard]] std::vector<std::uint8_t> SaveRecord();
	void LoadRecord(const std::vector<std::uint8_t>& a_bytes);
	void RevertRecord();
}

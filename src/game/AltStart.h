#pragma once

#include <cstdint>
#include <string>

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

	// Fallout 4 Online (a public server's death rule, DeathPenalty): what a player who died starts again with: basic
	// clothes and a knife, worn and in hand (the Pip-Boy they kept). Main thread.
	void GiveRespawnKit();
	// For the autotest (dev channel `online`): the start's phase, whether its ghost (unhittable) is on, the seconds of grace
	// left, the starter pack, and what the launcher's loading screen was last told. One line of key=value words.
	[[nodiscard]] std::string Describe();
	// For the autotest (dev channel `online press N`): answer the start's open message box (the starter pack) with button N,
	// as a click would. Returns whether the start was waiting for an answer.
	bool PressBox(std::uint8_t a_button);

	// The start is still setting up (the menus waiting or open): the server list waits.
	[[nodiscard]] bool Busy();

	// Fallout 4 Online: the server refused our character (common/ServerCharacters.h). Any thread: the launcher's game offers
	// a new character (back to the main menu, and a new game in place of the newest save).
	void OnCharacterRefused(const std::string& a_reason);

	// Fallout 4 Online: the starter pack the server gave our character, its own (Protocol::StarterPack). Any thread: the
	// launcher's character gets it once its start is done, if it has none yet.
	void OnStarterPack(std::uint16_t a_pack);

	// Fallout 4 Online: the pause menu's New Character (UiMainMenuEntry), after the player said yes: back to the main menu
	// and a new game in place of the newest save. Main thread.
	void StartNewCharacter();

	// Co-save: whether this character took its starter pack, a grace period under way, and whether it is the server's
	// character (made by the launcher, or played on the server): such a character isn't played without the launcher.
	[[nodiscard]] std::vector<std::uint8_t> SaveRecord();
	void LoadRecord(const std::vector<std::uint8_t>& a_bytes);
	void RevertRecord();
}

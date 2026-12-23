#pragma once

// Fallout 4 Online: who is online, always on screen. While in a session, the HUD's top-left corner shows in red
// "Players online: N" and each player's name and level, our own first (bPlayersOnline = false in the ini hides it).
// On a server with parties (each player their own story) the others' rows start with their number, the one
// "!party invite" takes, a party member's row says so, and a last line says how to ask.
// The list is made on the main thread (Frame) and written in the HUD's own update (OnHudAdvance), the one place the
// HUD is written without racing the engine.
namespace PlayersHud
{
	// Main thread, every frame.
	void Frame();

	// In the HUD's own update (Compass hooks it).
	void OnHudAdvance(RE::IMenu* a_hud);

	// Who is in our party now, us too (kPartyMembers; empty: none): their rows say so. Any thread.
	void SetParty(std::vector<std::uint32_t> a_members);
}

#pragma once

// Fallout 4 Online: who is online, always on screen. While in a session, the HUD's top-left corner shows in red
// "Players online: N" and each player's name and level, our own first (bPlayersOnline = false in the ini hides it).
// The list is made on the main thread (Frame) and written in the HUD's own update (OnHudAdvance), the one place the
// HUD is written without racing the engine.
namespace PlayersHud
{
	// Main thread, every frame.
	void Frame();

	// In the HUD's own update (Compass hooks it).
	void OnHudAdvance(RE::IMenu* a_hud);
}

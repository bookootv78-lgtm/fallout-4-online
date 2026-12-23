#pragma once

// Fallout 4 Online: the quick-chat wheel (ChatWheelRules.h). Eight ready lines in a ring in the middle of the screen.
// A right click on the open chat box shows it for the mouse; on a controller, holding both sticks in shows it, the
// right stick points and letting go says the line (iPadChatButtons). Drawn on the HUD from inside its own update
// (Compass hooks it), and only while the HUD may be written to (Hud::IsSettled).
namespace ChatWheel
{
	// Main thread, each frame: reads the controller, says a line let go on, and settles what the HUD is to show.
	void Frame();

	// Main thread. The mouse's wheel: shown or put away (the chat box opens it on a right click).
	void SetMouse(bool a_open);
	[[nodiscard]] bool MouseOpen();
	// A click while the mouse's wheel shows, as fractions of the screen: on a line it says it; any click closes the wheel.
	void Click(double a_u, double a_v);

	// Inside the HUD's own update (Compass's hook): writes it.
	void OnHudAdvance(RE::IMenu* a_hud);
}

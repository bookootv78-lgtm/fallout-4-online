#pragma once

// Fallout 4 Online: the chat box. While in a session, the HUD's bottom-left corner shows the last chat lines for a
// while after each comes, and, once the chat key is pressed, the line being typed under them. The box is made on the
// main thread (Frame) and written in the HUD's own update (OnHudAdvance), the one place the HUD is written without
// racing the engine. The keys come through the multiplayer menu, opened unseen (UiPanel::OpenChatLine). A HUD that
// won't draw the box leaves chat where it was: the menu's dialog and the HUD's own messages.
namespace ChatHud
{
	// Main thread, every frame.
	void Frame();

	// Main thread. The line being typed, or none when the box is not open for typing.
	void SetTyping(const std::optional<std::string>& a_typed);

	// In the HUD's own update (Compass hooks it).
	void OnHudAdvance(RE::IMenu* a_hud);

	// Whether chat shows in the box: the HUD has not refused to draw it. Any thread.
	[[nodiscard]] bool Working();
}

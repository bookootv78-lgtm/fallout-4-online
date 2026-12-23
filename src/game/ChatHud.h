#pragma once

#include "game/ChatHudRules.h"

// Fallout 4 Online: the chat box. While in a session, the HUD's bottom-left corner shows the last chat lines for a
// while after each comes, and, once the chat key is pressed, the line being typed under them. The box is made on the
// main thread (Frame) and written in the HUD's own update (OnHudAdvance), the one place the HUD is written without
// racing the engine. A trade request shows over the talk until it is answered, and with the box open a click on
// another player's name asks them to trade. The keys come through the multiplayer menu, opened unseen (UiPanel::OpenChatLine). A HUD that
// won't draw the box leaves chat where it was: the menu's dialog and the HUD's own messages.
namespace ChatHud
{
	// Main thread, every frame.
	void Frame();

	// Main thread. The line being typed (ChatHudRules::Typing), or none when the box is not open for typing.
	void SetTyping(const std::optional<ChatHudRules::Typing>& a_typed);

	// In the HUD's own update (Compass hooks it).
	void OnHudAdvance(RE::IMenu* a_hud);

	// Main thread. A click while the box is open, as fractions of the screen (0,0 top left to 1,1 bottom right):
	// on another player's name it asks them to trade; on a waiting trade request's buttons it accepts, declines or
	// blocks. True when the request was accepted: the trade's own page is to open.
	bool Click(double a_u, double a_v);

	// Main thread. The mouse button let go, with the box open: a box pressed where nothing is to click and let go in
	// another quarter of the screen moves to that corner (kept in the ini).
	void Release(double a_u, double a_v);
	// A right click with the box open: on a name its menu (trade, invite to party, mute, block trades), elsewhere on
	// the box the ready lines.
	void RightClick(double a_u, double a_v);

	// Main thread. A line typed in chat: true for "/chat ..." (ChatSettings), which sets how the box looks.
	// "/help": the help panel shows over the talk, for a while when the box is not open.
	void ShowHelp();
	bool Command(const std::string& a_line);

	// Main thread. Hides the talk, or shows it again (Shift + the chat key). A trade request and the line being
	// typed show all the same.
	void ToggleHidden();

	// Main thread. A chat line came: another player's gets a soft sound, one that names us another (bChatSound,
	// /chat sound off), spaced out so a busy chat is not a drum roll.
	void Heard(bool a_server, bool a_self, bool a_mention, bool a_whisper = false);
	// What the last click wants typed into the line ("/w amy " from a name's menu), once.
	[[nodiscard]] std::optional<std::string> TakePrefill();

	// Whether chat shows in the box: the HUD has not refused to draw it. Any thread.
	[[nodiscard]] bool Working();
}

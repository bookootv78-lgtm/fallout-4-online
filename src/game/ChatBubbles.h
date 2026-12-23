#pragma once

// Fallout 4 Online: speech bubbles (ChatBubbleRules.h). What another player said in chat shows over their stand-in's
// head for a few seconds. Drawn on the HUD from inside its own update, the way the chat box and the players list are
// (Compass hooks it), and only while the HUD may be written to (Hud::IsSettled). bChatBubbles, /chat bubbles off.
namespace ChatBubbles
{
	// Main thread, each frame after RemotePlayers::Update: who said what lately, and where over their heads that goes.
	void Frame();

	// Inside the HUD's own update (Compass's hook): writes them.
	void OnHudAdvance(RE::IMenu* a_hud);
}

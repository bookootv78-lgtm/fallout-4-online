#pragma once

// Fallout 4 Online 0.4.0 extras, all small and our own: chat commands (typed in the Y chat box, starting with "/"),
// player stats, a shared quest view, PvE bounties, loot rolls, a weekly challenge, host rule presets, photo mode
// (iKeyPhoto) and the host's server status file. Main thread only.
namespace Extras
{
	// A chat line starting with "/": handled here (true), never sent as chat.
	bool Command(const std::string& a_text);

	// Our player killed an NPC (WorldSync's report of it).
	void OnOwnKill();

	// The server's daily login reward (any thread): the caps are given on the main thread's next frame.
	void OnDailyReward(std::uint32_t a_caps);

	// Every frame (main thread).
	void Frame();
}

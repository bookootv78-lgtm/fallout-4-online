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

	// Every frame (main thread).
	void Frame();
}

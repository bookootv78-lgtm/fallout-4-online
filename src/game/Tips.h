#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Fallout 4 Online: tips for new players on the server (TipRules.h says which and when). A welcome box with the server's
// rules, then one short line at a time in the HUD's corner, each once per character, as things first happen or while
// nothing else is going on. Only for a character made with the fast start, only in a session on a dedicated server,
// never in a menu or while down. "/tips" shows them again, "/tips off" stops them; bTips = false in the ini turns them
// off for every character. Main thread only.
namespace Tips
{
	// The fast start gave this character its starter pack: a new character, tips on.
	void OnNewCharacter();

	// Every frame (main thread).
	void Frame();

	// "/tips" and "/tips off" (Extras' chat commands): a_arg is the word after it, lower case.
	void Command(const std::string& a_arg);

	// Co-save.
	[[nodiscard]] std::vector<std::uint8_t> SaveRecord();
	void LoadRecord(const std::vector<std::uint8_t>& a_bytes);
	void RevertRecord();
}

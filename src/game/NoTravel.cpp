#include "game/NoTravel.h"

#include "game/Hud.h"
#include "game/Story.h"
#include "game/WorldSync.h"

#include <chrono>
#include <format>

namespace NoTravel
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		// How often the rule is said to the game again: a quest's script (or a save loaded) can turn fast travel back on.
		constexpr auto AGAIN = std::chrono::seconds(10);

		bool              wanted = false;  // this session's rule
		bool              applied = false; // we turned fast travel off (and owe turning it back on)
		Clock::time_point nextApply{};
		std::uint32_t     applies = 0;
	}

	void OnWelcome(bool a_dedicated)
	{
		wanted = a_dedicated;
		nextApply = {};
		if (!wanted && applied) {
			Reset();
		}
		REX::INFO("NoTravel: {}", wanted ? "a dedicated server: no fast travel, no teleport to friends" : "a hosted game: travel as the game allows");
	}

	void Frame()
	{
		if (!wanted || !WorldSync::InWorld() || !Hud::IsSettled() || Story::InOpening()) {
			return;
		}
		const auto now = Clock::now();
		if (now < nextApply) {
			return;
		}
		nextApply = now + AGAIN;
		RE::Console::ExecuteCommand("EnableFastTravel 0");
		applied = true;
		++applies;
	}

	void Reset()
	{
		wanted = false;
		if (applied) {
			applied = false;
			RE::Console::ExecuteCommand("EnableFastTravel 1");
			REX::INFO("NoTravel: the session is over: fast travel is on again");
		}
	}

	bool Active()
	{
		return wanted;
	}

	std::string Describe()
	{
		return std::format("noTravel: on={} applied={} applies={}", wanted, applied, applies);
	}
}

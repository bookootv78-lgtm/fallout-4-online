#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>

// Fallout 4 Online: players take turns looting a body (the public server's rule, Server::Options::lootTurns). Loot stays
// shared (first come, first served, as upstream has it), but around a body each player near it picks one thing at a time:
// a second pick waits until every other player near the body has picked as many, or until WAIT has passed since the
// picker's last pick (the others had their chance). One pick is one stack (ten rounds of ammo are one pick). Pure, so
// tests/LootTurnsTests.cpp tests it on its own.
namespace LootTurns
{
	using Clock = std::chrono::steady_clock;

	// How long the others have to pick before the last picker may pick again.
	constexpr auto WAIT = std::chrono::seconds(20);
	// A body nobody has picked from for this long is forgotten (its turns start over).
	constexpr auto FORGET = std::chrono::minutes(10);
	// The game's units (about 70 a metre): players this close to the picker take turns with them.
	constexpr float REACH = 2000.0f;

	class Book
	{
	public:
		// a_player picks from a_body, with a_near the other players near them now. True: their turn (counted); false: it
		// isn't, and *a_waitFor (when given) names a player whose turn comes first.
		bool Pick(std::uint32_t a_body, std::uint32_t a_player, std::span<const std::uint32_t> a_near, Clock::time_point a_now, std::uint32_t* a_waitFor = nullptr)
		{
			auto&      body = bodies[a_body];
			const auto mine = body.picks[a_player];
			const auto last = body.lastPick.find(a_player);
			const bool waited = last == body.lastPick.end() || a_now - last->second >= WAIT;
			if (!waited) {
				for (const auto other : a_near) {
					if (other != a_player && body.picks[other] < mine) {
						if (a_waitFor) {
							*a_waitFor = other;
						}
						return false;
					}
				}
			}
			++body.picks[a_player];
			body.lastPick[a_player] = a_now;
			body.touched = a_now;
			return true;
		}

		// Bodies nobody picked from for FORGET go.
		void Prune(Clock::time_point a_now)
		{
			std::erase_if(bodies, [&](const auto& a_entry) { return a_now - a_entry.second.touched >= FORGET; });
		}

		// A body gone from the session's dead (the daily reset): its turns start over.
		void Forget(std::uint32_t a_body) { bodies.erase(a_body); }

		[[nodiscard]] std::size_t Size() const { return bodies.size(); }

	private:
		struct Body
		{
			std::unordered_map<std::uint32_t, std::uint32_t>     picks;
			std::unordered_map<std::uint32_t, Clock::time_point> lastPick;
			Clock::time_point                                    touched{};
		};
		std::unordered_map<std::uint32_t, Body> bodies;
	};
}

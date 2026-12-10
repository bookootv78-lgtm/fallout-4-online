#pragma once

#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>

// Fallout 4 Online: fair PvP on a public server (Server::Options::pvp), after Fallout 76's rules. Players fight each other only
// when both turned PvP on (!pvp on in chat). The first hits on someone who hasn't fought back do chip damage (CHIP of it);
// full damage once they hit back. Knocking down someone who never fought back makes the attacker WANTED: anyone with PvP on
// can hit them at full damage, and they can't turn PvP off, until WANTED_FOR passes or someone knocks them down. Pure, so
// tests/PvpRulesTests.cpp tests it on its own.
namespace PvpRules
{
	using Clock = std::chrono::steady_clock;

	constexpr float CHIP = 0.1f;                            // what a hit on someone who hasn't fought back does
	constexpr auto  PROVOKED_FOR = std::chrono::seconds(60);  // a hit back counts this long
	constexpr auto  DOWN_BY = std::chrono::seconds(10);       // a knock-down is the last hitter's within this
	constexpr auto  COOL_OFF = std::chrono::seconds(60);      // no turning PvP off this soon after a PvP hit
	constexpr auto  WANTED_FOR = std::chrono::minutes(30);

	enum class Toggle
	{
		kDone,
		kInFight,  // a PvP hit too lately: not off yet
		kWanted,   // wanted: not off until it ends
	};

	// What a knock-down meant (Downed).
	struct Down
	{
		std::uint32_t attacker = 0;
		bool          madeWanted = false;  // the attacker is wanted now
		bool          endedWanted = false;  // the victim was wanted: no more
	};

	class Book
	{
	public:
		[[nodiscard]] bool On(std::uint32_t a_player) const { return on.contains(a_player); }

		Toggle Set(std::uint32_t a_player, bool a_on, Clock::time_point a_now)
		{
			if (a_on) {
				on.insert(a_player);
				return Toggle::kDone;
			}
			if (Wanted(a_player, a_now)) {
				return Toggle::kWanted;
			}
			for (const auto& [pair, at] : hits) {
				if ((pair.first == a_player || pair.second == a_player) && a_now - at < COOL_OFF) {
					return Toggle::kInFight;
				}
			}
			on.erase(a_player);
			return Toggle::kDone;
		}

		[[nodiscard]] bool Wanted(std::uint32_t a_player, Clock::time_point a_now) const
		{
			const auto it = wanted.find(a_player);
			return it != wanted.end() && a_now - it->second < WANTED_FOR;
		}

		// a_attacker's hit on a_victim: what share of its damage lands (0: none).
		float Hit(std::uint32_t a_attacker, std::uint32_t a_victim, Clock::time_point a_now)
		{
			if (a_attacker == a_victim || !On(a_attacker) || !(On(a_victim) || Wanted(a_victim, a_now))) {
				return 0.0f;
			}
			hits[{ a_attacker, a_victim }] = a_now;
			return Provoked(a_victim, a_attacker, a_now) || Wanted(a_victim, a_now) ? 1.0f : CHIP;
		}

		// a_victim went down: whose doing, and what it means.
		std::optional<Down> Downed(std::uint32_t a_victim, Clock::time_point a_now)
		{
			std::optional<std::pair<std::uint32_t, Clock::time_point>> last;
			for (const auto& [pair, at] : hits) {
				if (pair.second == a_victim && a_now - at <= DOWN_BY && (!last || at > last->second)) {
					last.emplace(pair.first, at);
				}
			}
			if (!last) {
				return std::nullopt;
			}
			Down down{ last->first };
			if (Wanted(a_victim, a_now)) {
				wanted.erase(a_victim);
				down.endedWanted = true;
			} else if (!Provoked(a_victim, down.attacker, a_now)) {
				wanted[down.attacker] = a_now;
				down.madeWanted = true;
			}
			return down;
		}

		// The player left: their PvP goes (a wanted player stays wanted, by identity, only while they stay).
		void Left(std::uint32_t a_player)
		{
			on.erase(a_player);
			wanted.erase(a_player);
			std::erase_if(hits, [&](const auto& a_entry) { return a_entry.first.first == a_player || a_entry.first.second == a_player; });
		}

		void Prune(Clock::time_point a_now)
		{
			std::erase_if(hits, [&](const auto& a_entry) { return a_now - a_entry.second >= PROVOKED_FOR; });
			std::erase_if(wanted, [&](const auto& a_entry) { return a_now - a_entry.second >= WANTED_FOR; });
		}

		[[nodiscard]] std::size_t WantedCount(Clock::time_point a_now) const
		{
			std::size_t count = 0;
			for (const auto& [id, at] : wanted) {
				count += a_now - at < WANTED_FOR;
			}
			return count;
		}

	private:
		// a_by hit a_of lately: a_of may answer at full damage.
		[[nodiscard]] bool Provoked(std::uint32_t a_by, std::uint32_t a_of, Clock::time_point a_now) const
		{
			const auto it = hits.find({ a_by, a_of });
			return it != hits.end() && a_now - it->second < PROVOKED_FOR;
		}

		std::unordered_set<std::uint32_t>                                     on;
		std::map<std::pair<std::uint32_t, std::uint32_t>, Clock::time_point> hits;  // attacker, victim -> last hit
		std::unordered_map<std::uint32_t, Clock::time_point>                 wanted;
	};
}

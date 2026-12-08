#pragma once

// Fallout 4 Online: the host's sanity checks on what a joiner's game says about items (caps and item counts in trades,
// drops and container moves, and how fast it makes them). Free of the game and of the network, like TradeBook.h:
// common/Server.cpp asks it and acts on the answer, and tests/CheatGuardTests.cpp runs all of it.
//
// The server cannot see anyone's inventory, so these are not proof of cheating: they catch amounts and paces no normal
// game sends (a trade of 5 million caps, a stack of 90,000 stimpaks dropped, 400 drops in a minute). Each such report is
// refused where the server can refuse it safely (a trade offer cancels the trade, a drop stays in the sender's game) and
// counts as a strike. A container move is only struck and logged, never refused: the sender's game made it already, and a
// move the server drops without a word could lose an item or dupe one. Strikes are forgotten after STRIKE_MEMORY. At rules.strikesToKick strikes the player is kicked (rules.kick), or
// only logged. The host's own game is never checked.

#include <chrono>
#include <cstdint>
#include <deque>
#include <format>
#include <map>
#include <string>
#include <string_view>

namespace CheatGuard
{
	using Clock = std::chrono::steady_clock;

	// Caps (Fallout4.esm's Caps001), counted against maxCaps rather than maxStack.
	inline constexpr std::uint32_t CAPS = 0x0000000F;

	// A strike counts this long.
	inline constexpr auto STRIKE_MEMORY = std::chrono::minutes{ 15 };
	// A pace past its limit strikes once per this, not once per message: a burst is one strike, not fifty.
	inline constexpr auto PACE_STRIKE_GAP = std::chrono::seconds{ 20 };
	inline constexpr auto PACE_WINDOW = std::chrono::minutes{ 1 };

	struct Rules
	{
		bool          enabled = true;          // bAntiCheat
		bool          kick = true;             // bAntiCheatKick: false = log only
		std::uint32_t strikesToKick = 3;       // iAntiCheatStrikes (1-100)
		std::uint32_t maxCaps = 250'000;       // iAntiCheatMaxCaps: caps in one trade offer, drop or container move
		std::uint32_t maxStack = 25'000;       // iAntiCheatMaxStack: any other item, in one stack of one of those
		std::uint32_t tradesPerMinute = 10;    // iAntiCheatTradesPerMinute: trade requests a player sends
		std::uint32_t dropsPerMinute = 150;    // iAntiCheatDropsPerMinute: items a player drops or gifts for others
		std::uint32_t containerMovesPerMinute = 3000;  // iAntiCheatContainerMovesPerMinute: moves in and out of containers (a Take All of a full one is 1024)

		// Out-of-range settings pulled back into range (0 means "off" for the paces only).
		[[nodiscard]] Rules Clamped() const
		{
			auto r = *this;
			r.strikesToKick = r.strikesToKick < 1 ? 1 : r.strikesToKick > 100 ? 100 : r.strikesToKick;
			r.maxCaps = r.maxCaps < 1000 ? 1000 : r.maxCaps;
			r.maxStack = r.maxStack < 100 ? 100 : r.maxStack;
			return r;
		}
	};

	enum class Kind : std::uint8_t
	{
		kTradeAmount,     // a trade offer past maxCaps / maxStack
		kTradePace,       // trade requests past tradesPerMinute
		kDropAmount,      // a dropped stack past maxCaps / maxStack
		kDropPace,        // drops past dropsPerMinute
		kContainerAmount, // a container move past maxCaps / maxStack
		kContainerPace,   // container moves past containerMovesPerMinute
	};

	[[nodiscard]] constexpr std::string_view Name(Kind a_kind)
	{
		switch (a_kind) {
		case Kind::kTradeAmount:
			return "impossible trade amount";
		case Kind::kTradePace:
			return "trade request spam";
		case Kind::kDropAmount:
			return "impossible drop amount";
		case Kind::kDropPace:
			return "item drop spam";
		case Kind::kContainerAmount:
			return "impossible container move";
		case Kind::kContainerPace:
			return "container move spam";
		}
		return "unknown";
	}

	enum class Verdict : std::uint8_t
	{
		kOk,      // nothing wrong
		kRefuse,  // refuse it (where the caller can) and log; the strike is counted
		kKick,    // refuse it, and the player has had strikesToKick strikes: kick them
	};

	struct Result
	{
		Verdict     verdict = Verdict::kOk;
		std::string log;  // for the server log when not kOk ("player N: ...")
		[[nodiscard]] bool Refused() const { return verdict != Verdict::kOk; }
	};

	class Guard
	{
	public:
		Guard() = default;
		explicit Guard(const Rules& a_rules) :
			rules(a_rules.Clamped())
		{}

		[[nodiscard]] const Rules& Settings() const { return rules; }

		// One stack (base form, count; a negative count is a move out). Past the limit for its kind.
		[[nodiscard]] bool TooMany(std::uint32_t a_base, std::int64_t a_count) const
		{
			const auto n = a_count < 0 ? -a_count : a_count;
			return n > static_cast<std::int64_t>(a_base == CAPS ? rules.maxCaps : rules.maxStack);
		}

		// A trade offer: caps on their own (the trade's caps field), and its items.
		template <class Items>
		Result TradeOffer(std::uint32_t a_player, std::uint32_t a_caps, const Items& a_items, Clock::time_point a_now)
		{
			if (!rules.enabled) {
				return {};
			}
			if (a_caps > rules.maxCaps) {
				return Strike(a_player, Kind::kTradeAmount, std::format("{} caps offered", a_caps), a_now);
			}
			for (const auto& item : a_items) {
				if (TooMany(item.base, item.count)) {
					return Strike(a_player, Kind::kTradeAmount, std::format("{} of {:08X} offered", item.count, item.base), a_now);
				}
			}
			return {};
		}

		// A trade request (one asked of another player).
		Result TradeRequest(std::uint32_t a_player, Clock::time_point a_now) { return Pace(a_player, Kind::kTradePace, rules.tradesPerMinute, a_now); }

		// An item dropped or gifted for others.
		Result Drop(std::uint32_t a_player, std::uint32_t a_base, std::int64_t a_count, Clock::time_point a_now)
		{
			if (!rules.enabled) {
				return {};
			}
			if (TooMany(a_base, a_count)) {
				return Strike(a_player, Kind::kDropAmount, std::format("{} of {:08X} dropped", a_count, a_base), a_now);
			}
			return Pace(a_player, Kind::kDropPace, rules.dropsPerMinute, a_now);
		}

		// A move into (count > 0) or out of (count < 0) a shared container.
		Result ContainerMove(std::uint32_t a_player, std::uint32_t a_base, std::int64_t a_count, Clock::time_point a_now)
		{
			if (!rules.enabled) {
				return {};
			}
			if (TooMany(a_base, a_count)) {
				return Strike(a_player, Kind::kContainerAmount, std::format("{} of {:08X} moved", a_count, a_base), a_now);
			}
			return Pace(a_player, Kind::kContainerPace, rules.containerMovesPerMinute, a_now);
		}

		// The player left: their strikes and paces go (a rejoin starts clean; a kick is the host's log entry anyway).
		void Left(std::uint32_t a_player) { players.erase(a_player); }

		[[nodiscard]] std::size_t Strikes(std::uint32_t a_player, Clock::time_point a_now)
		{
			const auto it = players.find(a_player);
			if (it == players.end()) {
				return 0;
			}
			Forget(it->second, a_now);
			return it->second.strikes.size();
		}

	private:
		struct Tally
		{
			std::deque<Clock::time_point>                      strikes;
			std::map<Kind, std::deque<Clock::time_point>>      paces;
			std::map<Kind, Clock::time_point>                  paceStruck;
		};

		static void Forget(Tally& a_tally, Clock::time_point a_now)
		{
			while (!a_tally.strikes.empty() && a_now - a_tally.strikes.front() >= STRIKE_MEMORY) {
				a_tally.strikes.pop_front();
			}
		}

		Result Strike(std::uint32_t a_player, Kind a_kind, std::string_view a_what, Clock::time_point a_now)
		{
			auto& tally = players[a_player];
			Forget(tally, a_now);
			tally.strikes.push_back(a_now);
			const auto n = tally.strikes.size();
			const bool kick = rules.kick && n >= rules.strikesToKick;
			Result result;
			result.verdict = kick ? Verdict::kKick : Verdict::kRefuse;
			result.log = std::format("anti-cheat: player {}: {} ({}); strike {} of {}{}", a_player, Name(a_kind), a_what, n, rules.strikesToKick,
				kick ? ": kicked" : rules.kick ? "" : " (log only)");
			return result;
		}

		// a_limit per PACE_WINDOW; 0 = no limit. Past it: refused, and a strike at most once per PACE_STRIKE_GAP.
		Result Pace(std::uint32_t a_player, Kind a_kind, std::uint32_t a_limit, Clock::time_point a_now)
		{
			if (!rules.enabled || a_limit == 0) {
				return {};
			}
			auto& tally = players[a_player];
			auto& times = tally.paces[a_kind];
			while (!times.empty() && a_now - times.front() >= PACE_WINDOW) {
				times.pop_front();
			}
			if (times.size() < a_limit) {
				times.push_back(a_now);
				return {};
			}
			const auto struck = tally.paceStruck.find(a_kind);
			if (struck != tally.paceStruck.end() && a_now - struck->second < PACE_STRIKE_GAP) {
				Result quiet;
				quiet.verdict = Verdict::kRefuse;  // refused, no new strike, nothing more to log
				return quiet;
			}
			tally.paceStruck[a_kind] = a_now;
			return Strike(a_player, a_kind, std::format("over {} a minute", a_limit), a_now);
		}

		Rules                         rules;
		std::map<std::uint32_t, Tally> players;
	};
}

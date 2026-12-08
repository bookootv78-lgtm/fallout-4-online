// Fallout 4 Online: the host's anti-cheat checks (common/CheatGuard.h): impossible amounts and paces are refused and
// struck, and enough strikes kick.

#include "Test.h"

#include "CheatGuard.h"

#include <vector>

using namespace std::chrono_literals;

namespace
{
	constexpr std::uint32_t P = 7;
	constexpr std::uint32_t STIMPAK = 0x00023736;

	struct Item
	{
		std::uint32_t base;
		std::uint32_t count;
	};
}

TEST("anti-cheat: ordinary trades, drops and container moves pass")
{
	CheatGuard::Guard guard;
	const auto        now = CheatGuard::Clock::now();
	CHECK(!guard.TradeOffer(P, 5000, std::vector<Item>{ { STIMPAK, 20 } }, now).Refused());
	CHECK(!guard.TradeRequest(P, now).Refused());
	CHECK(!guard.Drop(P, STIMPAK, 3, now).Refused());
	CHECK(!guard.ContainerMove(P, CheatGuard::CAPS, -12000, now).Refused());
	CHECK(guard.Strikes(P, now) == 0);
}

TEST("anti-cheat: impossible amounts are refused and struck, the third strike kicks")
{
	CheatGuard::Guard guard;
	const auto        now = CheatGuard::Clock::now();
	const auto        first = guard.TradeOffer(P, 900'000, std::vector<Item>{}, now);
	CHECK(first.verdict == CheatGuard::Verdict::kRefuse);
	CHECK(!first.log.empty());
	CHECK(guard.Drop(P, STIMPAK, 30'000, now).verdict == CheatGuard::Verdict::kRefuse);
	CHECK(guard.ContainerMove(P, STIMPAK, -99'999, now).verdict == CheatGuard::Verdict::kKick);
	CHECK(guard.Strikes(P, now) == 3);
}

TEST("anti-cheat: caps have their own limit, other items theirs")
{
	CheatGuard::Guard guard;
	CHECK(!guard.TooMany(CheatGuard::CAPS, 100'000));
	CHECK(guard.TooMany(STIMPAK, 100'000));
	CHECK(guard.TooMany(CheatGuard::CAPS, -300'000));
}

TEST("anti-cheat: strikes are forgotten after a while")
{
	CheatGuard::Guard guard;
	const auto        now = CheatGuard::Clock::now();
	guard.Drop(P, STIMPAK, 30'000, now);
	guard.Drop(P, STIMPAK, 30'000, now);
	CHECK(guard.Drop(P, STIMPAK, 30'000, now + CheatGuard::STRIKE_MEMORY + 1s).verdict == CheatGuard::Verdict::kRefuse);
	CHECK(guard.Strikes(P, now + CheatGuard::STRIKE_MEMORY + 1s) == 1);
}

TEST("anti-cheat: a burst past a pace is refused but struck once, not per message")
{
	CheatGuard::Rules rules;
	rules.tradesPerMinute = 2;
	CheatGuard::Guard guard(rules);
	const auto        now = CheatGuard::Clock::now();
	CHECK(!guard.TradeRequest(P, now).Refused());
	CHECK(!guard.TradeRequest(P, now).Refused());
	for (int i = 0; i < 20; ++i) {
		CHECK(guard.TradeRequest(P, now + 1s).Refused());
	}
	CHECK(guard.Strikes(P, now + 1s) == 1);
	CHECK(!guard.TradeRequest(P, now + 61s).Refused());  // the window moved on
}

TEST("anti-cheat: log only never kicks, and off checks nothing")
{
	CheatGuard::Rules rules;
	rules.kick = false;
	CheatGuard::Guard logOnly(rules);
	const auto        now = CheatGuard::Clock::now();
	for (int i = 0; i < 5; ++i) {
		CHECK(logOnly.Drop(P, STIMPAK, 30'000, now).verdict == CheatGuard::Verdict::kRefuse);
	}
	rules.enabled = false;
	CheatGuard::Guard off(rules);
	CHECK(!off.Drop(P, STIMPAK, 30'000, now).Refused());
	CHECK(!off.TradeOffer(P, 999'999, std::vector<Item>{}, now).Refused());
}

TEST("anti-cheat: a player who left starts clean")
{
	CheatGuard::Guard guard;
	const auto        now = CheatGuard::Clock::now();
	guard.Drop(P, STIMPAK, 30'000, now);
	guard.Left(P);
	CHECK(guard.Strikes(P, now) == 0);
}

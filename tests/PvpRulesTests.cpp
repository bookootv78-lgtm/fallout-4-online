// Fallout 4 Online: fair PvP on a public server (common/PvpRules.h, Server::Options::pvp): on its own, and through a real
// server, where a player's hit on another lands only when both turned PvP on, as chip damage until the victim fights back.

#include "ServerFixture.h"

#include "PvpRules.h"

using namespace TestServer;
using namespace std::chrono_literals;

namespace
{
	const auto T0 = PvpRules::Clock::time_point{} + 1h;

	auto Chat(std::string_view a_text) { return Protocol::Encode(Protocol::ChatLine{ 0, std::string{ a_text } }, MT::kOnlineChat); }

	auto Hit(std::uint32_t a_victim, float a_damage)
	{
		return Protocol::Encode(Protocol::PlayerHit{ a_victim, a_damage, true, 0 }, MT::kPlayerHit);
	}

	std::vector<float> Damage(Fixture& a_f, PeerId a_peer)
	{
		std::vector<float> out;
		for (const auto& packet : Received(a_f, a_peer)) {
			if (!packet.empty() && packet[0] == Type(MT::kPlayerDamaged)) {
				if (const auto hit = Protocol::DecodePlayerHit(packet)) {
					out.push_back(hit->damage);
				}
			}
		}
		return out;
	}

	std::vector<std::uint8_t> Standing()
	{
		Protocol::PlayerState state;
		state.sequence = 1;
		state.worldspace = 0x0000003C;
		return Protocol::Encode(state);
	}
}

TEST("pvp rules: only players who both turned PvP on can hurt each other, chip damage until a hit back")
{
	PvpRules::Book book;
	CHECK(book.Hit(1, 2, T0) == 0.0f);  // nobody opted in
	book.Set(1, true, T0);
	CHECK(book.Hit(1, 2, T0) == 0.0f);  // Bob didn't
	book.Set(2, true, T0);
	CHECK(book.Hit(1, 1, T0) == 0.0f);  // yourself: never
	CHECK(book.Hit(1, 2, T0) == PvpRules::CHIP);
	CHECK(book.Hit(2, 1, T0 + 1s) == 1.0f);  // Bob answers in full...
	CHECK(book.Hit(1, 2, T0 + 2s) == 1.0f);  // ...and now it's a fair fight both ways
	CHECK(book.Hit(1, 2, T0 + 2s + PvpRules::PROVOKED_FOR) == PvpRules::CHIP);  // a minute without Bob hitting back: chip again
}

TEST("pvp rules: downing someone who never fought back makes you wanted; anyone with PvP on hits you in full")
{
	PvpRules::Book book;
	for (const std::uint32_t id : { 1u, 2u, 3u }) {
		book.Set(id, true, T0);
	}
	book.Hit(1, 2, T0);
	const auto down = book.Downed(2, T0 + 5s);
	REQUIRE(down.has_value());
	CHECK(down->attacker == 1u);
	CHECK(down->madeWanted);
	CHECK(book.Wanted(1, T0 + 5s));
	CHECK(book.WantedCount(T0 + 5s) == 1u);
	// Wanted: no turning PvP off, and Carol hits at full damage.
	CHECK(book.Set(1, false, T0 + 6s) == PvpRules::Toggle::kWanted);
	CHECK(book.Hit(3, 1, T0 + 7s) == 1.0f);
	// Carol brings Alice down: wanted no more.
	const auto bounty = book.Downed(1, T0 + 8s);
	REQUIRE(bounty.has_value());
	CHECK(bounty->attacker == 3u);
	CHECK(bounty->endedWanted);
	CHECK(!book.Wanted(1, T0 + 8s));
	// A fall long after any PvP hit was nobody's doing.
	CHECK(!book.Downed(3, T0 + 1h).has_value());
}

TEST("pvp rules: a fair fight's knock-down makes nobody wanted; no turning PvP off mid-fight; wanted wears off")
{
	PvpRules::Book book;
	book.Set(1, true, T0);
	book.Set(2, true, T0);
	book.Hit(2, 1, T0);
	book.Hit(1, 2, T0 + 1s);
	const auto down = book.Downed(2, T0 + 2s);
	REQUIRE(down.has_value());
	CHECK(!down->madeWanted);
	CHECK(book.Set(1, false, T0 + 3s) == PvpRules::Toggle::kInFight);
	CHECK(book.Set(1, false, T0 + 3s + PvpRules::COOL_OFF) == PvpRules::Toggle::kDone);
	CHECK(!book.On(1));

	book.Set(1, true, T0 + 2min);
	book.Hit(1, 2, T0 + 2min);
	CHECK(book.Downed(2, T0 + 2min + 1s)->madeWanted);
	CHECK(book.Wanted(1, T0 + 2min + PvpRules::WANTED_FOR));
	CHECK(!book.Wanted(1, T0 + 2min + 1s + PvpRules::WANTED_FOR));
	book.Left(2);
	CHECK(!book.On(2));
}

TEST("pvp server: hits between players land only with both opted in, chipped until the victim fights back")
{
	Server::Options options;
	options.pvp = true;
	Fixture    f{ options };
	const auto alice = JoinAs(f, 1, "Alice");
	const auto bob = JoinAs(f, 2, "Bob");
	f.fake->Deliver(1, Standing());
	f.fake->Deliver(2, Standing());
	Sync(f, 1), Sync(f, 2);
	Clear(f, { 1, 2 });

	f.fake->Deliver(1, Hit(bob, 50.0f));
	Sync(f, 1), Sync(f, 2);
	CHECK(Damage(f, 2).empty());  // nobody turned PvP on

	f.fake->Deliver(1, Chat("!pvp on"));
	f.fake->Deliver(2, Chat("!pvp on"));
	f.fake->Deliver(1, Hit(bob, 50.0f));
	Sync(f, 1), Sync(f, 2);
	const auto chip = Damage(f, 2);
	REQUIRE(chip.size() == 1);
	CHECK(chip[0] == 50.0f * PvpRules::CHIP);

	Clear(f, { 1, 2 });
	f.fake->Deliver(2, Hit(alice, 40.0f));
	Sync(f, 1), Sync(f, 2);
	const auto back = Damage(f, 1);
	REQUIRE(back.size() == 1);
	CHECK(back[0] == 40.0f);
}

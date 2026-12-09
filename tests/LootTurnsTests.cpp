// Fallout 4 Online: players near a body take turns looting it (common/LootTurns.h, Server::Options::lootTurns): on its own,
// and with two games' loot code against a real server, where a take that isn't the taker's turn is refused and put back.

#include "Test.h"

#include "LootTurns.h"
#include "game/LootScope.h"

#include "LootGame.h"

using namespace std::chrono_literals;
using namespace LootScope;

namespace
{
	const auto T0 = LootTurns::Clock::time_point{} + 1h;
	constexpr std::uint32_t BODY = 0x0001F001;
}

TEST("loot turns: each player near a body picks one thing in turn; alone, or after the wait, picks go on")
{
	LootTurns::Book book;
	const std::array<std::uint32_t, 1> bob{ 2 };
	const std::array<std::uint32_t, 1> alice{ 1 };
	std::uint32_t                      waitFor = 0;
	CHECK(book.Pick(BODY, 1, bob, T0));                   // Alice's first
	CHECK(!book.Pick(BODY, 1, bob, T0 + 1s, &waitFor));  // her second waits for Bob
	CHECK(waitFor == 2);
	CHECK(book.Pick(BODY, 2, alice, T0 + 2s));            // Bob's first
	CHECK(book.Pick(BODY, 1, bob, T0 + 3s));              // Alice's second
	CHECK(!book.Pick(BODY, 1, bob, T0 + 4s));             // and her third waits again...
	CHECK(book.Pick(BODY, 1, bob, T0 + 3s + LootTurns::WAIT));  // ...until Bob had his chance
	// Alone at a body: no turns.
	CHECK(book.Pick(0x2, 1, {}, T0));
	CHECK(book.Pick(0x2, 1, {}, T0 + 1s));
	// Another body is another round.
	CHECK(book.Pick(0x3, 1, bob, T0 + 5s));
	book.Prune(T0 + 3s + LootTurns::WAIT + LootTurns::FORGET);
	CHECK(book.Size() == 0);
}

namespace
{
	using LootTest::Game;
	using TestServer::Fixture;

	constexpr std::uint32_t AMMO = 0x0004A003;
	constexpr std::uint32_t STEEL = 0x0004A004;
	constexpr std::uint32_t CAPS = 0x0000000F;
	constexpr std::uint32_t STIM = 0x0004A007;

	void Describe(Game& a_game)
	{
		a_game.items[AMMO] = { .kind = Item::kAmmo };
		a_game.items[STEEL] = { .kind = Item::kComponent };
		a_game.items[CAPS] = { .kind = Item::kMisc };
		a_game.items[STIM] = { .kind = Item::kAid };
		a_game.holderFacts[BODY] = { .kind = Holder::kActor, .alive = true };
	}
}

TEST("loot turns: a second take from a body before a friend near it had a turn is refused and put back in the body")
{
	Server::Options options;
	options.lootTurns = true;
	Fixture f{ options };
	Game    alice{ 1, 0xA11CE }, bob{ 2, 0xB0B };
	for (auto* game : { &alice, &bob }) {
		Describe(*game);
		game->Join(f, "P");
		game->holders[BODY] = { { AMMO, 20 }, { STEEL, 3 }, { CAPS, 15 }, { STIM, 1 } };
		TestServer::StandAt(f, game->peer, 0, 0x3C, 1000.0f, 1000.0f, 0.0f);  // side by side
	}
	alice.Kill(f, BODY);
	alice.Receive(f);
	bob.Receive(f);
	REQUIRE(bob.dead.contains(BODY));

	alice.Take(f, BODY, AMMO, 20);  // her turn
	alice.Receive(f);
	alice.Take(f, BODY, STEEL, 3);  // not yet: Bob hasn't picked
	alice.Receive(f);
	alice.Receive(f);
	CHECK(alice.turnRefusals == 1);
	CHECK(alice.carried[AMMO] == 20);
	CHECK(alice.carried[STEEL] == 0);  // put back...
	CHECK(alice.In(BODY, STEEL) == 3);  // ...in the body
	bob.Receive(f);
	CHECK(bob.In(BODY, AMMO) == 0);   // her first pick is gone for Bob too
	CHECK(bob.In(BODY, STEEL) == 3);  // the refused one never left

	bob.Take(f, BODY, STIM, 1);  // Bob's turn
	bob.Receive(f);
	CHECK(bob.turnRefusals == 0);
	alice.Take(f, BODY, STEEL, 3);  // Alice's again
	alice.Receive(f);
	alice.Receive(f);
	CHECK(alice.turnRefusals == 1);
	CHECK(alice.carried[STEEL] == 3);
	bob.Receive(f);
	CHECK(bob.In(BODY, STEEL) == 0);
	CHECK(bob.In(BODY, STIM) == 0);
}

TEST("loot turns: a player far from the body doesn't hold up the one looting it")
{
	Server::Options options;
	options.lootTurns = true;
	Fixture f{ options };
	Game    alice{ 1, 0xA11CE }, bob{ 2, 0xB0B };
	for (auto* game : { &alice, &bob }) {
		Describe(*game);
		game->Join(f, "P");
		game->holders[BODY] = { { AMMO, 20 }, { STEEL, 3 } };
	}
	TestServer::StandAt(f, alice.peer, 0, 0x3C, 1000.0f, 1000.0f, 0.0f);
	TestServer::StandAt(f, bob.peer, 0, 0x3C, 90000.0f, 90000.0f, 0.0f);  // across the map
	alice.Kill(f, BODY);
	alice.Receive(f);
	alice.Take(f, BODY, AMMO, 20);
	alice.Receive(f);
	alice.Take(f, BODY, STEEL, 3);
	alice.Receive(f);
	alice.Receive(f);
	CHECK(alice.turnRefusals == 0);
	CHECK(alice.carried[STEEL] == 3);
}

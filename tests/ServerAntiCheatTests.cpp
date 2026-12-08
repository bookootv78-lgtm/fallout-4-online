// Fallout 4 Online: the host's anti-cheat checks (common/CheatGuard.h) through the real server: an impossible drop stays
// in its dropper's game, an impossible trade offer ends the trade, enough strikes kick, and the host's own game is never
// checked.

#include "ServerFixture.h"

using namespace TestServer;

namespace
{
	constexpr std::uint64_t HOST = 0x1111;
	constexpr PeerId        HOST_PEER = 1;
	constexpr std::uint32_t STIMPAK = 0x00023736;

	Server::Options Hosted()
	{
		Server::Options options;
		options.hostIdentity = HOST;
		return options;
	}

	std::uint32_t JoinHost(Fixture& a_f)
	{
		a_f.fake->SetLocal(HOST_PEER);
		const auto welcome = a_f.Join(HOST_PEER, Fixture::MakeHello("Host", HOST));
		REQUIRE(welcome);
		return welcome->playerId;
	}

	Protocol::DroppedItem Stimpaks(std::int32_t a_count)
	{
		Protocol::DroppedItem item;
		static std::uint64_t  nonce = 0;
		item.nonce = ++nonce;
		item.base = STIMPAK;
		item.count = a_count;
		item.worldspace = 0x0000003C;
		item.x = 1000.0f;
		item.y = 2000.0f;
		item.z = 100.0f;
		return item;
	}

	// a_peer drops a_item where they stand: the kDropPlaced they are answered with.
	Protocol::DroppedItem DropAs(Fixture& a_f, PeerId a_peer, const Protocol::DroppedItem& a_item)
	{
		StandAt(a_f, a_peer, a_item.cell, a_item.worldspace, a_item.x, a_item.y + 64.0f, a_item.z);
		a_f.fake->Deliver(a_peer, Protocol::Encode(a_item, MT::kReportDrop));
		const auto placed = Decoded(Received(a_f, a_peer), MT::kDropPlaced, [](auto a_data) { return Protocol::DecodeDroppedItem(a_data); });
		REQUIRE(placed.size() == 1);
		return placed[0];
	}

	std::vector<Protocol::TradeMsg> Trades(const std::vector<std::vector<std::uint8_t>>& a_packets)
	{
		return Decoded(a_packets, MT::kTradeUpdate, [](auto a_data) { return Protocol::DecodeTradeMsg(a_data); });
	}
}

TEST("server anti-cheat: an ordinary drop is kept, an impossible stack stays in its dropper's game")
{
	Fixture f{ Hosted() };
	JoinHost(f);
	JoinAs(f, 2, "Bob");
	Clear(f, { 2 });
	CHECK(DropAs(f, 2, Stimpaks(5)).dropId != 0);
	CHECK(DropAs(f, 2, Stimpaks(30'000)).dropId == 0);  // refused: their game keeps it
	CHECK(f.LoggedSoon("anti-cheat: player"));
	CHECK(f.LoggedSoon("impossible drop amount"));
}

TEST("server anti-cheat: the third strike kicks the player")
{
	Fixture f{ Hosted() };
	JoinHost(f);
	JoinAs(f, 2, "Bob");
	Clear(f, { 2 });
	for (int i = 0; i < 3; ++i) {
		CHECK(DropAs(f, 2, Stimpaks(30'000)).dropId == 0);
	}
	const auto packet = f.fake->WaitFor(2, Type(MT::kRemoved));
	REQUIRE(packet);
	const auto removed = Protocol::DecodeRemoved(*packet);
	REQUIRE(removed);
	CHECK(removed->reason == Protocol::RemovedReason::kKicked);
	CHECK(f.LoggedSoon("anti-cheat kicked player"));
}

TEST("server anti-cheat: log only (bAntiCheatKick = false) strikes but never kicks")
{
	auto options = Hosted();
	options.antiCheat.kick = false;
	Fixture f{ options };
	JoinHost(f);
	JoinAs(f, 2, "Bob");
	Clear(f, { 2 });
	for (int i = 0; i < 5; ++i) {
		CHECK(DropAs(f, 2, Stimpaks(30'000)).dropId == 0);
	}
	CHECK(Count(During(f, 2, std::chrono::milliseconds(200)), MT::kRemoved) == 0);
	CHECK(f.LoggedSoon("(log only)"));
}

TEST("server anti-cheat: off (bAntiCheat = false) lets a big stack through")
{
	auto options = Hosted();
	options.antiCheat.enabled = false;
	Fixture f{ options };
	JoinHost(f);
	JoinAs(f, 2, "Bob");
	Clear(f, { 2 });
	CHECK(DropAs(f, 2, Stimpaks(30'000)).dropId != 0);
}

TEST("server anti-cheat: the host's own game is never checked")
{
	Fixture f{ Hosted() };
	JoinHost(f);
	Clear(f, { HOST_PEER });
	for (int i = 0; i < 4; ++i) {
		CHECK(DropAs(f, HOST_PEER, Stimpaks(30'000)).dropId != 0);
	}
	CHECK(!f.Logged("anti-cheat"));
}

TEST("server anti-cheat: a trade offer of more caps than the limit ends the trade for both")
{
	Fixture    f{ Hosted() };
	const auto host = JoinHost(f);
	JoinAs(f, 2, "Bob");
	Clear(f, { HOST_PEER, 2 });

	Protocol::TradeMsg ask;
	ask.op = Protocol::TradeOp::kRequest;
	ask.otherId = host;
	f.fake->Deliver(2, Protocol::Encode(ask, MT::kTrade));
	const auto asked = Trades(Received(f, HOST_PEER));
	REQUIRE(asked.size() == 1);
	REQUIRE(asked[0].op == Protocol::TradeOp::kAsked);
	Protocol::TradeMsg accept;
	accept.op = Protocol::TradeOp::kAccept;
	accept.tradeId = asked[0].tradeId;
	f.fake->Deliver(HOST_PEER, Protocol::Encode(accept, MT::kTrade));
	Clear(f, { HOST_PEER, 2 });

	Protocol::TradeMsg offer;
	offer.op = Protocol::TradeOp::kOffer;
	offer.tradeId = asked[0].tradeId;
	offer.caps = 900'000;
	f.fake->Deliver(2, Protocol::Encode(offer, MT::kTrade));
	for (const PeerId peer : { HOST_PEER, PeerId{ 2 } }) {
		const auto got = Trades(Received(f, peer));
		REQUIRE(got.size() == 1);
		CHECK(got[0].op == Protocol::TradeOp::kCancelled);
	}
	CHECK(f.LoggedSoon("impossible trade amount"));
}

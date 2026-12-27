// Fallout 4 Online: parties on an own-story server (common/PartyBook.h, the server's !party command and
// kReportPartyStage): on their own, on the wire, and through a real server, where a party member's story quest stage
// goes to the others in their party and nobody else.

#include "ServerFixture.h"

#include "PartyBook.h"

using namespace TestServer;
using namespace std::chrono_literals;

namespace
{
	const auto T0 = PartyBook::Clock::time_point{} + 1h;

	auto Chat(std::string_view a_text) { return Protocol::Encode(Protocol::ChatLine{ 0, std::string{ a_text } }, MT::kOnlineChat); }

	std::vector<Protocol::QuestStage> PartyStages(Fixture& a_f, PeerId a_peer)
	{
		return Decoded(Received(a_f, a_peer), MT::kPartyStage, [](auto a_data) { return Protocol::DecodeQuestStage(a_data); });
	}
}

TEST("party book: an invite taken within its time makes a party; a party of one is none")
{
	PartyBook::Book book;
	CHECK(book.Invite(1, 1, T0) == PartyBook::Answer::kSelf);
	CHECK(book.Accept(2, T0) == PartyBook::Answer::kNoInvite);
	CHECK(book.Invite(1, 2, T0) == PartyBook::Answer::kDone);
	CHECK(book.InviterOf(2) == std::optional<std::uint32_t>{ 1 });
	CHECK(book.Accept(2, T0 + 10s) == PartyBook::Answer::kDone);
	CHECK(book.Together(1, 2));
	CHECK((book.MembersOf(2) == std::vector<std::uint32_t>{ 1, 2 }));
	CHECK(book.Invite(1, 2, T0) == PartyBook::Answer::kAlreadyIn);

	CHECK(book.Invite(1, 3, T0) == PartyBook::Answer::kDone);
	CHECK(book.Accept(3, T0 + PartyBook::INVITE_FOR + 1s) == PartyBook::Answer::kNoInvite);  // too late
	CHECK(!book.Together(1, 3));

	CHECK((book.Leave(1) == std::vector<std::uint32_t>{ 2 }));
	CHECK(book.Count() == 0);
	CHECK(!book.Together(1, 2));
	CHECK(book.MembersOf(2).empty());
}

TEST("party book: at most MAX_MEMBERS, and one in another party can't be invited")
{
	PartyBook::Book book;
	for (std::uint32_t id = 2; id <= PartyBook::MAX_MEMBERS; ++id) {
		CHECK(book.Invite(1, id, T0) == PartyBook::Answer::kDone);
		CHECK(book.Accept(id, T0) == PartyBook::Answer::kDone);
	}
	CHECK(book.MembersOf(1).size() == PartyBook::MAX_MEMBERS);
	CHECK(book.Invite(1, 99, T0) == PartyBook::Answer::kTheirFull);
	CHECK(book.Invite(50, 51, T0) == PartyBook::Answer::kDone);
	CHECK(book.Accept(51, T0) == PartyBook::Answer::kDone);
	CHECK(book.Invite(1, 51, T0) == PartyBook::Answer::kInAnother);
	CHECK(book.Count() == 2);
}

TEST("party members: go through the wire and back; an empty list is no party")
{
	const Protocol::PartyMembers some{ { 1, 2, 7 } };
	CHECK(Protocol::DecodePartyMembers(Protocol::Encode(some)) == std::optional{ some });
	CHECK(Protocol::DecodePartyMembers(Protocol::Encode(Protocol::PartyMembers{})) == std::optional{ Protocol::PartyMembers{} });
	CHECK(!Protocol::DecodePartyMembers(Protocol::Writer{ MT::kPartyMembers }.Data()));
}

TEST("party server: a member's story quest stage goes to their party alone, and isn't kept for the session")
{
	Server::Options options;  // own story (sharedStory off)
	Fixture    f{ options };
	const auto alice = JoinAs(f, 1, "Alice");
	const auto bob = JoinAs(f, 2, "Bob");
	JoinAs(f, 3, "Carol");
	Clear(f, { 1, 2, 3 });

	const auto stage = Protocol::Encode(Protocol::QuestStage{ 0x0001ED86, 10 }, MT::kReportPartyStage);
	f.fake->Deliver(1, stage);
	CHECK(PartyStages(f, 2).empty());  // no party yet

	f.fake->Deliver(1, Chat(std::format("!party invite {}", bob)));
	f.fake->Deliver(2, Chat("!party accept"));
	Sync(f, 1), Sync(f, 2);
	const auto told = Decoded(Received(f, 2), MT::kPartyMembers, [](auto a_data) { return Protocol::DecodePartyMembers(a_data); });
	REQUIRE(!told.empty());
	CHECK(told.back().playerIds.size() == 2);
	Clear(f, { 1, 2, 3 });

	f.fake->Deliver(1, Protocol::Encode(Protocol::QuestStage{ 0x0001ED86, 20 }, MT::kReportPartyStage));
	const auto bobs = PartyStages(f, 2);
	REQUIRE(bobs.size() == 1);
	CHECK(bobs[0].stage == 20);
	CHECK(bobs[0].playerId == alice);
	CHECK(PartyStages(f, 3).empty());  // Carol isn't in the party
	CHECK(PartyStages(f, 1).empty());  // not echoed

	// Bob leaves: Alice is told she has no party, and her stages go nowhere.
	f.fake->Deliver(2, Chat("!party leave"));
	Sync(f, 2);
	const auto left = Decoded(Received(f, 1), MT::kPartyMembers, [](auto a_data) { return Protocol::DecodePartyMembers(a_data); });
	REQUIRE(!left.empty());
	CHECK(left.back().playerIds.empty());
	Clear(f, { 1, 2, 3 });
	f.fake->Deliver(1, Protocol::Encode(Protocol::QuestStage{ 0x0001ED86, 30 }, MT::kReportPartyStage));
	CHECK(PartyStages(f, 2).empty());
}

TEST("party server: a shared-story server has no parties, and drops party stages")
{
	Server::Options options;
	options.sharedStory = true;
	Fixture f{ options };
	JoinAs(f, 1, "Alice");
	JoinAs(f, 2, "Bob");
	Clear(f, { 1, 2 });
	f.fake->Deliver(1, Protocol::Encode(Protocol::QuestStage{ 0x0001ED86, 20 }, MT::kReportPartyStage));
	CHECK(PartyStages(f, 2).empty());
}

namespace
{
	std::vector<std::uint8_t> Talking(std::uint32_t a_npc)
	{
		Protocol::PlayerStatus status;
		status.level = 5;
		status.talkingTo = a_npc;
		return Protocol::Encode(status, MT::kReportStatus);
	}

	std::vector<std::uint8_t> AskTrade(std::uint32_t a_other)
	{
		Protocol::TradeMsg msg;
		msg.op = Protocol::TradeOp::kRequest;
		msg.otherId = a_other;
		return Protocol::Encode(msg, MT::kOnlineTrade);
	}

	std::vector<std::uint8_t> StandingStatus()
	{
		Protocol::PlayerState state;
		state.sequence = 1;
		state.worldspace = 0x0000003C;
		return Protocol::Encode(state);
	}
}

TEST("party server: a player in a conversation can't be asked to trade but by their party, and no player's hit lands on them")
{
	constexpr std::uint32_t PRESTON = 0x0001A4D7;
	Server::Options options;
	options.pvp = true;
	Fixture    f{ options };
	const auto alice = JoinAs(f, 1, "Alice");
	const auto bob = JoinAs(f, 2, "Bob");
	JoinAs(f, 3, "Carol");
	for (const PeerId peer : { 1, 2, 3 }) {
		f.fake->Deliver(peer, StandingStatus());
	}
	f.fake->Deliver(1, Chat(std::format("!party invite {}", bob)));
	f.fake->Deliver(2, Chat("!party accept"));
	f.fake->Deliver(1, Chat("!pvp on"));
	f.fake->Deliver(3, Chat("!pvp on"));
	f.fake->Deliver(1, Talking(PRESTON));
	Sync(f, 1), Sync(f, 2), Sync(f, 3);
	Clear(f, { 1, 2, 3 });

	f.fake->Deliver(3, AskTrade(alice));  // Carol isn't in Alice's party
	Sync(f, 3);
	CHECK(Count(Received(f, 1), MT::kTradeUpdate) == 0);
	const auto carols = Decoded(Received(f, 3), MT::kChatRelay, [](auto a_data) { return Protocol::DecodeChatLine(a_data); });
	REQUIRE(!carols.empty());
	CHECK(carols.back().text.find("conversation") != std::string::npos);

	f.fake->Deliver(2, AskTrade(alice));  // Bob is
	Sync(f, 2);
	CHECK(Count(Received(f, 1), MT::kTradeUpdate) == 1);

	f.fake->Deliver(3, Protocol::Encode(Protocol::PlayerHit{ alice, 50.0f, true, 0 }, MT::kPlayerHit));
	Sync(f, 3);
	CHECK(Count(Received(f, 1), MT::kPlayerDamaged) == 0);

	// The conversation over, Carol's hit lands (chip damage: Alice never hit her).
	f.fake->Deliver(1, Talking(0));
	Sync(f, 1);
	f.fake->Deliver(3, Protocol::Encode(Protocol::PlayerHit{ alice, 50.0f, true, 0 }, MT::kPlayerHit));
	Sync(f, 3);
	CHECK(Count(Received(f, 1), MT::kPlayerDamaged) == 1);
}

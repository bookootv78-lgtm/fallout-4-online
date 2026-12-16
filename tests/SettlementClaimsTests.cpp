// Fallout 4 Online: settlement claims (common/SettlementClaims.h), the book on its own and in a running server.

#include "ServerFixture.h"

#include "SettlementClaims.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace TestServer;

namespace
{
	constexpr std::uint32_t WALL = 0x0001F2A1;
	constexpr std::uint32_t SANCTUARY = 0x000250FE;
	constexpr std::uint32_t RED_ROCKET = 0x00054BAE;

	std::vector<std::uint8_t> Build(std::uint32_t a_ref, std::uint32_t a_bench, float a_x, std::uint8_t a_op = Protocol::WorkshopOp::kPlaced)
	{
		Protocol::WorkshopItem item;
		item.refId = a_ref;
		item.base = WALL;
		item.workshop = a_bench;
		item.position[0] = a_x;
		item.position[1] = 1000.0f;
		item.op = a_op;
		return Protocol::Encode(item, MT::kReportWorkshopItem);
	}

	auto Chat(std::string_view a_text) { return Protocol::Encode(Protocol::ChatLine{ 0, std::string{ a_text } }, MT::kChat); }

	std::vector<std::string> ServerLines(const std::vector<std::vector<std::uint8_t>>& a_packets)
	{
		std::vector<std::string> out;
		for (const auto& line : Decoded(a_packets, MT::kChatRelay, [](auto a_data) { return Protocol::DecodeChatLine(a_data); })) {
			if (line.playerId == 0) {
				out.push_back(line.text);
			}
		}
		return out;
	}

	bool Says(const std::vector<std::string>& a_lines, std::string_view a_part)
	{
		return std::ranges::any_of(a_lines, [&](const std::string& a_line) { return a_line.find(a_part) != std::string::npos; });
	}

	// How many kept pieces a newcomer is sent.
	std::size_t Sent(const std::vector<std::vector<std::uint8_t>>& a_packets)
	{
		std::size_t n = 0;
		for (const auto& items : Decoded(a_packets, MT::kWorkshopItems, [](auto a_data) { return Protocol::DecodeWorkshopItems(a_data); })) {
			n += items.size();
		}
		return n;
	}
}

TEST("settlement claims: the first to build holds a settlement, nobody else builds there, and it's one each")
{
	SettlementClaims::Book book;
	using V = SettlementClaims::Verdict;
	CHECK(book.Build(1, "Alice", SANCTUARY, 1000, false) == V::kClaimed);  // only asking
	CHECK(book.Size() == 0);
	CHECK(book.Build(1, "Alice", SANCTUARY, 1000) == V::kClaimed);
	CHECK(book.Build(1, "Alice", SANCTUARY, 1000) == V::kYours);
	CHECK(book.Build(2, "Bob", SANCTUARY, 1000) == V::kOthers);
	CHECK(book.Build(1, "Alice", RED_ROCKET, 1000) == V::kHasOne);
	CHECK(book.Build(2, "Bob", RED_ROCKET, 1000) == V::kClaimed);
	CHECK(book.Build(0, "Nobody", 0x1234, 1000) == V::kFull);  // no identity: holds nothing
	CHECK(book.Build(3, "Carol", 0, 1000) == V::kFull);        // no workbench: no settlement
	CHECK(book.HeldBy(1) == SANCTUARY);
	CHECK(book.HeldBy(3) == 0);
	REQUIRE(book.HolderOf(RED_ROCKET));
	CHECK(book.HolderOf(RED_ROCKET)->name == "Bob");

	// Giving one up frees it for the others, and they wait a day before holding another.
	CHECK(book.Release(1, 2000) == SANCTUARY);
	CHECK(book.Release(1, 2000) == 0);
	CHECK(book.Build(1, "Alice", SANCTUARY, 2001, false) == V::kClaimed);  // the one they left they may take back
	CHECK(book.Build(1, "Alice", RED_ROCKET, 2001) == V::kOthers);
	CHECK(book.WaitLeft(1, 2001) == SettlementClaims::RECLAIM_WAIT - 1);
	CHECK(book.Build(1, "Alice", 0x1111, 2000 + SettlementClaims::RECLAIM_WAIT - 1) == V::kWait);
	CHECK(book.Build(1, "Alice", 0x1111, 2000 + SettlementClaims::RECLAIM_WAIT, false) == V::kClaimed);
	const auto waiting = book.Save();
	SettlementClaims::Book read;
	read.Load(waiting, 2001);
	CHECK(read.WaitLeft(1, 2001) == SettlementClaims::RECLAIM_WAIT - 1);  // the wait outlives a restart
	CHECK(read.Build(1, "Alice", 0x1111, 2001) == V::kWait);
	CHECK(read.Build(1, "Alice", SANCTUARY, 2001, false) == V::kClaimed);
	CHECK(read.Save() == waiting);
	CHECK(book.Build(2, "Bob", SANCTUARY, 1000) == V::kHasOne);
	CHECK(book.Build(3, "Carol", SANCTUARY, 1000) == V::kClaimed);
	CHECK(book.Free(SANCTUARY));
	CHECK(!book.Free(SANCTUARY));
}

TEST("settlement claims: the file reads back, and a bad line, a second holder or a second settlement for one player is left out")
{
	SettlementClaims::Book book;
	CHECK(book.Build(0xA11CE, "Alice  the\tBuilder", SANCTUARY, 1000) == SettlementClaims::Verdict::kClaimed);
	CHECK(book.TakeDirty());
	CHECK(!book.TakeDirty());
	const auto text = book.Save();

	SettlementClaims::Book again;
	again.Load(text + "garbage\n000250FE 0000000000000B0B Bob\n00054BAE 00000000000A11CE Alice\r\n00054BAE 0000000000000B0B Bob\r\n00000000 0000000000000001 X\n", 5000);
	CHECK(!again.TakeDirty());
	CHECK(again.Size() == 2);
	CHECK(again.HeldBy(0xA11CE) == SANCTUARY);
	CHECK(again.HeldBy(0xB0B) == RED_ROCKET);
	REQUIRE(again.HolderOf(SANCTUARY));
	CHECK(again.HolderOf(SANCTUARY)->name == "Alice  the?Builder");
	CHECK(again.Save() == text + "00054BAE 0000000000000B0B @5000 Bob\n");  // a line with no time counts as seen when read
}

TEST("settlement claims: a claim runs out when its holder stays away 14 days, and not while they keep coming")
{
	using V = SettlementClaims::Verdict;
	constexpr std::int64_t DAY = 86400;
	SettlementClaims::Book book;
	CHECK(book.Build(1, "Alice", SANCTUARY, 0) == V::kClaimed);
	CHECK(book.Build(2, "Bob", RED_ROCKET, 0) == V::kClaimed);
	CHECK(book.TakeDirty());
	book.Seen(1, 60);  // within the hour: the file isn't written again
	CHECK(!book.TakeDirty());
	book.Seen(1, 10 * DAY);  // Alice joins on day 10
	CHECK(book.TakeDirty());
	CHECK(book.Expire(14 * DAY - 1) == 0);
	CHECK(book.Expire(14 * DAY) == 1);  // Bob never came back
	CHECK(book.TakeDirty());
	CHECK(book.HeldBy(2) == 0);
	CHECK(book.HeldBy(1) == SANCTUARY);
	CHECK(book.Build(3, "Carol", RED_ROCKET, 14 * DAY) == V::kClaimed);
	CHECK(book.Build(2, "Bob", 0x1111, 14 * DAY) == V::kClaimed);  // and waits for nothing
	CHECK(book.Build(1, "Alice", SANCTUARY, 23 * DAY) == V::kYours);  // building counts as being here
	CHECK(book.Expire(24 * DAY) == 0);

	// The last-seen time is kept in the file.
	SettlementClaims::Book again;
	again.Load(book.Save(), 30 * DAY);
	CHECK(again.Expire(23 * DAY + 14 * DAY - 1) == 2);  // Carol's and Bob's, from day 14
	CHECK(again.HeldBy(1) == SANCTUARY);
	CHECK(again.Expire(23 * DAY + 14 * DAY) == 1);
}

TEST("settlement claims: in a running server, only the holder's building is shared, the others are told why, and the claim outlives a restart")
{
	const auto claimsPath = Test::TempPath("f4mp-claims", ".txt").string();
	const auto sessionPath = Test::TempPath("f4mp-claims", ".session").string();
	std::filesystem::remove(claimsPath);
	std::filesystem::remove(sessionPath);
	Server::Options options;
	options.claimsFile = claimsPath;
	options.sessionFile = sessionPath;
	{
		Fixture f{ options };
		JoinAs(f, 1, "Alice", 0xA11CE);
		JoinAs(f, 2, "Bob", 0xB0B);
		Clear(f, { 1, 2 });

		// Alice builds at a settlement nobody holds: hers, and Bob sees the wall.
		f.fake->Deliver(1, Build(0xFF000001, SANCTUARY, 100.0f));
		CHECK(Says(ServerLines(Received(f, 1)), "This settlement is yours now"));
		CHECK(Count(Received(f, 2), MT::kWorkshopItem) == 1);

		// Bob builds there: nobody is sent it, and he is told whose it is, once.
		f.fake->Deliver(2, Build(0xFF00B0B1, SANCTUARY, 200.0f));
		f.fake->Deliver(2, Build(0xFF00B0B2, SANCTUARY, 300.0f));
		const auto bobHears = ServerLines(Received(f, 2));
		CHECK(Says(bobHears, "This settlement is Alice's"));
		CHECK(bobHears.size() == 1);
		CHECK(Count(Received(f, 1), MT::kWorkshopItem) == 0);
		// Nor may he scrap the junk the settlement starts with.
		f.fake->Deliver(2, Build(0x000ABCDE, SANCTUARY, 0.0f, Protocol::WorkshopOp::kScrapped));
		CHECK(Count(Received(f, 1), MT::kWorkshopItem) == 0);

		// Alice holds one already: her wall at a second settlement is shared with nobody.
		f.fake->Deliver(1, Build(0xFF000002, RED_ROCKET, 100.0f));
		CHECK(Says(ServerLines(Received(f, 1)), "You already hold a settlement"));
		CHECK(Count(Received(f, 2), MT::kWorkshopItem) == 0);

		// Bob claims that one instead, and Alice sees his wall there.
		f.fake->Deliver(2, Build(0xFF00B0B3, RED_ROCKET, 100.0f));
		CHECK(Says(ServerLines(Received(f, 2)), "This settlement is yours now"));
		CHECK(Count(Received(f, 1), MT::kWorkshopItem) == 1);

		f.fake->Deliver(1, Chat("!claim"));
		CHECK(Says(ServerLines(Received(f, 1)), "You hold a settlement (workbench 000250FE)"));
	}
	{
		Fixture f{ options };
		// A newcomer gets the two shared walls and none of the refused ones.
		JoinAs(f, 3, "Carol", 0xCA201);
		CHECK(Sent(Received(f, 3)) == 2);
		f.fake->Deliver(3, Build(0xFF00CA01, SANCTUARY, 500.0f));
		CHECK(Says(ServerLines(Received(f, 3)), "This settlement is Alice's"));

		// An old wall of Carol's own that was kept before she lost the right (here: kept by hand) still moves and goes: see
		// the next test. Bob gives his up, and Carol's next wall there makes it hers.
		JoinAs(f, 2, "Bob", 0xB0B);
		Clear(f, { 2, 3 });
		f.fake->Deliver(2, Chat("!unclaim"));
		CHECK(Says(ServerLines(Received(f, 2)), "You gave up your settlement"));
		f.fake->Deliver(3, Build(0xFF00CA02, RED_ROCKET, 500.0f));
		CHECK(Says(ServerLines(Received(f, 3)), "This settlement is yours now"));
		CHECK(Count(Received(f, 2), MT::kWorkshopItem) == 1);

		// The server's console lists the claims and frees one, whoever holds it.
		f.server.Console("claims");
		CHECK(f.LoggedSoon("workbench 000250FE held by a player last here 0 day(s) ago"));  // Alice is away; no names in the log
		f.server.Console("freeclaim 000250FE");
		CHECK(f.LoggedSoon("workbench 000250FE's settlement is free to claim"));
		f.server.Console("freeclaim 000250FE");
		CHECK(f.LoggedSoon("nobody holds workbench 000250FE"));

		// Bob can't hop to another settlement right after giving his up: his wall there reaches nobody.
		f.fake->Deliver(2, Build(0xFF00B0B9, 0x00012345, 100.0f));
		CHECK(Says(ServerLines(Received(f, 2)), "you can claim another in about 24 hours"));
		CHECK(Count(Received(f, 3), MT::kWorkshopItem) == 0);
		// Nor does a wall with no workbench at all, from anyone.
		f.fake->Deliver(3, Build(0xFF00CA09, 0, 100.0f));
		CHECK(Count(Received(f, 2), MT::kWorkshopItem) == 0);
	}
	std::filesystem::remove(claimsPath);
	std::filesystem::remove(sessionPath);
}

TEST("settlement claims: a piece kept before claims came on still moves and goes for its builder, at a settlement someone else now holds")
{
	const auto claimsPath = Test::TempPath("f4mp-claims-old", ".txt").string();
	const auto sessionPath = Test::TempPath("f4mp-claims-old", ".session").string();
	std::filesystem::remove(claimsPath);
	std::filesystem::remove(sessionPath);
	Server::Options options;
	options.sessionFile = sessionPath;
	{
		Fixture f{ options };  // claims off: both build at one settlement
		JoinAs(f, 1, "Alice", 0xA11CE);
		JoinAs(f, 2, "Bob", 0xB0B);
		Clear(f, { 1, 2 });
		f.fake->Deliver(2, Build(0xFF00B0B1, SANCTUARY, 200.0f));
		CHECK(Count(Received(f, 1), MT::kWorkshopItem) == 1);
	}
	options.claimsFile = claimsPath;
	{
		Fixture f{ options };
		JoinAs(f, 1, "Alice", 0xA11CE);
		JoinAs(f, 2, "Bob", 0xB0B);
		Clear(f, { 1, 2 });
		f.fake->Deliver(1, Build(0xFF000001, SANCTUARY, 100.0f));  // Alice holds it now
		Clear(f, { 1, 2 });
		f.fake->Deliver(2, Build(0xFF00B0B1, SANCTUARY, 250.0f));  // Bob moves his old wall
		CHECK(Count(Received(f, 1), MT::kWorkshopItem) == 1);
		f.fake->Deliver(2, Build(0xFF00B0B1, SANCTUARY, 250.0f, Protocol::WorkshopOp::kScrapped));  // and takes it down
		CHECK(Count(Received(f, 1), MT::kWorkshopItem) == 1);
		f.fake->Deliver(2, Build(0xFF00B0B2, SANCTUARY, 300.0f));  // but builds nothing new there
		CHECK(Count(Received(f, 1), MT::kWorkshopItem) == 0);
		// Nor does Alice's kept wall move into a settlement Bob holds (a tampered game's report).
		f.fake->Deliver(2, Build(0xFF00B0B3, RED_ROCKET, 100.0f));
		Clear(f, { 1, 2 });
		f.fake->Deliver(1, Build(0xFF000001, RED_ROCKET, 100.0f));
		CHECK(Count(Received(f, 2), MT::kWorkshopItem) == 0);
	}
	std::filesystem::remove(claimsPath);
	std::filesystem::remove(sessionPath);
}

TEST("settlement claims: without the claims file anyone builds anywhere, as before")
{
	Fixture f;
	JoinAs(f, 1, "Alice", 0xA11CE);
	JoinAs(f, 2, "Bob", 0xB0B);
	Clear(f, { 1, 2 });
	f.fake->Deliver(1, Build(0xFF000001, SANCTUARY, 100.0f));
	f.fake->Deliver(2, Build(0xFF00B0B1, SANCTUARY, 200.0f));
	CHECK(Count(Received(f, 1), MT::kWorkshopItem) == 1);
	const auto bob = Received(f, 2);
	CHECK(Count(bob, MT::kWorkshopItem) == 1);
	CHECK(ServerLines(bob).empty());
}

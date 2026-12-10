// Fallout 4 Online: characters made for the server (common/ServerCharacters.h, Server::Options::charactersFile).

#include "ServerFixture.h"

#include "OnlineServer.h"
#include "ServerCharacters.h"

using namespace TestServer;
using namespace std::chrono_literals;
using ServerCharacters::Verdict;

namespace
{
	struct TempFile
	{
		std::filesystem::path path = std::filesystem::temp_directory_path() / std::format("f4o-chars-{:016X}.txt", (std::uint64_t{ std::random_device{}() } << 32) | std::random_device{}());
		~TempFile()
		{
			std::error_code error;
			std::filesystem::remove(path, error);
			std::filesystem::remove(path.string() + ".tmp", error);
		}
		[[nodiscard]] std::string Text() const { return OnlineServer::ReadFile(path.string()).value_or(""); }
	};

	void SendStatus(Fixture& a_f, PeerId a_peer, std::uint64_t a_character, std::uint16_t a_level)
	{
		Protocol::PlayerStatus status;
		status.health = 100;
		status.level = a_level;
		status.character = a_character;
		a_f.fake->Deliver(a_peer, Protocol::Encode(status, MT::kReportStatus));
	}

	std::optional<std::string> Refusal(Fixture& a_f, PeerId a_peer)
	{
		const auto packet = a_f.fake->WaitFor(a_peer, Type(MT::kReject), 2000ms);
		if (!packet) {
			return std::nullopt;
		}
		const auto reject = Protocol::DecodeReject(*packet);
		return reject ? std::optional{ reject->reason } : std::nullopt;
	}
}

TEST("server characters: a new low-level character is written down, an old or higher one is refused")
{
	ServerCharacters::Book book;
	CHECK(book.Check(0, 5, 1, 0) == Verdict::kRefusedNoKey);
	CHECK(book.Check(0xAA, 0, 1, 0) == Verdict::kWait);
	CHECK(book.Check(0xAA, 1, 1, 100) == Verdict::kNew);
	CHECK(book.Changed());
	CHECK(book.Check(0xBB, ServerCharacters::NEW_LEVEL_MAX + 1, 2, 0) == Verdict::kRefusedOld);
	CHECK(book.Find(0xBB) == nullptr);
	// Levels gained on the server are kept; a jump past them (plus the slack) is play somewhere else.
	CHECK(book.Check(0xAA, 2, 1, 0) == Verdict::kOk);
	CHECK(book.Check(0xAA, 3, 1, 0) == Verdict::kOk);
	CHECK(book.Find(0xAA)->level == 3);
	CHECK(book.Check(0xAA, 2, 1, 0) == Verdict::kOk);  // an older save of it: fine
	CHECK(book.Check(0xAA, 3 + ServerCharacters::LEVEL_SLACK + 1, 1, 0) == Verdict::kRefusedElsewhere);
	CHECK(book.Find(0xAA)->level == 3);
	CHECK(ServerCharacters::IsRefusal(ServerCharacters::RefusalFor(Verdict::kRefusedOld)));
	CHECK(ServerCharacters::IsRefusal(ServerCharacters::RefusalFor(Verdict::kRefusedElsewhere)));
	CHECK(ServerCharacters::IsRefusal(ServerCharacters::RefusalFor(Verdict::kRefusedNoKey)));
	CHECK(ServerCharacters::RefusalFor(Verdict::kOk).empty());
	CHECK(ServerCharacters::RefusalFor(Verdict::kRefusedOld).size() <= Protocol::MAX_REASON_LENGTH);
	CHECK(ServerCharacters::RefusalFor(Verdict::kRefusedElsewhere).size() <= Protocol::MAX_REASON_LENGTH);
	CHECK(ServerCharacters::RefusalFor(Verdict::kRefusedNoKey).size() <= Protocol::MAX_REASON_LENGTH);
}

TEST("server characters: the file goes through and back, and lines it can't read are left out")
{
	ServerCharacters::Book book;
	CHECK(book.Check(0x1122334455667788, 1, 0xA1, 1700000000) == Verdict::kNew);
	CHECK(book.Check(0x99, 2, 0xB2, 1700000100) == Verdict::kNew);
	ServerCharacters::Book again;
	again.Parse(book.Format() + "garbage\nZZ 3\n0 4\n\r\n00000000000000AB 7\n");
	CHECK(again.Size() == 3);
	CHECK(!again.Changed());
	REQUIRE(again.Find(0x1122334455667788));
	CHECK(again.Find(0x1122334455667788)->level == 1);
	CHECK(again.Find(0x1122334455667788)->identity == 0xA1);
	CHECK(again.Find(0x1122334455667788)->firstSeen == 1700000000);
	REQUIRE(again.Find(0xAB));
	CHECK(again.Find(0xAB)->level == 7);  // written by hand: no identity or time
}

TEST("server characters: a status carries the character to the server, and the server never passes it on")
{
	Protocol::PlayerStatus status;
	status.level = 4;
	status.character = 0xDEADBEEF12345678;
	const auto report = Protocol::DecodePlayerStatus(Protocol::Encode(status, MT::kReportStatus));
	REQUIRE(report);
	CHECK(report->character == 0xDEADBEEF12345678);
	const auto relayed = Protocol::DecodePlayerStatus(Protocol::Encode(status, MT::kPlayerStatus));
	REQUIRE(relayed);
	CHECK(relayed->character == 0);
	CHECK(relayed->level == 4);
	const auto withKey = Protocol::Encode(status, MT::kReportStatus).size();
	status.character = 0;  // an older game's report: as before, and read as before
	CHECK(Protocol::Encode(status, MT::kReportStatus).size() + 8 == withKey);
	CHECK(Protocol::DecodePlayerStatus(Protocol::Encode(status, MT::kReportStatus)));
}

TEST("server characters: the server takes a new character, refuses an old one and one levelled elsewhere, and keeps them in its file")
{
	TempFile        characters;
	Server::Options options;
	options.charactersFile = characters.path.string();
	{
		Fixture f{ options };
		CHECK(f.LoggedSoon("only characters made for this server join (0 known so far)"));
		JoinAs(f, 1, "Alice", 0xA1);
		SendStatus(f, 1, 0xC1, 1);
		CHECK(f.LoggedSoon("started a new character for this server (1 characters)"));
		SendStatus(f, 1, 0xC1, 2);
		SendStatus(f, 1, 0xC1, 3);
		Sync(f, 1);
		CHECK(!f.Logged("refused"));

		JoinAs(f, 2, "Bob", 0xB2);
		SendStatus(f, 2, 0xC2, 25);
		const auto refusal = Refusal(f, 2);
		REQUIRE(refusal);
		CHECK(*refusal == ServerCharacters::REFUSED_OLD);
		CHECK(f.LoggedSoon("refused: a character not made for this server (level 25)"));
	}
	CHECK(characters.Text().find("00000000000000C1 3 00000000000000A1") != std::string::npos);
	CHECK(characters.Text().find("C2") == std::string::npos);
	{
		Fixture f{ options };
		CHECK(f.LoggedSoon("(1 known so far)"));
		JoinAs(f, 1, "Alice", 0xA1);
		SendStatus(f, 1, 0xC1, 9);  // played in single player meanwhile
		const auto refusal = Refusal(f, 1);
		REQUIRE(refusal);
		CHECK(*refusal == ServerCharacters::REFUSED_ELSEWHERE);
		JoinAs(f, 3, "Carol", 0xC3);
		SendStatus(f, 3, 0, 1);  // a game too old to say
		const auto old = Refusal(f, 3);
		REQUIRE(old);
		CHECK(*old == ServerCharacters::REFUSED_NO_KEY);
	}
}

TEST("server characters: without a characters file any character joins")
{
	Fixture f;
	JoinAs(f, 1, "Alice", 0xA1);
	SendStatus(f, 1, 0, 40);
	Sync(f, 1);
	CHECK(!f.Logged("refused"));
}

TEST("server characters: every character gets a starter pack of its own, kept in the file")
{
	ServerCharacters::Book book;
	CHECK(book.PackOf(0x77) == ServerCharacters::NO_PACK);  // not one of the server's
	for (std::uint64_t key = 1; key <= 8; ++key) {
		CHECK(book.Check(key, 1, key, 0) == Verdict::kNew);
	}
	std::set<std::uint16_t> packs;
	for (std::uint64_t key = 1; key <= 8; ++key) {
		packs.insert(book.PackOf(key));
	}
	CHECK(packs.size() == 8);  // the sixth player on gets one made for them, no two the same
	CHECK(*packs.begin() == 0);
	CHECK(*packs.rbegin() == 7);
	CHECK(book.PackOf(3) == 2);  // asked again: the same
	ServerCharacters::Book again;
	again.Parse(book.Format());
	CHECK(again.PackOf(8) == 7);
	CHECK(again.Check(9, 1, 9, 0) == Verdict::kNew);
	CHECK(again.PackOf(9) == 8);
}

TEST("server characters: the server tells a new character its own starter pack")
{
	TempFile        characters;
	Server::Options options;
	options.charactersFile = characters.path.string();
	Fixture f{ options };
	JoinAs(f, 1, "Alice", 0xA1);
	JoinAs(f, 2, "Bob", 0xB2);
	SendStatus(f, 1, 0xC1, 1);
	const auto first = f.fake->WaitFor(1, Type(MT::kStarterPack), 2000ms);
	REQUIRE(first);
	CHECK(Protocol::DecodeStarterPack(*first)->pack == 0);
	SendStatus(f, 2, 0xC2, 1);
	const auto second = f.fake->WaitFor(2, Type(MT::kStarterPack), 2000ms);
	REQUIRE(second);
	CHECK(Protocol::DecodeStarterPack(*second)->pack == 1);
}

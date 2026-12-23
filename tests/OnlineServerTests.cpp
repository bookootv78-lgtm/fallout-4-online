// Fallout 4 Online: a public 24/7 dedicated server (common/OnlineServer.h, Server::Options' public-server part): the server's
// own clock, the welcome in chat, chat commands and admins, the events file, companions kept for the first to recruit them,
// and the daily reset of the dead.

#include "ServerFixture.h"

#include "ChatChannels.h"

#include "CompanionBook.h"
#include "OnlineServer.h"
#include "SessionFile.h"

using namespace TestServer;
using namespace std::chrono_literals;

namespace
{
	constexpr std::uint32_t DOGMEAT = 0x0001D162;
	constexpr std::uint32_t PIPER = 0x0002F1F8;

	// A file of its own for one test, removed at the end with what writing it whole leaves beside it.
	struct TempFile
	{
		std::filesystem::path path = std::filesystem::temp_directory_path() / std::format("f4o-test-{:016X}.txt", (std::uint64_t{ std::random_device{}() } << 32) | std::random_device{}());
		~TempFile()
		{
			std::error_code error;
			std::filesystem::remove(path, error);
			std::filesystem::remove(path.string() + ".tmp", error);
		}
		[[nodiscard]] std::string Text() const { return OnlineServer::ReadFile(path.string()).value_or(""); }
	};

	auto Chat(std::string_view a_text) { return Protocol::Encode(Protocol::ChatLine{ 0, std::string{ a_text } }, MT::kChat); }

	// The server's chat lines (player 0) a_peer received, in order.
	std::vector<std::string> ServerLines(Fixture& a_f, PeerId a_peer)
	{
		std::vector<std::string> out;
		for (const auto& packet : Received(a_f, a_peer)) {
			if (!packet.empty() && packet[0] == Type(MT::kChatRelay)) {
				if (const auto line = Protocol::DecodeChatLine(packet); line && line->playerId == 0) {
					out.push_back(line->text);
				}
			}
		}
		return out;
	}

	bool AnyHas(const std::vector<std::string>& a_lines, std::string_view a_text)
	{
		return std::ranges::any_of(a_lines, [&](const std::string& a_line) { return a_line.find(a_text) != std::string::npos; });
	}

	// What a_peer is told of the time of day, in order.
	std::vector<Protocol::WorldTime> Times(Fixture& a_f, PeerId a_peer)
	{
		std::vector<Protocol::WorldTime> out;
		for (const auto& packet : Received(a_f, a_peer)) {
			if (!packet.empty() && packet[0] == Type(MT::kWorldTime)) {
				if (const auto time = Protocol::DecodeWorldTime(packet)) {
					out.push_back(*time);
				}
			}
		}
		return out;
	}
}

// ---- the pieces on their own ----

TEST("online server: the server clock moves at the game's speed from where it started, and wraps at midnight")
{
	OnlineServer::ServerClock clock{ 20.0f };
	const auto                t0 = OnlineServer::Clock::time_point{} + 1h;
	CHECK(!clock.Started());
	clock.Start(23.0f, 10.0f + 23.0f / 24.0f, t0);
	REQUIRE(clock.Started());
	auto [hour, days] = clock.At(t0);
	CHECK(std::fabs(hour - 23.0f) < 0.001f);
	// 3 real minutes at 20x is an hour of game time: past midnight, and a day on.
	std::tie(hour, days) = clock.At(t0 + 3min);
	CHECK(hour < 0.01f || hour > 23.99f);
	CHECK(std::fabs(days - 11.0f) < 0.001f);
	std::tie(hour, days) = clock.At(t0 + 9min);
	CHECK(std::fabs(hour - 2.0f) < 0.01f);
	// A clock that is no number, or out of range, is not started from.
	OnlineServer::ServerClock other;
	other.Start(std::nanf(""), 1.0f, t0);
	other.Start(25.0f, 1.0f, t0);
	CHECK(!other.Started());
}

TEST("online server: a chat command is read as its name and words")
{
	const auto kick = OnlineServer::ParseCommand("/Kick  3 ");
	REQUIRE(kick);
	CHECK(kick->name == "kick");
	REQUIRE(kick->args.size() == 1);
	CHECK(kick->args[0] == "3");
	const auto say = OnlineServer::ParseCommand("/say Hello  there");
	REQUIRE(say);
	CHECK(say->rest == "Hello  there");
	CHECK(!OnlineServer::ParseCommand("hello"));
	CHECK(!OnlineServer::ParseCommand("/"));
	CHECK(!OnlineServer::ParseCommand("/ kick"));
	CHECK(OnlineServer::Number("12") == 12u);
	CHECK(!OnlineServer::Number("12a"));
}

TEST("online server: the companions file goes through and back, and lines it can't read are left out")
{
	const std::vector<OnlineServer::HeldCompanion> held{ { DOGMEAT, 0x11 }, { PIPER, 0xABCDEF0123456789ull } };
	CHECK(OnlineServer::ParseCompanions(OnlineServer::FormatCompanions(held)) == held);
	const auto read = OnlineServer::ParseCompanions("# a note\r\n0001D162 11\r\nnot a line\n00000000 22\n0002F1F8 0\nzz 11\n");
	REQUIRE(read.size() == 1);
	CHECK(read[0].refId == DOGMEAT);
	CHECK((OnlineServer::ParseIdentities("# x\n11\r\n0\nzz\nABC\n") == std::vector<std::uint64_t>{ 0x11, 0xABC }));
}

TEST("online server: a name for Discord has no markup or mentions")
{
	CHECK(OnlineServer::CleanName("@everyone <b>Bob</b>") == "everyone bBob/b");
	CHECK(OnlineServer::CleanName("") == "a player");
	CHECK(OnlineServer::CleanName(std::string(50, 'x')).size() == 32);
}

TEST("online server: the companion book keeps a companion forever for a player who left, until it is freed")
{
	CompanionBook::Book                book;
	std::vector<CompanionBook::Change> changes;
	const auto                         t0 = CompanionBook::Clock::time_point{} + 1h;
	book.KeepForever(true);
	(void)book.Recruit(DOGMEAT, 1, 0x11, t0, changes);
	book.Leave(1, t0, changes);
	book.Expire(t0 + 24h, changes);
	REQUIRE(book.HolderOf(DOGMEAT));
	CHECK(book.Recruit(DOGMEAT, 2, 0x22, t0 + 24h, changes).playerId == 1);  // still the first one's
	CHECK((book.Kept() == std::vector<std::pair<std::uint32_t, std::uint64_t>>{ { DOGMEAT, 0x11 } }));
	changes.clear();
	CHECK(book.Free(DOGMEAT, changes));
	REQUIRE(changes.size() == 1);
	CHECK(changes[0].state == Protocol::CompanionState::kFree);
	CHECK(book.Recruit(DOGMEAT, 2, 0x22, t0 + 25h, changes).playerId == 2);

	// From the file at start: theirs again when they come back under the same identity.
	CompanionBook::Book restored;
	restored.KeepForever(true);
	restored.Restore(PIPER, 0x33);
	changes.clear();
	CHECK(restored.Recruit(PIPER, 5, 0x44, t0, changes).playerId != 5);
	restored.Rejoin(0x33, 7, changes);
	CHECK(restored.Owns(PIPER, 7));
}

// ---- against a real server ----

TEST("online server: a joiner is welcomed in chat by the server, and the events file says who joined and left")
{
	TempFile        events;
	Server::Options options;
	options.welcomeLines = { "Welcome to the wasteland.", "Rules: be nice." };
	options.eventsFile = events.path.string();
	options.maxPlayers = 6;
	Fixture f{ options };
	JoinAs(f, 1, "Alice", 0xA1);
	Sync(f, 1);
	const auto lines = ServerLines(f, 1);
	CHECK(AnyHas(lines, "Welcome to the wasteland."));
	CHECK(AnyHas(lines, "Rules: be nice."));
	JoinAs(f, 2, "@Bob", 0xB2);
	Sync(f, 2);
	f.fake->Disconnect(2);
	CHECK(f.LoggedSoon("left"));
	std::this_thread::sleep_for(50ms);
	const auto text = events.Text();
	CHECK(text.find(" join Alice 1/6") != std::string::npos);
	CHECK(text.find(" join Bob 2/6") != std::string::npos);
	CHECK(text.find(" leave Bob 1/6") != std::string::npos);
}

TEST("online server: \"!\" lines are commands, answered to the sender alone; admins log in once and can kick")
{
	TempFile        adminsFile;
	Server::Options options;
	options.adminPassword = "radroach";
	options.adminsFile = adminsFile.path.string();
	{
		Fixture f{ options };
		JoinAs(f, 1, "Alice", 0xA1);
		const auto bob = JoinAs(f, 2, "Bob", 0xB2);
		Sync(f, 1);
		Sync(f, 2);
		Clear(f, { 1, 2 });

		f.Advance(11s);  // past the chat burst
		f.fake->Deliver(1, Chat("!players"));
		Sync(f, 1);
		Sync(f, 2);
		auto alice = ServerLines(f, 1);
		CHECK(AnyHas(alice, "2 of 4 online"));
		CHECK(ServerLines(f, 2).empty());  // nobody else hears it

		f.Advance(11s);  // past the chat burst
		f.fake->Deliver(1, Chat(std::format("!kick {}", bob)));
		Sync(f, 1);
		CHECK(AnyHas(ServerLines(f, 1), "Only the server's admin"));

		f.Advance(11s);  // past the chat burst
		f.fake->Deliver(1, Chat("!login wrong"));
		Sync(f, 1);
		CHECK(AnyHas(ServerLines(f, 1), "Wrong admin password"));
		CHECK(!f.Logged("radroach"));

		f.Advance(11s);  // past the chat burst
		f.fake->Deliver(1, Chat("!login radroach"));
		Sync(f, 1);
		CHECK(AnyHas(ServerLines(f, 1), "You are an admin now"));
		CHECK(adminsFile.Text().find("00000000000000A1") != std::string::npos);
		CHECK(!f.Logged("radroach"));  // the password is never logged

		f.Advance(11s);  // past the chat burst
		f.fake->Deliver(1, Chat(std::format("!kick {}", bob)));
		Sync(f, 1);
		CHECK(AnyHas(ServerLines(f, 1), "Bob is kicked"));
		CHECK(f.fake->WaitDisconnected(2));

		f.Advance(11s);  // past the chat burst
		f.fake->Deliver(1, Chat("!say Server restarts soon"));
		Sync(f, 1);
		// The server's own word: on the announcement channel, which the chat box colors as such.
		// (The news that Bob left is on the event channel, and may come before or after this look.)
		auto said = Decoded(Received(f, 1), MT::kChatTagged, [](auto a_data) { return Protocol::DecodeChatTagged(a_data); });
		std::erase_if(said, [](const Protocol::ChatTagged& a_line) { return a_line.channel == static_cast<std::uint8_t>(ChatChannels::Channel::kEvent); });
		CHECK((said == std::vector{ Protocol::ChatTagged{ 0, static_cast<std::uint8_t>(ChatChannels::Channel::kAnnounce), 0, 0, "Server restarts soon" } }));
	}
	{
		// The next run knows the admin's game by its identity: no login needed.
		Fixture f{ options };
		JoinAs(f, 1, "Alice", 0xA1);
		Sync(f, 1);
		CHECK(AnyHas(ServerLines(f, 1), "You are an admin here"));
	}
}

TEST("online server: with the server clock, every player (the one here longest too) follows the server's time, which moves on")
{
	Server::Options options;
	options.serverClock = true;
	Fixture f{ options };
	JoinAs(f, 1, "Alice");
	JoinAs(f, 2, "Bob");
	Sync(f, 1);
	Sync(f, 2);
	Clear(f, { 1, 2 });
	f.HoldClock();
	Protocol::WorldTime report;
	report.gameHour = 10.0f;
	report.daysPassed = 5.0f + 10.0f / 24.0f;
	report.worldspace = 0x3C;
	report.weather = 0x1234;
	f.fake->Deliver(1, Protocol::Encode(report, MT::kReportTime));
	Sync(f, 1);
	Sync(f, 2);
	auto toAlice = Times(f, 1);
	auto toBob = Times(f, 2);
	REQUIRE(!toAlice.empty());
	REQUIRE(!toBob.empty());
	CHECK(toAlice.back().playerId == 0);
	CHECK(std::fabs(toBob.back().gameHour - 10.0f) < 0.01f);
	CHECK(toBob.back().weather == 0x1234);

	// Alice sleeps 8 hours: her report doesn't move the session's clock; an hour of real time... (3 minutes at 20x) does.
	f.Advance(3min);
	report.gameHour = 18.0f;
	report.daysPassed += 8.0f / 24.0f;
	f.fake->Deliver(1, Protocol::Encode(report, MT::kReportTime));
	Sync(f, 1);
	Sync(f, 2);
	toBob = Times(f, 2);
	REQUIRE(!toBob.empty());
	CHECK(std::fabs(toBob.back().gameHour - 11.0f) < 0.05f);
	toAlice = Times(f, 1);
	REQUIRE(!toAlice.empty());
	CHECK(std::fabs(toAlice.back().gameHour - 11.0f) < 0.05f);  // she is brought back to it too

	// Bob's report changes nothing (he isn't here longest), and Alice leaving doesn't stop the clock.
	f.fake->Disconnect(1);
	CHECK(f.LoggedSoon("left"));
	f.Advance(3min);
	JoinAs(f, 3, "Carol");
	Sync(f, 3);
	const auto toCarol = Times(f, 3);
	REQUIRE(!toCarol.empty());
	CHECK(std::fabs(toCarol.back().gameHour - 12.0f) < 0.1f);
}

TEST("online server: the daily reset brings the dead back, and frees a kept companion that died; another stays kept")
{
	TempSessionFile session;
	TempFile        companions;
	{
		SessionFile::Snapshot snapshot;
		snapshot.contentHash = 0x1234;
		snapshot.sessionId = 0x55;
		snapshot.nextId = 3;
		snapshot.deadActors = { 0x0004B2BA, PIPER };
		REQUIRE(SessionFile::Save(session.path, snapshot));
		REQUIRE(OnlineServer::WriteFile(companions.path.string(), OnlineServer::FormatCompanions({ { DOGMEAT, 0xA1 }, { PIPER, 0xB2 } })));
	}
	Server::Options options;
	options.sessionFile = session.path.string();
	options.resetDeadOnStart = true;
	options.companionsFile = companions.path.string();
	{
		Fixture f{ options };
		CHECK(f.LoggedSoon("daily reset: 2 dead NPC(s) are alive again"));
		CHECK(f.LoggedSoon("1 companion(s) kept for the players who recruited them first, 1 freed by the reset"));
		// Dogmeat is still Alice's while she is away: Bob's recruit is refused.
		JoinAs(f, 2, "Bob", 0xB2);
		f.fake->Deliver(2, Protocol::Encode(Protocol::CompanionReport{ DOGMEAT, true }));
		f.fake->Deliver(2, Protocol::Encode(Protocol::CompanionReport{ PIPER, true }));
		Sync(f, 2);
		CHECK(f.LoggedSoon("recruited 0001D162: refused"));
		CHECK(!f.Logged("recruited 0002F1F8: refused"));
		f.Advance(1h);  // far past upstream's 5-minute hold
		Sync(f, 2);
	}
	// Saved: nobody dead, and Piper now Bob's.
	const auto saved = SessionFile::Recover(session.path, [](const std::string&) {});
	REQUIRE(saved);
	CHECK(saved->deadActors.empty());
	const auto kept = OnlineServer::ParseCompanions(companions.Text());
	CHECK(std::ranges::contains(kept, OnlineServer::HeldCompanion{ DOGMEAT, 0xA1 }));
	CHECK(std::ranges::contains(kept, OnlineServer::HeldCompanion{ PIPER, 0xB2 }));
}

TEST("online server: a companion who fell is lost for good to its owner, and nobody's until the reset")
{
	CompanionBook::Book book;
	book.KeepForever(true);
	std::vector<CompanionBook::Change> changes;
	const auto                         now = CompanionBook::Clock::time_point{} + 1h;
	CHECK(book.Recruit(PIPER, 1, 0xA1, now, changes).state == Protocol::CompanionState::kOwner);
	changes.clear();
	CHECK(book.Lose(PIPER, changes) == 0xA1u);
	REQUIRE(changes.size() == 1);
	CHECK((changes[0].refId == PIPER && changes[0].playerId == 0 && changes[0].state == Protocol::CompanionState::kFallen));
	// Nobody now, Alice least of all.
	for (const auto [player, identity] : { std::pair{ 2u, 0xB2ull }, std::pair{ 1u, 0xA1ull } }) {
		const auto answer = book.Recruit(PIPER, player, identity, now, changes);
		CHECK((answer.playerId == 0 && answer.state == Protocol::CompanionState::kFallen));
	}
	CHECK(book.All().size() == 1);
	CHECK(book.Lose(DOGMEAT, changes) == 0u);  // nobody's: nothing to lose
	// The reset: Bob may, Alice never.
	changes.clear();
	CHECK(book.Unlock(changes) == 1u);
	CHECK(book.Recruit(PIPER, 1, 0xA1, now, changes).state == Protocol::CompanionState::kFallen);
	CHECK(book.Recruit(PIPER, 2, 0xB2, now, changes).state == Protocol::CompanionState::kOwner);
	CHECK(book.LostBy(0xA1, PIPER));
	CHECK(!book.LostBy(0xB2, PIPER));
}

TEST("online server: the companions file keeps who lost which companion, and who is fallen till the reset")
{
	using Kind = OnlineServer::HeldCompanion::Kind;
	const std::vector<OnlineServer::HeldCompanion> held{ { DOGMEAT, 0xA1 }, { PIPER, 0xB2, Kind::kLost }, { PIPER, 0, Kind::kLocked } };
	CHECK(OnlineServer::ParseCompanions(OnlineServer::FormatCompanions(held)) == held);
	CHECK(OnlineServer::ParseCompanions("lost 0002F1F8\nlocked zz\nlocked 0\n").empty());
}

TEST("online server: a claimed companion lying down too long falls: its owner loses them, and the reset frees them for others")
{
	TempSessionFile session;
	TempFile        companions;
	Server::Options options;
	options.sessionFile = session.path.string();
	options.companionsFile = companions.path.string();
	options.companionFallAfter = std::chrono::seconds(60);
	{
		Fixture f{ options };
		f.HoldClock();
		JoinAs(f, 1, "Alice", 0xA1);
		JoinAs(f, 2, "Bob", 0xB2);
		f.fake->Deliver(1, Protocol::Encode(Protocol::CompanionReport{ PIPER, true }));
		f.fake->Deliver(1, Protocol::Encode(std::vector<Protocol::ActorClaim>{ { PIPER, Protocol::ClaimReason::kUnowned } }));
		Protocol::ActorState down;
		down.refId = PIPER;
		down.life = Protocol::ActorLife::kDown;
		f.fake->Deliver(1, Protocol::Encode(std::vector<Protocol::ActorState>{ down }, MT::kActorStates));
		Sync(f, 1);
		CHECK(!f.Logged("fell"));
		f.Advance(61s);
		Sync(f, 1), Sync(f, 2);
		CHECK(f.LoggedSoon("player 1's companion 0002F1F8 lay down 60 s without help: lost to them for good"));
		// Bob can't have her before the reset.
		f.fake->Deliver(2, Protocol::Encode(Protocol::CompanionReport{ PIPER, true }));
		Sync(f, 2);
		f.Advance(2s);
		Sync(f, 2);
	}
	{
		using Kind = OnlineServer::HeldCompanion::Kind;
		const auto kept = OnlineServer::ParseCompanions(companions.Text());
		CHECK(std::ranges::contains(kept, OnlineServer::HeldCompanion{ PIPER, 0xA1, Kind::kLost }));
		CHECK(std::ranges::contains(kept, OnlineServer::HeldCompanion{ PIPER, 0, Kind::kLocked }));
	}
	// The daily reset: Bob recruits her; Alice never again.
	options.resetDeadOnStart = true;
	{
		Fixture f{ options };
		CHECK(f.LoggedSoon("0 companion(s) kept for the players who recruited them first, 1 freed by the reset"));
		JoinAs(f, 1, "Alice", 0xA1);
		JoinAs(f, 2, "Bob", 0xB2);
		f.fake->Deliver(1, Protocol::Encode(Protocol::CompanionReport{ PIPER, true }));
		Sync(f, 1);
		CHECK(f.LoggedSoon("recruited 0002F1F8: refused"));
		f.fake->Deliver(2, Protocol::Encode(Protocol::CompanionReport{ PIPER, true }));
		Sync(f, 2);
		CHECK(f.LoggedSoon("0002F1F8 is player 2's companion"));
	}
}

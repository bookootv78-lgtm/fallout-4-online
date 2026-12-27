// Fallout 4 Online's server extras: chat commands (common/ChatCommands.h), the leaderboard, scheduled events, spawn
// protection and the status file (common/OnlineExtras.h), alone and in a running server.

#include "ServerFixture.h"

#include "ChatCommands.h"
#include "OnlineExtras.h"
#include "WebPort.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace TestServer;
using OnlineExtras::Stat;

namespace
{
	// Monday 2026-12-07 00:00:00 UTC is a Monday; the wall clocks here are made up, so any unix time does.
	OnlineExtras::Wall At(int a_weekday, int a_hour, int a_minute, int a_second = 0)
	{
		const std::int64_t base = 1'796'947'200;  // some Sunday 00:00
		return { base + ((a_weekday * 24 + a_hour) * 60 + a_minute) * 60 + a_second, a_weekday, a_hour, a_minute, a_second };
	}

	std::vector<std::string> Texts(const ChatCommands::Replies& a_replies)
	{
		std::vector<std::string> out;
		for (const auto& reply : a_replies) {
			out.push_back(reply.text);
		}
		return out;
	}

	bool AnyHas(const std::vector<std::string>& a_lines, std::string_view a_text)
	{
		return std::ranges::any_of(a_lines, [&](const std::string& a_line) { return a_line.find(a_text) != std::string::npos; });
	}

	// Each of a_peers' players stands at the Commonwealth's origin (a newer state each call), so hits between them are near.
	void Together(Fixture& a_f, std::initializer_list<PeerId> a_peers)
	{
		static std::uint32_t sequence = 0;
		++sequence;
		for (const auto peer : a_peers) {
			Protocol::PlayerState state;
			state.sequence = sequence;
			state.worldspace = 0x0000003C;
			a_f.fake->Deliver(peer, Protocol::Encode(state));
		}
	}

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
}

TEST("chat commands: a ! line runs its command case-blind, unknown ones and admin ones say so, help lists what the caller may use")
{
	ChatCommands::Table table;
	table.Add("Ping", "!ping", [](const ChatCommands::Caller& a_caller, std::string_view a_args) {
		return ChatCommands::Replies{ { a_caller.id, "pong " + std::string{ a_args } } };
	});
	table.Add("kick", "!kick <n>", [](const ChatCommands::Caller&, std::string_view) { return ChatCommands::Replies{ { 0, "kicked" } }; }, true);
	const ChatCommands::Caller player{ 7, 99, "Nora", false };
	const ChatCommands::Caller admin{ 8, 98, "Nate", true };

	CHECK(ChatCommands::Table::IsCommand("!ping"));
	CHECK(!ChatCommands::Table::IsCommand("hi !ping"));
	CHECK(!ChatCommands::Table::IsCommand(""));
	CHECK((table.Run(player, "!PING  a b ") == ChatCommands::Replies{ { 7, "pong a b" } }));
	CHECK(AnyHas(Texts(table.Run(player, "!nope")), "Unknown command !nope"));
	CHECK(AnyHas(Texts(table.Run(player, "!kick 2")), "Only the server's admin"));
	CHECK((table.Run(admin, "!kick 2") == ChatCommands::Replies{ { 0, "kicked" } }));
	const auto help = Texts(table.Run(player, "!help"));
	CHECK(AnyHas(help, "!ping"));
	CHECK(!AnyHas(help, "!kick"));
	CHECK(AnyHas(Texts(table.Run(admin, "!")), "!kick"));
}

TEST("online extras: the leaderboard counts, ranks, and survives its file (names with tabs cleaned)")
{
	OnlineExtras::Leaderboard board;
	CHECK(!board.Known(1));
	board.Kill(1, "Nora");
	board.Kill(1, "Nora");
	board.Kill(2, "Nate\tthe Great");
	board.Caps(2, "Nate\tthe Great", 500);
	board.Caps(2, "Nate\tthe Great", 300);  // the most seen is kept
	board.Bounty(1, "Nora", 85);
	board.EventWin(2, "Nate\tthe Great");
	board.Kill(0, "nobody");  // identity 0 is nobody's
	CHECK(board.Known(1));
	CHECK(board.Size() == 2);
	CHECK(board.TakeDirty());
	CHECK(!board.TakeDirty());

	const auto kills = board.Top(Stat::kKills, 5);
	REQUIRE(kills.size() == 2);
	CHECK(kills[0].name == "Nora");
	CHECK(board.Rank(1, Stat::kKills) == 1);
	CHECK(board.Rank(2, Stat::kKills) == 2);
	CHECK(board.Top(Stat::kCaps, 5).size() == 1);
	CHECK(board.Top(Stat::kCaps, 5)[0].caps == 500);
	CHECK(board.Rank(1, Stat::kCaps) == 0);

	OnlineExtras::Leaderboard again;
	again.Load(board.Save());
	REQUIRE(again.Find(2));
	CHECK(again.Find(2)->name == "Nate the Great");
	CHECK(again.Find(1)->kills == 2);
	CHECK(again.Find(1)->bounties == 1);
	CHECK(again.Find(1)->bountyCaps == 85);
	CHECK(again.Find(2)->eventWins == 1);
	again.Load("junk\n1\t2\n\n3\t1\t2\t3\t4\t5\t6\tOk\r\n");
	CHECK(again.Size() == 1);
	CHECK(again.Find(3)->name == "Ok");
}

TEST("online extras: caps and bounties are read from the game's /stats and /bounty lines only")
{
	CHECK(OnlineExtras::ReadChatScore("[Stats] level 12, 340 caps, 5 kills this session, 9 this week, playing 1h 02m").capsHeld == 340u);
	CHECK(OnlineExtras::ReadChatScore("[Bounty] Raider Scum is down: 85 caps paid").bountyPaid == 85u);
	CHECK(!OnlineExtras::ReadChatScore("I have 340 caps, nice").capsHeld);
	CHECK(!OnlineExtras::ReadChatScore("[Bounty] Raider wanted, 40 m away, reward 85 caps").bountyPaid);
	CHECK(!OnlineExtras::ReadChatScore("[Stats] level 1, 99999999999 caps,").capsHeld);
	CHECK(!OnlineExtras::ReadChatScore("[Bounty] x is down: 50000 caps paid").bountyPaid);
}

TEST("online extras: event times parse, and the time to the next start wraps by the day or week")
{
	OnlineExtras::EventDef def;
	CHECK(OnlineExtras::ParseWhen("sat 21:30", def));
	CHECK(def.weekday == 6);
	CHECK(def.hour == 21);
	CHECK(def.minute == 30);
	CHECK(OnlineExtras::ParseWhen("daily 08:05", def));
	CHECK(def.weekday == -1);
	CHECK(OnlineExtras::ParseWhen("19:00", def));
	CHECK(def.hour == 19);
	CHECK(!OnlineExtras::ParseWhen("noon", def));
	CHECK(!OnlineExtras::ParseWhen("blursday 10:00", def));
	CHECK(!OnlineExtras::ParseWhen("25:00", def));

	const OnlineExtras::EventDef daily{ "Boss", "", -1, 20, 0, 30, {} };
	CHECK(OnlineExtras::Events::SecondsToStart(daily, At(2, 19, 0)) == 3600);
	CHECK(OnlineExtras::Events::SecondsToStart(daily, At(2, 20, 0)) == 0);
	CHECK(OnlineExtras::Events::SecondsToStart(daily, At(2, 20, 1)) == 86400 - 60);
	const OnlineExtras::EventDef weekly{ "Raid", "", 6, 21, 0, 60, {} };
	CHECK(OnlineExtras::Events::SecondsToStart(weekly, At(6, 20, 0)) == 3600);
	CHECK(OnlineExtras::Events::SecondsToStart(weekly, At(0, 21, 0)) == 6 * 86400);
}

TEST("online extras: an event is announced 30, 10 and 1 minutes ahead, starts, counts kills and names its winner")
{
	OnlineExtras::Events events{ { { "World boss", "Go!", -1, 20, 0, 30, { "Concord" } } } };
	std::vector<std::pair<std::uint64_t, std::string>> winners;
	const auto winner = [&](std::uint64_t a_identity, const std::string& a_name) { winners.emplace_back(a_identity, a_name); };
	std::vector<std::string> said;
	// A minute at a time from 19:00 to 20:40, two ticks a minute (each warning only once).
	for (int minute = 0; minute <= 100; ++minute) {
		for (const int second : { 0, 30 }) {
			const auto lines = Texts(events.Tick(At(3, 19 + minute / 60, minute % 60, second), winner));
			said.insert(said.end(), lines.begin(), lines.end());
			if (minute == 70 && second == 0) {  // 20:10, during the event
				events.Kill(5, "Nora");
				events.Kill(5, "Nora");
				events.Kill(6, "Nate");
			}
		}
	}
	REQUIRE(said.size() == 5);
	CHECK(said[0].find("starts in 30 minutes at Concord") != std::string::npos);
	CHECK(said[1].find("starts in 10 minutes") != std::string::npos);
	CHECK(said[2].find("starts in 1 minute at") != std::string::npos);
	CHECK(said[3].find("World boss has started at Concord! Go!") != std::string::npos);
	CHECK(said[4].find("Winner: Nora with 2 kills. 3 kills in all") != std::string::npos);
	REQUIRE(winners.size() == 1);
	CHECK(winners[0].first == 5u);
	CHECK(!events.Live());
	// Kills outside an event count for nothing.
	events.Kill(6, "Nate");
	CHECK(AnyHas(events.Describe(At(3, 21, 0)), "World boss: daily at 20:00 server time, in 23 h 0 min"));
}

TEST("online extras: a server started in the middle of an event joins it for the time left; none scored says so")
{
	OnlineExtras::Events events{ { { "Weekly raid", "", 6, 21, 0, 60, {} } } };
	const auto nobody = [](std::uint64_t, const std::string&) { CHECK(false); };
	const auto start = Texts(events.Tick(At(6, 21, 20), nobody));
	REQUIRE(start.size() == 1);
	CHECK(start[0].find("Weekly raid has started") != std::string::npos);
	REQUIRE(events.Live());
	CHECK(events.Live()->second == 40 * 60);
	CHECK(AnyHas(events.Describe(At(6, 21, 20)), "is on now, 40 min left"));
	CHECK(events.Tick(At(6, 21, 21), nobody).empty());
	const auto end = Texts(events.Tick(At(6, 22, 0), nobody));
	REQUIRE(end.size() == 1);
	CHECK(end[0].find("Nobody scored") != std::string::npos);
	CHECK(events.Tick(At(6, 22, 1), nobody).empty());  // not again
}

TEST("online extras: the shield protects a joiner, longer the first time, and attacking gives it up")
{
	using namespace std::chrono_literals;
	OnlineExtras::Shield shield;
	const auto           now = std::chrono::steady_clock::time_point{} + 1h;
	shield.Start(1, now, true);
	shield.Start(2, now, false);
	CHECK(shield.On(1, now + 9min));
	CHECK(!shield.On(2, now + 3min));
	CHECK(shield.Left(2, now + 1min) == 60);
	CHECK(shield.Judge(3, 1, now) == OnlineExtras::Shield::Hit::kVictimShielded);
	CHECK(shield.Judge(1, 3, now) == OnlineExtras::Shield::Hit::kAttackerShielded);
	CHECK(!shield.On(1, now));
	CHECK(shield.Judge(1, 3, now) == OnlineExtras::Shield::Hit::kAllowed);
	CHECK((shield.Expired(now + 3min) == std::vector<std::uint32_t>{ 2 }));
	CHECK(shield.Expired(now + 3min).empty());
}

TEST("online extras: the status file names the players, the leaderboard's top and the events, as JSON")
{
	OnlineExtras::Leaderboard board;
	board.Kill(1, "Nora \"the\" Survivor");
	OnlineExtras::Events events{ { { "World boss", "", -1, 20, 0, 30, { "Concord" } } } };
	const auto json = OnlineExtras::StatusJson("0.4.7", 6, { { "Nora", 12, true } }, board, events, At(1, 19, 0));
	CHECK(json.find("\"version\": \"0.4.7\"") != std::string::npos);
	CHECK(json.find("\"playerCount\": 1") != std::string::npos);
	CHECK(json.find("{ \"name\": \"Nora\", \"level\": 12, \"shielded\": true }") != std::string::npos);
	CHECK(json.find("{ \"name\": \"Nora \\\"the\\\" Survivor\", \"value\": 1 }") != std::string::npos);
	CHECK(json.find(std::format("\"nextStart\": {}", At(1, 20, 0).unix)) != std::string::npos);
	CHECK(json.find("\"live\": false") != std::string::npos);
}

TEST("online extras: in a running server, ! commands are answered to the caller alone and never passed on")
{
	Server::Options options;
	options.events = OnlineExtras::DefaultEvents();
	Fixture f{ options };
	JoinAs(f, 1, "Alice", 0xA11CE);
	JoinAs(f, 2, "Bob", 0xB0B);
	Clear(f, { 1, 2 });
	f.fake->Deliver(1, Protocol::Encode(Protocol::ChatLine{ 0, "!events" }, MT::kOnlineChat));
	f.fake->Deliver(1, Protocol::Encode(Protocol::ChatLine{ 0, "!me" }, MT::kOnlineChat));
	const auto alice = ServerLines(Received(f, 1));
	CHECK(AnyHas(alice, "World boss: daily at 20:00"));
	CHECK(AnyHas(alice, "Weekly raid: Saturdays at 21:00"));
	CHECK(AnyHas(alice, "[You] 0 kills"));
	CHECK(Count(Received(f, 2), MT::kChatRelay) == 0);
	// An ordinary line still goes to everyone, and a /stats line's caps reach the leaderboard.
	f.fake->Deliver(2, Protocol::Encode(Protocol::ChatLine{ 0, "[Stats] level 3, 250 caps, 0 kills this session" }, MT::kOnlineChat));
	CHECK(Count(Received(f, 1), MT::kChatRelay) == 1);
	f.fake->Deliver(1, Protocol::Encode(Protocol::ChatLine{ 0, "!top caps" }, MT::kOnlineChat));
	CHECK(AnyHas(ServerLines(Received(f, 1)), "1. Bob (250)"));
	// The game's own caps report ("!caps N", every few minutes) is answered to nobody and counts.
	Clear(f, { 1, 2 });
	f.fake->Deliver(2, Protocol::Encode(Protocol::ChatLine{ 0, "!caps 900" }, MT::kOnlineChat));
	CHECK(Count(Received(f, 2), MT::kChatRelay) == 0);
	CHECK(Count(Received(f, 1), MT::kChatRelay) == 0);
	f.fake->Deliver(1, Protocol::Encode(Protocol::ChatLine{ 0, "!top caps" }, MT::kOnlineChat));
	CHECK(AnyHas(ServerLines(Received(f, 1)), "1. Bob (900)"));
	CHECK(!AnyHas(ServerLines(Received(f, 1)), "!caps"));
}

TEST("online extras: in a running server, spawn protection drops a hit on a joiner, and the leaderboard file is kept")
{
	TempSessionFile board;
	{
		Server::Options options;
		options.friendlyFire = true;
		options.spawnShield = true;
		options.leaderboardFile = board.path.string();
		Fixture    f{ options };
		const auto alice = JoinAs(f, 1, "Alice", 0xA11CE);
		const auto bob = JoinAs(f, 2, "Bob", 0xB0B);
		CHECK(AnyHas(ServerLines(Received(f, 2)), "can't hurt you for 10 minutes"));
		Together(f, { 1, 2 });
		Clear(f, { 1, 2 });
		f.fake->Deliver(1, Protocol::Encode(Protocol::PlayerHit{ bob, 10.0f, true, 0 }, MT::kPlayerHit));
		CHECK(Count(Received(f, 2), MT::kPlayerDamaged) == 0);
		CHECK(AnyHas(ServerLines(Received(f, 1)), "Bob has spawn protection"));
		// Out of it (11 minutes on; Alice's own shield gave way when she attacked anyway), the hit lands.
		f.Advance(std::chrono::minutes(11));
		Together(f, { 1, 2 });
		Clear(f, { 1, 2 });
		f.fake->Deliver(1, Protocol::Encode(Protocol::PlayerHit{ bob, 10.0f, true, 0 }, MT::kPlayerHit));
		const auto damage = Decoded(Received(f, 2), MT::kPlayerDamaged, Protocol::DecodePlayerHit);
		REQUIRE(damage.size() == 1);
		CHECK(damage[0].playerId == alice);
	}
	// Stopped: the leaderboard was written, Alice and Bob each with one join.
	std::ifstream      in(board.path);
	std::ostringstream text;
	text << in.rdbuf();
	OnlineExtras::Leaderboard read;
	read.Load(text.str());
	CHECK(read.Size() == 2);
	REQUIRE(read.Find(0xB0B));
	CHECK(read.Find(0xB0B)->joins == 1);
}

TEST("web port: only GET /status and a POST /crash with a length in bounds are taken; a report keeps printable text only")
{
	using Kind = WebPort::Request::Kind;
	CHECK(WebPort::Parse("GET /status HTTP/1.1\r\nHost: x").kind == Kind::kIncomplete);
	CHECK(WebPort::Parse("GET /status HTTP/1.1\r\nHost: x\r\n\r\n").kind == Kind::kStatus);
	CHECK(WebPort::Parse("GET /status.json?t=5 HTTP/1.1\r\n\r\n").kind == Kind::kStatus);
	CHECK(WebPort::Parse("OPTIONS /crash HTTP/1.1\r\n\r\n").kind == Kind::kOptions);
	CHECK(WebPort::Parse("GET /../../etc/passwd HTTP/1.1\r\n\r\n").error == 404);
	CHECK(WebPort::Parse("POST /status HTTP/1.1\r\n\r\n").error == 405);
	CHECK(WebPort::Parse("GET /crash HTTP/1.1\r\n\r\n").error == 405);
	CHECK(WebPort::Parse("POST /crash HTTP/1.1\r\n\r\n").error == 411);
	CHECK(WebPort::Parse("POST /crash HTTP/1.1\r\nContent-Length: 99999999\r\n\r\n").error == 413);
	CHECK(WebPort::Parse("POST /crash HTTP/1.1\r\ncontent-length: 1x\r\n\r\n").error == 400);
	CHECK(WebPort::Parse("garbage\r\n\r\n").error == 400);
	CHECK(WebPort::Parse(std::string(WebPort::MAX_HEADER + 1, 'a')).error == 431);
	const auto crash = WebPort::Parse("POST /crash HTTP/1.1\r\nHost: x\r\nContent-Length: 12\r\n\r\nhello");
	CHECK(crash.kind == Kind::kCrash);
	CHECK(crash.contentLength == 12u);
	CHECK(crash.bodyStart == 53u);
	CHECK(WebPort::CleanReport("ok\r\n\ttab\x01x\xFF") == "ok\r\n\ttab?x?");
}

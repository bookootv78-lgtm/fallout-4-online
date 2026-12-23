// Fallout 4 Online: the world's news in chat (common/ChatEvents.h): the kinds and the words a player turns them off
// by, the kind of an older server line, the restart's warnings, and a running server saying who joined and left, who
// reached a level and who went down.

#include "ServerFixture.h"

#include "ChatChannels.h"
#include "ChatEvents.h"

using namespace TestServer;
using namespace std::chrono_literals;
using ChatEvents::Kind;

namespace
{
	// The event lines a game was sent, as (kind, text).
	std::vector<std::pair<Kind, std::string>> Events(Fixture& a_f, PeerId a_peer)
	{
		std::vector<std::pair<Kind, std::string>> out;
		for (const auto& line : Decoded(Received(a_f, a_peer), MT::kChatTagged, [](auto a_data) { return Protocol::DecodeChatTagged(a_data); })) {
			if (ChatChannels::FromWire(line.channel) == ChatChannels::Channel::kEvent) {
				CHECK(line.playerId == 0);
				out.emplace_back(ChatEvents::FromWire(line.kind), line.text);
			}
		}
		return out;
	}

	void Status(Fixture& a_f, PeerId a_peer, std::uint16_t a_level, std::uint8_t a_health = 100, bool a_downed = false)
	{
		Protocol::PlayerStatus status;
		status.health = a_health;
		status.level = a_level;
		status.downed = a_downed;
		a_f.Advance(200ms);  // the server answers ten heartbeats in each second of its clock
		a_f.fake->Deliver(a_peer, Protocol::Encode(status, MT::kReportStatus));
		Sync(a_f, a_peer);
	}

	using Lines = std::vector<std::pair<Kind, std::string>>;
}

TEST("chat events: each kind has a word and a bit of its own; a restart warning has neither and is never left out")
{
	std::uint32_t seen = 0;
	for (const auto& entry : ChatEvents::WORDS) {
		CHECK((ChatEvents::KindOfWord(entry.word) == std::optional{ entry.kind }));
		CHECK(ChatEvents::WordOf(entry.kind) == entry.word);
		const auto bit = ChatEvents::Bit(entry.kind);
		CHECK(std::has_single_bit(bit));
		CHECK((seen & bit) == 0);
		seen |= bit;
		CHECK(ChatEvents::Hidden(bit, entry.kind));
		CHECK(!ChatEvents::Hidden(~bit, entry.kind));
	}
	CHECK(seen == ChatEvents::AllBits());
	CHECK(ChatEvents::WORDS.size() == static_cast<std::size_t>(ChatEvents::LAST) - 1);  // every kind but none and restart
	CHECK(ChatEvents::Bit(Kind::kRestart) == 0);
	CHECK(ChatEvents::Bit(Kind::kNone) == 0);
	CHECK(!ChatEvents::Hidden(0xFFFFFFFF, Kind::kRestart));
	CHECK(!ChatEvents::Hidden(0xFFFFFFFF, Kind::kNone));
	CHECK(!ChatEvents::KindOfWord("restart"));
	CHECK(!ChatEvents::KindOfWord(""));
	// The wire's numbers stay what they are; one a newer server sends is no kind, so it shows.
	CHECK(static_cast<int>(Kind::kJoin) == 1);
	CHECK(static_cast<int>(Kind::kRestart) == 12);
	CHECK(ChatEvents::FromWire(12) == Kind::kRestart);
	CHECK(ChatEvents::FromWire(13) == Kind::kNone);
	// What the ini's comment says each is worth.
	CHECK(ChatEvents::Bit(Kind::kJoin) == 2);
	CHECK(ChatEvents::Bit(Kind::kDeath) == 16);
	CHECK(ChatEvents::Bit(Kind::kSeason) == 2048);
}

TEST("chat events: the server's older lines are told by how they start, and an answer is no news")
{
	using ChatEvents::KindOfLine;
	CHECK(KindOfLine("[Event] Raider Rush starts in 5 minutes. Type !events for details.") == Kind::kWorld);
	CHECK(KindOfLine("[Season] Winter Feast is on now.") == Kind::kSeason);
	CHECK(KindOfLine("[News] The chat box has tabs.") == Kind::kNews);
	CHECK(KindOfLine("[Daily] Day 2 in a row: 60 caps for logging in! Come back tomorrow for 70.") == Kind::kDaily);
	CHECK(KindOfLine("[Board] Job done: 10 kills. 50 caps paid!") == Kind::kBoard);
	CHECK(KindOfLine("amy is WANTED for attacking bob, who wasn't fighting back. Players with PvP on can hit them at full damage.") == Kind::kBounty);
	CHECK(KindOfLine("bob brought down the wanted player amy.") == Kind::kBounty);
	CHECK(KindOfLine("[Mail] From amy (just now): hello") == Kind::kNone);
	CHECK(KindOfLine("[Shield] Your spawn protection has ended. Stay safe out there.") == Kind::kNone);
	CHECK(KindOfLine("You left the party.") == Kind::kNone);
	CHECK(KindOfLine("the [Event] is on") == Kind::kNone);
	CHECK(KindOfLine("") == Kind::kNone);
}

TEST("chat events: the lines, and which kill counts are worth one")
{
	CHECK(ChatEvents::Joined("amy", 3) == "amy joined (3 online).");
	CHECK(ChatEvents::Left("amy", 2) == "amy left (2 online).");
	CHECK(ChatEvents::Levelled("amy", 12) == "amy reached level 12!");
	CHECK(ChatEvents::Down("amy") == "amy went down.");
	CHECK(ChatEvents::Down("amy", "bob") == "amy was brought down by bob.");
	CHECK(ChatEvents::Kills("amy", 100) == "amy has 100 kills on this server.");
	CHECK(ChatEvents::Legendary("amy", 30) == "amy killed a legendary enemy (level 30).");
	CHECK(ChatEvents::Legendary("amy", 0) == "amy killed a legendary enemy.");
	CHECK(ChatEvents::Leads("amy", ChatEvents::BoardName(0)) == "amy now leads the board for kills.");
	CHECK(ChatEvents::BoardName(3) == "event wins");
	CHECK(ChatEvents::Settlement(1) == "A settlement was taken: 1 now belongs to this world.");
	CHECK(ChatEvents::Settlement(4) == "A settlement was taken: 4 now belong to this world.");
	std::vector<std::uint64_t> worth;
	for (std::uint64_t kills = 1; kills <= 350; ++kills) {
		if (ChatEvents::KillMilestone(kills)) {
			worth.push_back(kills);
		}
	}
	CHECK((worth == std::vector<std::uint64_t>{ 10, 25, 50, 100, 200, 300 }));
}

TEST("chat events: a restart is warned of once at each mark, the nearest only when a look skipped some")
{
	using ChatEvents::RestartDue;
	using Said = std::vector<std::string>;
	// Second by second from 31 minutes: one line at each mark, and the last at half a minute.
	Said all;
	for (long long left = 31 * 60; left >= -5; --left) {
		for (auto& line : RestartDue(left + 1, left)) {
			all.push_back(std::move(line));
		}
	}
	CHECK((all == Said{ ChatEvents::Restart(30), ChatEvents::Restart(15), ChatEvents::Restart(10), ChatEvents::Restart(5), ChatEvents::Restart(2), ChatEvents::Restart(1),
					  ChatEvents::RestartNow() }));
	CHECK(ChatEvents::Restart(1) == "The server restarts in 1 minute. Get somewhere safe.");
	CHECK(ChatEvents::Restart(5) == "The server restarts in 5 minutes. Get somewhere safe.");
	// "restart 5" typed: the first look says 5 minutes at once, and no mark above it.
	CHECK((RestartDue(5 * 60 + 1, 5 * 60) == Said{ ChatEvents::Restart(5) }));
	// A look that came late says the nearest mark only.
	CHECK((RestartDue(16 * 60, 4 * 60) == Said{ ChatEvents::Restart(5) }));
	CHECK((RestartDue(16 * 60, 20) == Said{ ChatEvents::RestartNow() }));
	// Nothing between marks, and nothing once it is past.
	CHECK(RestartDue(14 * 60, 13 * 60).empty());
	CHECK(RestartDue(20, 10).empty());
	CHECK(RestartDue(10, -5).empty());
}

TEST("chat events server: the others are told who joined and left, a level gained and a fall, each once")
{
	Fixture f;
	JoinAs(f, 1, "Alice", 0xA11CE);
	Clear(f, { 1 });
	JoinAs(f, 2, "Bob", 0xB0B);
	CHECK((Events(f, 1) == Lines{ { Kind::kJoin, "Bob joined (2 online)." } }));
	CHECK(Events(f, 2).empty());  // not to the one who joined

	// The first status is where they are, not news; a level more is.
	Status(f, 2, 7);
	CHECK(Events(f, 1).empty());
	Status(f, 2, 8);
	CHECK((Events(f, 1) == Lines{ { Kind::kLevel, "Bob reached level 8!" } }));
	CHECK((Events(f, 2) == Lines{ { Kind::kLevel, "Bob reached level 8!" } }));
	Status(f, 2, 8);
	Status(f, 2, 7);  // a load of an older save is no news
	CHECK(Events(f, 1).empty());
	Clear(f, { 2 });

	// Down: said once. Getting up and falling again within half a minute is the same fall.
	Status(f, 2, 7, 0, true);
	CHECK((Events(f, 1) == Lines{ { Kind::kDeath, "Bob went down." } }));
	Status(f, 2, 7, 0, false);  // dead after the down
	Status(f, 2, 7, 100);
	Status(f, 2, 7, 0, true);
	CHECK(Events(f, 1).empty());
	f.Advance(31s);
	Status(f, 2, 7, 100);
	Status(f, 2, 7, 0);
	CHECK((Events(f, 1) == Lines{ { Kind::kDeath, "Bob went down." } }));
	Clear(f, { 1, 2 });

	f.fake->Drop(2);
	std::vector<std::vector<std::uint8_t>> got;
	REQUIRE(Await(f, 1, MT::kChatTagged, got));
	const auto left = Decoded(got, MT::kChatTagged, [](auto a_data) { return Protocol::DecodeChatTagged(a_data); });
	REQUIRE(left.size() == 1);
	CHECK(left[0].text == "Bob left (1 online).");
	CHECK(ChatEvents::FromWire(left[0].kind) == Kind::kJoin);
}

TEST("chat events server: the kill of an NPC its runner rolled legendary is news, a plain one's is not, and one player's such lines are ten seconds apart")
{
	Fixture f;
	JoinAs(f, 1, "Alice", 0xA11CE);
	JoinAs(f, 2, "Bob", 0xB0B);
	Status(f, 1, 30);  // a game claims NPCs once the server knows where its player is
	Clear(f, { 1, 2 });
	const auto kill = [&](std::uint32_t a_ref, std::uint8_t a_flags) {
		Protocol::NpcIdentity roll{ .refId = a_ref, .originalBase = 0x00020593, .level = 30, .flags = a_flags, .mask = 1 };
		roll.templates[0] = 0x00020594;
		f.Advance(200ms);
		f.fake->Deliver(1, Protocol::Encode(std::vector<Protocol::ActorClaim>{ { a_ref, Protocol::ClaimReason::kUnowned } }));
		f.fake->Deliver(1, Protocol::Encode(roll, MT::kReportNpcIdentity));
		f.fake->Deliver(1, Protocol::Encode(Protocol::ActorDeath{ .refId = a_ref, .killed = true }, MT::kReportDeath));
		Sync(f, 1);
		Sync(f, 2);
	};
	// The kill lines alone: who leads the board is news of its own, said when the server next looks.
	const auto kills = [&] {
		auto lines = Events(f, 2);
		std::erase_if(lines, [](const auto& a_line) { return a_line.first != Kind::kKill; });
		return lines;
	};
	kill(0x0001F0B1, 0);
	CHECK(kills().empty());
	kill(0x0001F0B2, Protocol::NpcIdentity::kLegendary);
	CHECK((kills() == Lines{ { Kind::kKill, "Alice killed a legendary enemy (level 30)." } }));
	kill(0x0001F0B3, Protocol::NpcIdentity::kLegendary);
	CHECK(kills().empty());
	f.Advance(11s);
	kill(0x0001F0B4, Protocol::NpcIdentity::kLegendary);
	CHECK((kills() == Lines{ { Kind::kKill, "Alice killed a legendary enemy (level 30)." } }));
}

TEST("chat events server: the console's restart warns everyone on the announcement channel, and restart off stops it")
{
	Fixture f;
	JoinAs(f, 1, "Alice", 0xA11CE);
	Clear(f, { 1 });
	f.server.Console("restart 5");
	REQUIRE(f.LoggedSoon("warning of a restart in 5 minutes"));
	f.Advance(2s);
	std::vector<std::vector<std::uint8_t>> got;
	REQUIRE(Await(f, 1, MT::kChatTagged, got));
	auto said = Decoded(got, MT::kChatTagged, [](auto a_data) { return Protocol::DecodeChatTagged(a_data); });
	REQUIRE(said.size() == 1);
	CHECK(said[0].text == ChatEvents::Restart(5));
	CHECK(ChatChannels::FromWire(said[0].channel) == ChatChannels::Channel::kAnnounce);
	CHECK(ChatEvents::FromWire(said[0].kind) == Kind::kRestart);

	f.server.Console("restart off");
	REQUIRE(f.LoggedSoon("no restart warnings"));
	Clear(f, { 1 });
	f.Advance(4min);
	Sync(f, 1);
	CHECK(Count(Received(f, 1), MT::kChatTagged) == 0);
}

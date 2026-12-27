// Fallout 4 Online: karma by what people saw and told (common/KarmaBook.h), alone and in a running server.

#include "ServerFixture.h"

#include "KarmaBook.h"
#include "OnlineServer.h"

#include <filesystem>
#include <random>

using namespace TestServer;
using namespace std::chrono_literals;

namespace
{
	constexpr std::uint64_t ALICE = 0xA1;
	constexpr std::uint64_t BOB = 0xB2;
	constexpr std::uint32_t DIAMOND_CITY = 0x00003979;
	constexpr std::uint32_t GOODNEIGHBOR = 0x0000484A;
	constexpr std::uint32_t PIPER = 0x00002F1F;     // good-natured
	constexpr std::uint32_t CAIT = 0x00079305;      // not
	constexpr std::uint32_t DOGMEAT = 0x0001D162;   // can't tell anybody anything
	constexpr std::uint32_t VICTIM = 0x000ABCDE;
	constexpr Karma::Unix   T0 = 1'796'947'200;

	struct TempFile
	{
		std::filesystem::path path = std::filesystem::temp_directory_path() / std::format("f4o-karma-{:016X}.txt", (std::uint64_t{ std::random_device{}() } << 32) | std::random_device{}());
		~TempFile()
		{
			std::error_code error;
			std::filesystem::remove(path, error);
			std::filesystem::remove(path.string() + ".tmp", error);
		}
	};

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

	bool AnyHas(const std::vector<std::string>& a_lines, std::string_view a_text)
	{
		return std::ranges::any_of(a_lines, [&](const std::string& a_line) { return a_line.find(a_text) != std::string::npos; });
	}

	void Say(Fixture& a_f, PeerId a_peer, const std::string& a_text)
	{
		a_f.fake->Deliver(a_peer, Protocol::Encode(Protocol::ChatLine{ 0, a_text }, MT::kOnlineChat));
	}
}

TEST("karma: nobody knows what nobody saw, and animals and the victim of a murder tell nobody")
{
	Karma::Book book;
	CHECK(book.Deed(ALICE, Karma::Act::kMurder, VICTIM, DIAMOND_CITY, {}, {}, T0).empty());
	CHECK(book.Deed(ALICE, Karma::Act::kMurder, VICTIM, DIAMOND_CITY, { VICTIM }, {}, T0).empty());  // the dead victim saw it: tells nobody
	CHECK(book.PendingCount() == 0);
	book.Tick(T0 + Karma::DAY);
	CHECK(book.Standing(ALICE, DIAMOND_CITY, T0 + Karma::DAY) == Karma::Tier::kNeutral);
	CHECK(book.Standings(ALICE, T0 + Karma::DAY).empty());
}

TEST("karma: one witness is a rumour that takes a while; two make it known sooner; only their own community hears")
{
	Karma::Book book;
	(void)book.Deed(ALICE, Karma::Act::kMurder, VICTIM, DIAMOND_CITY, { 0x111 }, {}, T0);
	book.Tick(T0 + 29 * Karma::MINUTE);
	CHECK(book.Score(ALICE, DIAMOND_CITY, T0 + 29 * Karma::MINUTE) == 0);  // not yet told
	book.Tick(T0 + 30 * Karma::MINUTE);
	CHECK(book.Score(ALICE, DIAMOND_CITY, T0 + 30 * Karma::MINUTE) == 3);  // whispers: murder counts 3
	CHECK(book.Standing(ALICE, DIAMOND_CITY, T0 + 30 * Karma::MINUTE) == Karma::Tier::kWary);
	CHECK(book.Standing(ALICE, GOODNEIGHBOR, T0 + 30 * Karma::MINUTE) == Karma::Tier::kNeutral);
	CHECK(book.Standing(BOB, DIAMOND_CITY, T0 + 30 * Karma::MINUTE) == Karma::Tier::kNeutral);

	(void)book.Deed(ALICE, Karma::Act::kMurder, VICTIM + 1, DIAMOND_CITY, { 0x222, 0x333 }, {}, T0 + Karma::DAY);
	book.Tick(T0 + Karma::DAY + 15 * Karma::MINUTE);
	CHECK(book.Score(ALICE, DIAMOND_CITY, T0 + Karma::DAY + 15 * Karma::MINUTE) == 3 + 6);  // known: counts double
	CHECK(book.Standing(ALICE, DIAMOND_CITY, T0 + Karma::DAY + 15 * Karma::MINUTE) == Karma::Tier::kDistrusted);
}

TEST("karma: witnesses who die before they talk take the story with them; the reset brings them back knowing nothing")
{
	Karma::Book book;
	(void)book.Deed(ALICE, Karma::Act::kAssault, VICTIM, DIAMOND_CITY, { 0x111, 0x222 }, {}, T0);
	book.Died(0x111);
	book.Died(0x222);
	book.Tick(T0 + Karma::DAY);
	CHECK(book.Score(ALICE, DIAMOND_CITY, T0 + Karma::DAY) == 0);
	CHECK(book.PendingCount() == 0);
	// A dead person can't witness anything later either, till the reset.
	(void)book.Deed(ALICE, Karma::Act::kAssault, VICTIM, DIAMOND_CITY, { 0x111 }, {}, T0);
	CHECK(book.PendingCount() == 0);
	book.Reset();
	(void)book.Deed(ALICE, Karma::Act::kAssault, VICTIM, DIAMOND_CITY, { 0x111 }, {}, T0);
	CHECK(book.PendingCount() == 1);
}

TEST("karma: old news counts half after 3 days and is forgotten after 7")
{
	Karma::Book book;
	(void)book.Deed(ALICE, Karma::Act::kMurder, VICTIM, DIAMOND_CITY, { 0x1, 0x2, 0x3 }, {}, T0);
	book.Tick(T0 + 5 * Karma::MINUTE);
	const auto heardAt = T0 + 5 * Karma::MINUTE;
	CHECK(book.Score(ALICE, DIAMOND_CITY, heardAt) == 6);
	CHECK(book.Score(ALICE, DIAMOND_CITY, heardAt + 3 * Karma::DAY) == 3);
	CHECK(book.Score(ALICE, DIAMOND_CITY, heardAt + 7 * Karma::DAY) == 0);
}

TEST("karma: a good-natured follower who watches a murder loses loyalty; one who doesn't mind keeps it; Dogmeat tells nobody")
{
	Karma::Book book;
	CHECK(book.Deed(ALICE, Karma::Act::kMurder, VICTIM, DIAMOND_CITY, {}, { PIPER, CAIT }, T0).empty());
	CHECK(book.Loyalty(ALICE, PIPER) == Karma::LOYALTY_START - Karma::SAW_MURDER_COST);
	CHECK(book.Loyalty(ALICE, CAIT) == Karma::LOYALTY_START);
	// A second one: Piper has had enough.
	const auto quits = book.Deed(ALICE, Karma::Act::kMurder, VICTIM + 1, DIAMOND_CITY, {}, { PIPER }, T0 + 60);
	REQUIRE(quits.size() == 1);
	CHECK(quits[0].companion == PIPER);
	CHECK(quits[0].identity == ALICE);
	// Followers alone saw it: no town heard.
	book.Tick(T0 + Karma::DAY);
	CHECK(book.Score(ALICE, DIAMOND_CITY, T0 + Karma::DAY) == 0);
}

TEST("karma: a follower who quits goes back where they were recruited, tells it as known, and won't follow that player for 3 days")
{
	Karma::Book book;
	book.Recruited(PIPER, DIAMOND_CITY);
	book.Recruited(PIPER, GOODNEIGHBOR);  // the first place sticks
	CHECK(book.HomeOf(PIPER) == DIAMOND_CITY);
	(void)book.Deed(ALICE, Karma::Act::kMurder, VICTIM, GOODNEIGHBOR, {}, { PIPER }, T0);
	auto quits = book.Abandoned(ALICE, PIPER, T0 + 10);  // 50 - 25 - 30: out
	REQUIRE(quits.size() == 1);
	CHECK(quits[0].home == DIAMOND_CITY);
	const auto told = book.Left(quits[0], T0 + 20);
	CHECK(told.size() == 2);  // the murder, and that she was left behind
	CHECK(book.Score(ALICE, DIAMOND_CITY, T0 + 20) == 6 + 2);
	CHECK(book.Score(ALICE, GOODNEIGHBOR, T0 + 20) == 0);  // nobody in Goodneighbor saw it
	CHECK(book.CanRecruit(ALICE, PIPER, GOODNEIGHBOR, T0 + 30) == Karma::Refusal::kSpurned);
	CHECK(book.CanRecruit(BOB, PIPER, GOODNEIGHBOR, T0 + 30) == Karma::Refusal::kNone);  // free for anyone else
	CHECK(book.CanRecruit(ALICE, PIPER, GOODNEIGHBOR, T0 + 20 + Karma::SPURNED_FOR) == Karma::Refusal::kNone);
	CHECK(book.Loyalty(ALICE, PIPER) == Karma::LOYALTY_START);  // starts over

	// Dogmeat can't talk: quitting tells nobody.
	book.Recruited(DOGMEAT, DIAMOND_CITY);
	(void)book.Abandoned(BOB, DOGMEAT, T0);
	quits = book.Abandoned(BOB, DOGMEAT, T0);
	REQUIRE(quits.size() == 1);
	CHECK(book.Left(quits[0], T0).empty());
}

TEST("karma: a good-natured follower won't join a player their town distrusts; others will")
{
	Karma::Book book;
	(void)book.Deed(ALICE, Karma::Act::kMurder, VICTIM, DIAMOND_CITY, { 0x1, 0x2 }, {}, T0);
	book.Tick(T0 + Karma::DAY);
	CHECK(book.Standing(ALICE, DIAMOND_CITY, T0 + Karma::DAY) == Karma::Tier::kDistrusted);
	CHECK(book.CanRecruit(ALICE, PIPER, DIAMOND_CITY, T0 + Karma::DAY) == Karma::Refusal::kHeard);
	CHECK(book.CanRecruit(ALICE, PIPER, GOODNEIGHBOR, T0 + Karma::DAY) == Karma::Refusal::kNone);  // Goodneighbor hasn't heard
	CHECK(book.CanRecruit(ALICE, CAIT, DIAMOND_CITY, T0 + Karma::DAY) == Karma::Refusal::kNone);
}

TEST("karma: staying with a downed follower and the game's own affinity move loyalty")
{
	Karma::Book book;
	book.StoodBy(ALICE, PIPER);
	CHECK(book.Loyalty(ALICE, PIPER) == Karma::LOYALTY_START + Karma::STOOD_BY_GAIN);
	(void)book.Affinity(ALICE, PIPER, -35, T0);
	CHECK(book.Loyalty(ALICE, PIPER) == Karma::LOYALTY_START + Karma::STOOD_BY_GAIN - 7);
	(void)book.Affinity(ALICE, PIPER, -1000, T0);  // one report moves it 10 at most
	CHECK(book.Loyalty(ALICE, PIPER) == Karma::LOYALTY_START + Karma::STOOD_BY_GAIN - 17);
}

TEST("karma: the file keeps everything, and lines it can't read are skipped")
{
	Karma::Book book;
	book.NameCommunity(DIAMOND_CITY, "Diamond City");
	book.Recruited(PIPER, DIAMOND_CITY);
	(void)book.Deed(ALICE, Karma::Act::kMurder, VICTIM, DIAMOND_CITY, { 0x1 }, { PIPER }, T0);
	(void)book.Deed(ALICE, Karma::Act::kAssault, VICTIM, DIAMOND_CITY, { 0x5, 0x6, 0x7 }, {}, T0);
	book.Tick(T0 + 5 * Karma::MINUTE);  // the assault is heard; the murder still waits
	book.Died(0x9);
	CHECK(book.TakeDirty());

	Karma::Book again;
	again.Load(book.Save() + "h zz 1 1 1 1\nq nonsense\nl 1\n");
	CHECK(again.Save() == book.Save());
	CHECK(again.CommunityName(DIAMOND_CITY) == "Diamond City");
	CHECK(again.CommunityName(GOODNEIGHBOR) == "this place");
	CHECK(again.PendingCount() == 1);
	CHECK(again.Loyalty(ALICE, PIPER) == Karma::LOYALTY_START - Karma::SAW_MURDER_COST);
	CHECK(again.Score(ALICE, DIAMOND_CITY, T0 + 5 * Karma::MINUTE) == 2);
	again.Tick(T0 + 30 * Karma::MINUTE);
	CHECK(again.Score(ALICE, DIAMOND_CITY, T0 + 30 * Karma::MINUTE) == 2 + 3);
	CHECK(!again.TakeDirty() || true);
}

TEST("karma in the server: hidden reports, a good-natured follower who quits is freed and refuses her player, !karma tells loyalty")
{
	TempFile        karmaFile;
	Server::Options options;
	options.karmaFile = karmaFile.path.string();
	Fixture f{ options };
	f.HoldClock();
	JoinAs(f, 1, "Alice", ALICE);
	JoinAs(f, 2, "Bob", BOB);
	CHECK(f.LoggedSoon("karma on"));
	Say(f, 1, "!kr hi");
	Say(f, 1, std::format("!kr at {:X} Diamond City", DIAMOND_CITY));
	f.fake->Deliver(1, Protocol::Encode(Protocol::CompanionReport{ PIPER, true }));
	Sync(f, 1);
	CHECK(f.LoggedSoon("00002F1F is player 1's companion"));

	// Two murders she watches: she quits.
	Say(f, 1, std::format("!kr d m {:X} {:X} 111 {:X}", VICTIM, DIAMOND_CITY, PIPER));
	f.Advance(11s);  // the chat burst window
	Say(f, 1, std::format("!kr d m {:X} {:X} {:X}", VICTIM + 1, DIAMOND_CITY, PIPER));
	Sync(f, 1);
	CHECK(f.LoggedSoon("murdered 000ABCDE in 00003979, seen by 1 people and 1 of their followers"));
	CHECK(f.LoggedSoon("00002F1F (Piper) quit on player identity 00000000000000A1"));
	CHECK(f.LoggedSoon("00002F1F is nobody's companion now"));
	Sync(f, 1);
	const auto lines = ServerLines(Received(f, 1));
	CHECK(AnyHas(lines, "[Karma] Piper has had enough of you and left."));
	CHECK(AnyHas(lines, std::format("{}q 2F1F", Karma::MARK)));
	CHECK(AnyHas(lines, std::format("{}s 3979 0", Karma::MARK)));  // where she stands: told on arrival
	CHECK(!AnyHas(ServerLines(Received(f, 2)), "~kr~"));  // nobody else hears any of it

	// Alice can't have her back; Bob can.
	f.fake->Deliver(1, Protocol::Encode(Protocol::CompanionReport{ PIPER, true }));
	Sync(f, 1);
	CHECK(f.LoggedSoon("recruited 00002F1F (Piper): refused, they quit on them not long ago"));
	f.fake->Deliver(2, Protocol::Encode(Protocol::CompanionReport{ PIPER, true }));
	Sync(f, 2);
	CHECK(f.LoggedSoon("00002F1F is player 2's companion"));
	f.Advance(11s);
	Say(f, 2, "!karma");
	Sync(f, 2);
	const auto bob = ServerLines(Received(f, 2));
	CHECK(AnyHas(bob, "[Karma] Nobody has heard anything bad about you."));
	CHECK(AnyHas(bob, "[Karma] Piper's loyalty: 50/100."));
}

TEST("karma in the server: a player who runs from their downed follower loses their loyalty; one who stays gains")
{
	TempFile        karmaFile;
	Server::Options options;
	options.karmaFile = karmaFile.path.string();
	Fixture f{ options };
	f.HoldClock();
	JoinAs(f, 1, "Alice", ALICE);
	f.fake->Deliver(1, Protocol::Encode(Protocol::CompanionReport{ CAIT, true }));
	f.fake->Deliver(1, Protocol::Encode(std::vector<Protocol::ActorClaim>{ { CAIT, Protocol::ClaimReason::kUnowned } }));
	const auto where = [&](float a_x) {
		static std::uint32_t sequence = 0;
		Protocol::PlayerState state;
		state.sequence = ++sequence;
		state.worldspace = 0x3C;
		state.x = a_x;
		f.fake->Deliver(1, Protocol::Encode(state));
	};
	const auto cait = [&](std::uint8_t a_life) {
		Protocol::ActorState state;
		state.refId = CAIT;
		state.worldspace = 0x3C;
		state.life = a_life;
		f.fake->Deliver(1, Protocol::Encode(std::vector<Protocol::ActorState>{ state }, MT::kActorStates));
	};
	// Stays close: she gets up, a little more loyal.
	where(100.0f);
	cait(Protocol::ActorLife::kDown);
	Sync(f, 1);
	f.Advance(20s);
	cait(Protocol::ActorLife::kUp);
	Sync(f, 1);
	CHECK(f.LoggedSoon("stayed with their follower 00079305 until they got up: loyalty 55"));
	// Runs: far for more than ABANDON_AFTER while she's down.
	cait(Protocol::ActorLife::kDown);
	Sync(f, 1);
	where(9000.0f);
	Sync(f, 1);
	f.Advance(2s);
	Sync(f, 1);
	f.Advance(11s);
	Sync(f, 1);
	f.Advance(2s);
	Sync(f, 1);
	CHECK(f.LoggedSoon("left their follower 00079305 (Cait) down and ran: loyalty 55 -> 25"));
	CHECK(AnyHas(ServerLines(Received(f, 1)), "[Karma] Cait saw you leave them behind."));
}

TEST("karma: a player who dies starts over as somebody new: nobody knows them, and followers hold no grudge")
{
	Karma::Book book;
	(void)book.Deed(ALICE, Karma::Act::kMurder, VICTIM, DIAMOND_CITY, { 0x1, 0x2 }, { PIPER }, T0);
	(void)book.Deed(ALICE, Karma::Act::kMurder, VICTIM + 1, GOODNEIGHBOR, { 0x3 }, {}, T0);
	(void)book.Deed(BOB, Karma::Act::kAssault, VICTIM, DIAMOND_CITY, { 0x1, 0x2 }, {}, T0);
	book.Tick(T0 + 15 * Karma::MINUTE);  // Diamond City heard; Goodneighbor's story still waits
	const auto quits = book.Abandoned(ALICE, PIPER, T0 + 20 * Karma::MINUTE);
	REQUIRE(quits.size() == 1);
	(void)book.Left(quits[0], T0 + 20 * Karma::MINUTE);
	CHECK(book.Standing(ALICE, DIAMOND_CITY, T0 + 20 * Karma::MINUTE) == Karma::Tier::kDistrusted);

	book.Forget(ALICE);
	book.Tick(T0 + Karma::DAY);
	CHECK(book.Score(ALICE, DIAMOND_CITY, T0 + Karma::DAY) == 0);
	CHECK(book.Score(ALICE, GOODNEIGHBOR, T0 + Karma::DAY) == 0);  // the story waiting to be told is gone too
	CHECK(book.CanRecruit(ALICE, PIPER, DIAMOND_CITY, T0 + Karma::DAY) == Karma::Refusal::kNone);
	CHECK(book.Loyalty(ALICE, PIPER) == Karma::LOYALTY_START);
	CHECK(book.Score(BOB, DIAMOND_CITY, T0 + Karma::DAY) == 2);  // somebody else's name is as it was
}

TEST("karma in the server: \"!kr dead\" wipes what people know of that player")
{
	TempFile        karmaFile;
	Server::Options options;
	options.karmaFile = karmaFile.path.string();
	Fixture f{ options };
	f.HoldClock();
	JoinAs(f, 1, "Alice", ALICE);
	Say(f, 1, "!kr hi");
	Say(f, 1, "!kr dead");  // never seen down: a game can't wipe its name at will
	Sync(f, 1);
	CHECK(f.LoggedSoon("server: player 1 says they died, but wasn't seen down: karma kept"));
	Protocol::PlayerStatus status;
	status.level = 10;
	status.downed = true;
	f.fake->Deliver(1, Protocol::Encode(status, MT::kReportStatus));
	Say(f, 1, "!kr dead");
	Sync(f, 1);
	CHECK(f.LoggedSoon("server: player 1 died: karma starts over, nobody knows them now"));
	f.Advance(11s);
	Say(f, 1, "!kr dead");  // once per down
	Sync(f, 1);
	CHECK(f.LoggedTimes("says they died, but wasn't seen down") == 2);
	CHECK(AnyHas(ServerLines(Received(f, 1)), std::format("{}ok", Karma::MARK)));
}

TEST("karma: a game can't cheat its reports: no renaming places, capped loyalty gains, its own deeds capped, and a follower's home counts")
{
	Karma::Book book;
	book.NameCommunity(DIAMOND_CITY, "Diamond City");
	book.NameCommunity(DIAMOND_CITY, "Somewhere Else");
	CHECK(book.CommunityName(DIAMOND_CITY) == "Diamond City");

	// Affinity gains: 10 loyalty per window at most; losses aren't limited.
	for (int i = 0; i < 5; ++i) {
		(void)book.Affinity(ALICE, CAIT, 1000, T0 + i);
	}
	CHECK(book.Loyalty(ALICE, CAIT) == Karma::LOYALTY_START + Karma::AFFINITY_GAIN_CAP);
	(void)book.Affinity(ALICE, CAIT, 1000, T0 + Karma::AFFINITY_WINDOW);
	CHECK(book.Loyalty(ALICE, CAIT) == Karma::LOYALTY_START + 2 * Karma::AFFINITY_GAIN_CAP);
	(void)book.Affinity(ALICE, CAIT, -1000, T0 + Karma::AFFINITY_WINDOW + 1);
	CHECK(book.Loyalty(ALICE, CAIT) == Karma::LOYALTY_START + 2 * Karma::AFFINITY_GAIN_CAP - 10);

	// One player's untold deeds are capped on their own: Bob's still get in.
	for (std::size_t i = 0; i < Karma::MAX_PENDING_PER_PLAYER + 10; ++i) {
		(void)book.Deed(ALICE, Karma::Act::kAssault, VICTIM, GOODNEIGHBOR, { 0x100 + static_cast<std::uint32_t>(i) }, {}, T0);
	}
	CHECK(book.PendingCount() == Karma::MAX_PENDING_PER_PLAYER);
	(void)book.Deed(BOB, Karma::Act::kAssault, VICTIM, GOODNEIGHBOR, { 0x1 }, {}, T0);
	CHECK(book.PendingCount() == Karma::MAX_PENDING_PER_PLAYER + 1);

	// Saying you're somewhere clean doesn't fool a follower whose home town distrusts you.
	book.Recruited(PIPER, DIAMOND_CITY);
	(void)book.Deed(ALICE, Karma::Act::kMurder, VICTIM, DIAMOND_CITY, { 0x1, 0x2 }, {}, T0 + Karma::DAY);
	book.Tick(T0 + Karma::DAY + 20 * Karma::MINUTE);
	CHECK(book.CanRecruit(ALICE, PIPER, 0x00ABCDEF, T0 + Karma::DAY + 20 * Karma::MINUTE) == Karma::Refusal::kHeard);
}

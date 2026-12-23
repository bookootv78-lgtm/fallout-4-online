// Fallout 4 Online: what shows beside a player's name in chat (common/ChatBadges.h and kPlayerBadges): the name with
// its marks, the server's tag and title taken off the talk, each name's color, the message on the wire, and a running
// server telling of an admin, a clan's tag and a player looking for a group.

#include "ServerFixture.h"

#include "ChatBadges.h"
#include "OnlineSocial.h"

using namespace TestServer;

namespace
{
	auto Chat(std::string_view a_text) { return Protocol::Encode(Protocol::ChatLine{ 0, std::string{ a_text } }, MT::kChat); }

	std::vector<Protocol::PlayerBadges> Badges(Fixture& a_f, PeerId a_peer)
	{
		return Decoded(Received(a_f, a_peer), MT::kPlayerBadges, [](auto a_data) { return Protocol::DecodePlayerBadges(a_data); });
	}
}

TEST("chat badges: a name shows what is known of its player around it, and alone when nothing is")
{
	using ChatBadges::Badge;
	using ChatBadges::Decorate;
	CHECK(Decorate("amy", {}) == "amy");
	Badge badge;
	badge.level = 12;
	CHECK(Decorate("amy", badge) == "amy L12");
	badge.title = "Veteran";
	badge.tag = "BOS";
	CHECK(Decorate("amy", badge) == "[BOS] amy L12 (Veteran)");
	badge.party = true;
	badge.wanted = true;
	badge.lfg = true;
	badge.admin = true;  // an admin is told by their name's color, not by a mark
	CHECK(Decorate("amy", badge) == "[Wanted] [P] [BOS] amy L12 (Veteran) [LFG]");
	CHECK(Decorate("amy", badge, { "[Gesucht]", "[G]", "[Suche]", "St. " }) == "[Gesucht] [G] [BOS] amy St. 12 (Veteran) [Suche]");
	Badge level0;
	level0.level = 0;
	CHECK(Decorate("amy", level0) == "amy L0");
}

TEST("chat badges: the server's tag and title come off the talk only when they are that player's own")
{
	using ChatBadges::Strip;
	CHECK(Strip("[BOS] [Veteran] hello", "BOS", "Veteran") == "hello");
	CHECK(Strip("[Veteran] hello", "", "Veteran") == "hello");
	CHECK(Strip("[BOS] hello", "BOS", "") == "hello");
	CHECK(Strip("hello", "", "") == "hello");
	// As the server writes it, for any tag and title.
	CHECK(Strip(OnlineSocial::WithTitle("BOS", OnlineSocial::WithTitle("Legend", "/me waves")), "BOS", "Legend") == "/me waves");
	// What a player typed themselves stays: they have no such tag or title, or the line doesn't start as the server's would.
	CHECK(Strip("[Admin] hello", "", "") == "[Admin] hello");
	CHECK(Strip("[Admin] hello", "BOS", "") == "[Admin] hello");
	// Each comes off on its own: a title earned a moment ago may not be on the line yet.
	CHECK(Strip("[BOS] [Admin] hello", "BOS", "Veteran") == "[Admin] hello");
	CHECK(Strip("[BOS]hello", "BOS", "") == "[BOS]hello");
	CHECK(Strip("", "BOS", "Veteran") == "");
}

TEST("chat badges: a name has one color of its own, whatever its capitals, from a few that are nobody else's")
{
	using ChatBadges::NameColor;
	CHECK(NameColor("amy") == NameColor("AMY"));
	CHECK(NameColor("amy") == NameColor("amy"));
	std::set<std::uint32_t> used;
	for (const auto name : { "amy", "bob", "carol", "dave", "erin", "frank", "grace", "heidi", "ivan", "judy", "mallory", "niaj", "olivia", "peggy", "rupert", "sybil" }) {
		const auto color = NameColor(name);
		CHECK(std::ranges::count(ChatBadges::NAME_COLORS, color) == 1);
		used.insert(color);
	}
	CHECK(used.size() >= 5);  // sixteen names spread over the eight colors, not bunched on one or two
	for (const auto color : ChatBadges::NAME_COLORS) {
		CHECK(color != ChatBadges::GOLD);
		CHECK(std::ranges::count(ChatBadges::NAME_COLORS, color) == 1);
	}
}

TEST("chat badges: the message round trips, and a cut one, a padded one or one for nobody is refused")
{
	const Protocol::PlayerBadges badges{ 7, ChatBadges::kAdmin | ChatBadges::kLfg, "BOS", "Veteran" };
	const auto                   packet = Protocol::Encode(badges);
	CHECK(Protocol::PeekType(packet) == MT::kPlayerBadges);
	CHECK((Protocol::DecodePlayerBadges(packet) == std::optional{ badges }));
	auto cut = packet;
	cut.pop_back();
	CHECK(!Protocol::DecodePlayerBadges(cut));
	auto padded = packet;
	padded.push_back(0);
	CHECK(!Protocol::DecodePlayerBadges(padded));
	CHECK(!Protocol::DecodePlayerBadges(Protocol::Encode(Protocol::PlayerBadges{ 0, 1, "", "" })));
	CHECK(ChatBadges::MAX_TAG == Protocol::MAX_BADGE_TAG);
	CHECK(ChatBadges::MAX_TITLE == Protocol::MAX_BADGE_TITLE);
	// Every title the server gives, and any clan tag, fits.
	for (const auto& title : OnlineSocial::TITLES) {
		CHECK(title.name.size() <= Protocol::MAX_BADGE_TITLE);
	}
	CHECK(OnlineSocial::Clans::Tag("ABCD").size() <= Protocol::MAX_BADGE_TAG);
}

TEST("chat badges server: nothing is said of a player with nothing to show; !lfg and a clan's tag are told to everyone at once, and to a joiner")
{
	TempSessionFile file;
	Server::Options options;
	options.clansFile = file.path.string();
	Fixture    f{ options };
	const auto alice = JoinAs(f, 1, "Alice", 0xA11CE);
	const auto bob = JoinAs(f, 2, "Bob", 0xB0B);
	Clear(f, { 1, 2 });
	f.fake->Deliver(1, Chat("hello"));
	Sync(f, 1);
	CHECK(Badges(f, 2).empty());  // plain players: no word of them

	f.fake->Deliver(2, Chat("!lfg"));
	Sync(f, 2);
	const Protocol::PlayerBadges looking{ bob, ChatBadges::kLfg, "", "" };
	CHECK((Badges(f, 1) == std::vector{ looking }));
	CHECK((Badges(f, 2) == std::vector{ looking }));  // their own game shows it too

	f.fake->Deliver(1, Chat("!clan create BOS Brotherhood"));
	Sync(f, 1);
	const Protocol::PlayerBadges tagged{ alice, 0, "BOS", "" };
	CHECK((Badges(f, 2) == std::vector{ tagged }));
	Clear(f, { 1 });

	// A joiner hears of both; and when Bob takes his mark off, of that.
	JoinAs(f, 3, "Carol", 0xCA201);
	auto heard = Badges(f, 3);
	std::ranges::sort(heard, {}, &Protocol::PlayerBadges::playerId);
	auto expected = std::vector{ looking, tagged };
	std::ranges::sort(expected, {}, &Protocol::PlayerBadges::playerId);
	CHECK((heard == expected));
	f.fake->Deliver(2, Chat("!lfg off"));
	Sync(f, 2);
	CHECK((Badges(f, 3) == std::vector{ Protocol::PlayerBadges{ bob, 0, "", "" } }));

	// A player who leaves takes what showed beside their name with them.
	Clear(f, { 2, 3 });
	f.fake->Drop(1);
	std::vector<std::vector<std::uint8_t>> got;
	REQUIRE(Await(f, 2, MT::kPlayerBadges, got));
	const auto gone = Decoded(got, MT::kPlayerBadges, [](auto a_data) { return Protocol::DecodePlayerBadges(a_data); });
	CHECK((gone == std::vector{ Protocol::PlayerBadges{ alice, 0, "", "" } }));
}

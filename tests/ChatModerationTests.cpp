// Fallout 4 Online: keeping chat in order (common/ChatModeration.h): an admin's timed mute, a player's report to the
// admins, an admin taking a player's lines out of everyone's chat, and who is typing, on a running server.

#include "ServerFixture.h"

#include "ChatModeration.h"

using namespace TestServer;
using namespace std::chrono_literals;

namespace
{
	auto Chat(std::string_view a_text) { return Protocol::Encode(Protocol::ChatLine{ 0, std::string{ a_text } }, MT::kChat); }

	// What a game was sent since the last look. One look takes everything.
	struct Got
	{
		std::vector<std::string>       server;  // the server's plain lines
		std::vector<std::string>       talk;    // other players' lines
		std::vector<Protocol::ChatWho> typing;
		std::vector<Protocol::ChatWho> removed;
		std::vector<Protocol::ChatLineGone> lines;
	};

	Got Take(Fixture& a_f, PeerId a_peer)
	{
		a_f.Advance(200ms);  // the server answers ten heartbeats in each second of its clock
		Sync(a_f, a_peer);
		const auto packets = Received(a_f, a_peer);
		Got        got;
		for (const auto& line : Decoded(packets, MT::kChatRelay, [](auto a_data) { return Protocol::DecodeChatLine(a_data); })) {
			(line.playerId == 0 ? got.server : got.talk).push_back(line.text);
		}
		got.typing = Decoded(packets, MT::kChatTypingRelay, [](auto a_data) { return Protocol::DecodeChatWho(a_data); });
		got.removed = Decoded(packets, MT::kChatRemove, [](auto a_data) { return Protocol::DecodeChatWho(a_data); });
		got.lines = Decoded(packets, MT::kChatRemoveLine, [](auto a_data) { return Protocol::DecodeChatLineGone(a_data); });
		return got;
	}

	bool AnyHas(const std::vector<std::string>& a_lines, std::string_view a_text)
	{
		return std::ranges::any_of(a_lines, [&](const std::string& a_line) { return a_line.find(a_text) != std::string::npos; });
	}

	void Say(Fixture& a_f, PeerId a_peer, std::string_view a_text)
	{
		a_f.fake->Deliver(a_peer, Chat(a_text));
		Sync(a_f, a_peer);
	}

	// A server with an admin (peer 1, Alice) and two players (Bob, Carol).
	struct Room
	{
		Fixture       f;
		std::uint32_t alice = 0, bob = 0, carol = 0;

		static Server::Options Options()
		{
			Server::Options options;
			options.adminPassword = "radroach";
			return options;
		}

		Room() :
			f(Options())
		{
			alice = JoinAs(f, 1, "Alice", 0xA11CE);
			bob = JoinAs(f, 2, "Bob", 0xB0B);
			carol = JoinAs(f, 3, "Carol", 0xCA201);
			Say(f, 1, "!login radroach");
			f.Advance(11s);
			Clear(f, { 1, 2, 3 });
		}
	};
}

TEST("chat moderation: a command's player number and what follows it; a mute's minutes")
{
	using ChatModeration::MuteMinutes;
	using ChatModeration::ParseAbout;
	REQUIRE(ParseAbout("3"));
	CHECK(ParseAbout("3")->player == 3);
	CHECK(ParseAbout("3")->rest.empty());
	REQUIRE(ParseAbout("12   spamming the trade channel"));
	CHECK(ParseAbout("12   spamming the trade channel")->player == 12);
	CHECK(ParseAbout("12   spamming the trade channel")->rest == "spamming the trade channel");
	for (const auto odd : { "", " ", "amy", "0", "3x", "-1", " 3" }) {
		CHECK(!ParseAbout(odd));
	}
	CHECK((MuteMinutes("") == std::optional<std::uint32_t>{ 0 }));  // until an admin ends it
	CHECK((MuteMinutes("10") == std::optional<std::uint32_t>{ 10 }));
	CHECK((MuteMinutes("1440") == std::optional<std::uint32_t>{ 1440 }));
	for (const auto odd : { "0", "1441", "ten", "10m", "-5", "1 2" }) {
		CHECK(!MuteMinutes(odd));
	}
	CHECK(ChatModeration::MutedFor("Bob", 0) == "Bob is muted.");
	CHECK(ChatModeration::MutedFor("Bob", 1) == "Bob is muted for 1 minute.");
	CHECK(ChatModeration::MutedFor("Bob", 10) == "Bob is muted for 10 minutes.");
	CHECK(ChatModeration::StillMuted(std::nullopt) == "[Mute] You are muted: nobody saw that.");
	CHECK(ChatModeration::StillMuted(61) == "[Mute] You are muted for 2 more minutes: nobody saw that.");
	CHECK(ChatModeration::StillMuted(60) == "[Mute] You are muted for 1 more minute: nobody saw that.");
	CHECK(ChatModeration::StillMuted(1) == "[Mute] You are muted for 1 more minute: nobody saw that.");
}

TEST("chat moderation: reports are kept newest last, the oldest making room, and an admin reads the last few")
{
	ChatModeration::Reports reports;
	CHECK((reports.Lines() == std::vector<std::string>{ "[Report] No reports since the server started." }));
	reports.Add({ 2, 3, "Bob", "Carol", "spam" });
	reports.Add({ 3, 2, "Carol", "Bob", "" });
	CHECK((reports.Lines() == std::vector<std::string>{ "[Report] Bob reported Carol (player 3): spam", "[Report] Carol reported Bob (player 2)." }));
	for (std::size_t i = 0; i < ChatModeration::REPORTS_KEPT + 5; ++i) {
		reports.Add({ 2, 3, "Bob", "Carol", std::to_string(i) + std::string(300, 'x') });
	}
	CHECK(reports.Size() == ChatModeration::REPORTS_KEPT);
	const auto lines = reports.Lines();
	REQUIRE(lines.size() == ChatModeration::REPORTS_SHOWN);
	CHECK(lines.back().starts_with(std::format("[Report] Bob reported Carol (player 3): {}x", ChatModeration::REPORTS_KEPT + 4)));
	CHECK(lines.back().size() < 200);  // a long reason is cut
}

TEST("chat moderation server: a timed mute hides a player's chat, tells them so, and ends by itself")
{
	Room r;
	Say(r.f, 1, std::format("!mute {} 10", r.bob));
	CHECK(AnyHas(Take(r.f, 1).server, "Bob is muted for 10 minutes."));
	CHECK(AnyHas(Take(r.f, 2).server, "An admin muted you for 10 minutes"));
	Take(r.f, 3);

	// Nobody reads what Bob says; he is told, but not for every line.
	r.f.Advance(11s);
	Say(r.f, 2, "hello?");
	Say(r.f, 2, "anyone?");
	CHECK(Take(r.f, 3).talk.empty());
	const auto told = Take(r.f, 2).server;
	CHECK(told.size() == 1);
	CHECK(AnyHas(told, "You are muted for 10 more minutes: nobody saw that."));

	// Not minutes, or too many: no mute, and how it goes.
	Say(r.f, 1, std::format("!mute {} forever", r.carol));
	CHECK(AnyHas(Take(r.f, 1).server, "!mute <n> <minutes>"));
	Say(r.f, 3, "still here");
	CHECK((Take(r.f, 2).talk == std::vector<std::string>{ "still here" }));

	// Ten minutes on he is told he can chat again, and can.
	r.f.Advance(10min);
	Take(r.f, 1);
	CHECK(AnyHas(Take(r.f, 2).server, "You can chat again."));
	Take(r.f, 3);
	Say(r.f, 2, "back");
	CHECK((Take(r.f, 3).talk == std::vector<std::string>{ "back" }));

	// A mute with no minutes lasts until !unmute, which tells them too.
	Say(r.f, 1, std::format("!mute {}", r.bob));
	CHECK(AnyHas(Take(r.f, 1).server, "Bob is muted."));
	Take(r.f, 2);
	r.f.Advance(2h);
	Say(r.f, 2, "hello?");
	CHECK(AnyHas(Take(r.f, 2).server, "[Mute] You are muted: nobody saw that."));
	Say(r.f, 1, std::format("!unmute {}", r.bob));
	CHECK(AnyHas(Take(r.f, 1).server, "Bob can chat again."));
	CHECK(AnyHas(Take(r.f, 2).server, "You can chat again."));

	// Only an admin mutes.
	Say(r.f, 3, std::format("!mute {} 5", r.bob));
	Take(r.f, 3);
	r.f.Advance(11s);
	Say(r.f, 2, "free");
	CHECK((Take(r.f, 3).talk == std::vector<std::string>{ "free" }));
}

TEST("chat moderation server: a report reaches the admins here and is kept for !reports; one a minute")
{
	Room r;
	Say(r.f, 2, std::format("!report {} spamming trade", r.carol));
	CHECK(AnyHas(Take(r.f, 2).server, "The admins are told about Carol"));
	CHECK((Take(r.f, 1).server == std::vector<std::string>{ std::format("[Report] Bob reported Carol (player {}): spamming trade", r.carol) }));
	CHECK(Take(r.f, 3).server.empty());  // the one reported hears nothing
	CHECK(r.f.Logged(std::format("server: player {} reported player {}", r.bob, r.carol)));
	CHECK(!r.f.Logged("Bob"));  // the log names nobody

	Say(r.f, 2, std::format("!report {} again", r.carol));
	CHECK(AnyHas(Take(r.f, 2).server, "One report a minute"));
	CHECK(Take(r.f, 1).server.empty());
	Say(r.f, 2, std::format("!report {}", r.bob));
	Say(r.f, 2, "!report 99 nobody");
	const auto odd = Take(r.f, 2).server;
	CHECK(AnyHas(odd, "That's you."));
	CHECK(AnyHas(odd, "no such player"));

	r.f.Advance(61s);
	Say(r.f, 1, "!reports");
	CHECK((Take(r.f, 1).server == std::vector<std::string>{ std::format("[Report] Bob reported Carol (player {}): spamming trade", r.carol) }));
	Say(r.f, 3, "!reports");
	CHECK(!AnyHas(Take(r.f, 3).server, "[Report]"));  // an admin's command
}

TEST("chat moderation server: an admin's !del takes a player's lines out of every game's chat")
{
	Room r;
	Say(r.f, 2, "rude words");
	Take(r.f, 1);
	Take(r.f, 2);
	Take(r.f, 3);
	Say(r.f, 3, std::format("!del {}", r.bob));  // not an admin
	CHECK(Take(r.f, 1).removed.empty());
	Take(r.f, 3);
	Say(r.f, 1, std::format("!del {}", r.bob));
	const auto admin = Take(r.f, 1);
	CHECK(AnyHas(admin.server, "Bob's lines are gone from everyone's chat."));
	const std::vector<Protocol::ChatWho> gone{ { r.bob } };
	CHECK((admin.removed == gone));
	CHECK((Take(r.f, 2).removed == gone));
	CHECK((Take(r.f, 3).removed == gone));
	Say(r.f, 1, "!del 99");
	CHECK(AnyHas(Take(r.f, 1).server, "No such player"));

	// One line alone, by its number, as the name menu sends it.
	r.f.Advance(11s);
	const auto key = ChatModeration::LineKey("rude words");
	Say(r.f, 1, std::format("!del {} {:08x}", r.bob, key));
	const auto one = Take(r.f, 1);
	CHECK(AnyHas(one.server, "That line of Bob's is gone from everyone's chat."));
	const std::vector<Protocol::ChatLineGone> line{ { r.bob, key } };
	CHECK((one.lines == line));
	CHECK(one.removed.empty());
	CHECK((Take(r.f, 2).lines == line));
	CHECK((Take(r.f, 3).lines == line));
	// Not a line's number: nothing goes.
	Say(r.f, 1, std::format("!del {} everything", r.bob));
	const auto none = Take(r.f, 1);
	CHECK(none.lines.empty());
	CHECK(none.removed.empty());
	CHECK(AnyHas(none.server, "!del <n>"));
}

TEST("chat moderation: a line's number is made of its text and is never 0; !del reads eight hex digits or none")
{
	using ChatModeration::DelLine;
	using ChatModeration::LineKey;
	CHECK(LineKey("rude words") == LineKey("rude words"));
	CHECK(LineKey("rude words") != LineKey("rude word"));
	CHECK(LineKey("") != 0);
	CHECK(DelLine("") == 0u);
	CHECK(DelLine("0012abcd") == 0x0012ABCDu);
	CHECK(!DelLine("12abcd"));
	CHECK(!DelLine("00000000"));
	CHECK(!DelLine("0012abcd more"));
	CHECK(!DelLine("zzzzzzzz"));
	CHECK(!Protocol::DecodeChatLineGone(Protocol::Encode(Protocol::ChatLineGone{ 0, 5 })));
	CHECK(!Protocol::DecodeChatLineGone(Protocol::Encode(Protocol::ChatLineGone{ 5, 0 })));
}

TEST("chat moderation server: the others hear a player is typing, now and then, and never of a muted one")
{
	Room       r;
	const auto typing = Protocol::Encode(Protocol::ChatWho{ 0 }, MT::kChatTyping);
	r.f.fake->Deliver(2, typing);
	r.f.fake->Deliver(2, typing);  // at once again: not passed on
	Sync(r.f, 2);
	const std::vector<Protocol::ChatWho> bob{ { r.bob } };
	CHECK((Take(r.f, 1).typing == bob));
	CHECK((Take(r.f, 3).typing == bob));
	CHECK(Take(r.f, 2).typing.empty());  // not back to them
	r.f.Advance(3s);
	r.f.fake->Deliver(2, Protocol::Encode(Protocol::ChatWho{ 77 }, MT::kChatTyping));  // whatever number they send, it is theirs
	Sync(r.f, 2);
	CHECK((Take(r.f, 1).typing == bob));
	Take(r.f, 3);

	Say(r.f, 1, std::format("!mute {} 5", r.bob));
	Take(r.f, 1);
	r.f.Advance(3s);
	r.f.fake->Deliver(2, typing);
	Sync(r.f, 2);
	CHECK(Take(r.f, 3).typing.empty());
	// A packet that is not one is not passed on.
	auto cut = typing;
	cut.pop_back();
	r.f.Advance(3s);
	r.f.fake->Deliver(3, cut);
	Sync(r.f, 3);
	CHECK(Take(r.f, 1).typing.empty());
}

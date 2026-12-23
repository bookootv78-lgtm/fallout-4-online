// Fallout 4 Online: the chat's channels (common/ChatChannels.h and kChatTagged): what a typed line asks for, whom a
// whisper is to, the message on the wire, and a running server sorting party, trade and whispered lines.

#include "ServerFixture.h"

#include "ChatChannels.h"

using namespace TestServer;
using ChatChannels::Channel;

namespace
{
	auto Chat(std::string_view a_text) { return Protocol::Encode(Protocol::ChatLine{ 0, std::string{ a_text } }, MT::kChat); }

	// What a player's game was sent since the last look: the lines on channels, and the plain ones. (One look takes
	// everything, so both are read from it.)
	struct Got
	{
		std::vector<Protocol::ChatTagged> tagged;
		std::vector<std::string>          plain;
	};

	Got Take(Fixture& a_f, PeerId a_peer)
	{
		const auto packets = Received(a_f, a_peer);
		Got        got;
		got.tagged = Decoded(packets, MT::kChatTagged, [](auto a_data) { return Protocol::DecodeChatTagged(a_data); });
		for (const auto& line : Decoded(packets, MT::kChatRelay, [](auto a_data) { return Protocol::DecodeChatLine(a_data); })) {
			got.plain.push_back(line.text);
		}
		return got;
	}

	constexpr std::uint8_t Wire(Channel a_channel) { return static_cast<std::uint8_t>(a_channel); }
}

TEST("chat channels: a typed line's first word says the channel, whatever its capitals")
{
	using ChatChannels::Parse;
	using ChatChannels::Typed;
	CHECK((Parse("/p over here") == std::optional{ Typed{ Channel::kParty, false, "over here" } }));
	CHECK((Parse("/party  over here ") == std::optional{ Typed{ Channel::kParty, false, "over here" } }));
	CHECK((Parse("/C clan only") == std::optional{ Typed{ Channel::kClan, false, "clan only" } }));
	CHECK((Parse("/t selling stimpaks") == std::optional{ Typed{ Channel::kTrade, false, "selling stimpaks" } }));
	CHECK((Parse("/g hello all") == std::optional{ Typed{ Channel::kAll, false, "hello all" } }));
	CHECK((Parse("/w amy hello") == std::optional{ Typed{ Channel::kWhisper, false, "amy hello" } }));
	CHECK((Parse("/tell amy hello") == std::optional{ Typed{ Channel::kWhisper, false, "amy hello" } }));
	CHECK((Parse("/r on my way") == std::optional{ Typed{ Channel::kWhisper, true, "on my way" } }));
	CHECK((Parse("/p") == std::optional{ Typed{ Channel::kParty, false, "" } }));
	// Not one of these: plain talk, the server's commands, the game's other commands, a longer word.
	CHECK(!Parse("hello /p"));
	CHECK(!Parse("!p hello"));
	CHECK(!Parse("/players"));
	CHECK(!Parse("/roll 20"));
	CHECK(!Parse("/pp hello"));
	CHECK(!Parse(""));
	// What goes to the server for each.
	CHECK(ChatChannels::Command(Channel::kParty) == "!p");
	CHECK(ChatChannels::Command(Channel::kClan) == "!c");
	CHECK(ChatChannels::Command(Channel::kTrade) == "!t");
	CHECK(ChatChannels::Command(Channel::kWhisper) == "!w");
	CHECK(ChatChannels::Command(Channel::kAll).empty());
	CHECK(ChatChannels::Command(Channel::kAnnounce).empty());
	// A channel a newer server names reads as plain talk.
	CHECK(ChatChannels::FromWire(4) == Channel::kWhisper);
	CHECK(ChatChannels::FromWire(200) == Channel::kAll);
}

TEST("chat channels: a whisper is to the longest name the text starts with, else to the one player a first word starts")
{
	using ChatChannels::Named;
	using ChatChannels::Whom;
	const std::vector<std::pair<std::uint32_t, std::string>> players{ { 2, "amy" }, { 3, "Amy Pond" }, { 4, "Bob" }, { 5, "Bobby" }, { 6, "Carol" } };
	CHECK((Whom("amy hello", players) == std::optional{ Named{ 2, "hello" } }));
	CHECK((Whom("AMY POND hello there", players) == std::optional{ Named{ 3, "hello there" } }));  // the longer name
	CHECK((Whom("amy ponder this", players) == std::optional{ Named{ 2, "ponder this" } }));       // not "Amy Pond" + "er"
	CHECK((Whom("bob hi", players) == std::optional{ Named{ 4, "hi" } }));                          // a whole name beats a longer one's start
	CHECK((Whom("car see you", players) == std::optional{ Named{ 6, "see you" } }));                // the start of one name
	CHECK((Whom("Carol", players) == std::optional{ Named{ 6, "" } }));                             // nothing said yet
	CHECK(!Whom("bo hi", players));   // Bob or Bobby
	CHECK(!Whom("dave hi", players));
	CHECK(!Whom("", players));
	CHECK((!Whom("amy hi", {})));
}

TEST("chat channels: a tagged line round trips, and a cut or padded one is refused")
{
	const Protocol::ChatTagged line{ 7, Wire(Channel::kWhisper), 3, 9, "psst" };
	const auto                 packet = Protocol::Encode(line);
	CHECK(Protocol::PeekType(packet) == MT::kChatTagged);
	CHECK((Protocol::DecodeChatTagged(packet) == std::optional{ line }));
	auto cut = packet;
	cut.pop_back();
	CHECK(!Protocol::DecodeChatTagged(cut));
	auto padded = packet;
	padded.push_back(0);
	CHECK(!Protocol::DecodeChatTagged(padded));
	// A line longer than chat allows is cut to it, as plain talk is.
	const auto longLine = Protocol::DecodeChatTagged(Protocol::Encode(Protocol::ChatTagged{ 1, 1, 0, 0, std::string(Protocol::MAX_CHAT_LENGTH + 50, 'x') }));
	REQUIRE(longLine);
	CHECK(longLine->text.size() == Protocol::MAX_CHAT_LENGTH);
}

TEST("chat channels server: party talk reaches the party alone, with who said it")
{
	Server::Options options;
	Fixture         f{ options };
	JoinAs(f, 1, "Alice");
	const auto bob = JoinAs(f, 2, "Bob");
	JoinAs(f, 3, "Carol");
	Clear(f, { 1, 2, 3 });
	f.fake->Deliver(1, Chat("!p anyone there"));
	const auto alone = Take(f, 1);
	CHECK(alone.tagged.empty());  // no party: told so, in plain words
	CHECK(alone.plain.size() == 1);
	f.fake->Deliver(1, Chat(std::format("!party invite {}", bob)));
	Sync(f, 1);
	f.fake->Deliver(2, Chat("!party accept"));
	Clear(f, { 1, 2, 3 });
	f.fake->Deliver(2, Chat("!p meet at the  diner"));
	Sync(f, 2);
	const Protocol::ChatTagged said{ bob, Wire(Channel::kParty), 0, 0, "meet at the  diner" };
	CHECK((Take(f, 1).tagged == std::vector{ said }));
	CHECK((Take(f, 2).tagged == std::vector{ said }));  // the speaker's own game shows it from this
	const auto carol = Take(f, 3);
	CHECK(carol.tagged.empty());
	CHECK(carol.plain.empty());
}

TEST("chat channels server: trade talk goes to everyone on its channel, a whisper to the two it is between")
{
	using namespace std::chrono_literals;
	Server::Options options;
	Fixture         f{ options };
	const auto      alice = JoinAs(f, 1, "Alice");
	const auto      bob = JoinAs(f, 2, "Bob");
	JoinAs(f, 3, "Carol");
	Clear(f, { 1, 2, 3 });
	f.fake->Deliver(1, Chat("!t selling 10 stimpaks"));
	Sync(f, 1);
	const Protocol::ChatTagged offer{ alice, Wire(Channel::kTrade), 0, 0, "selling 10 stimpaks" };
	for (const PeerId peer : { 1, 2, 3 }) {
		CHECK((Take(f, peer).tagged == std::vector{ offer }));
	}

	f.fake->Deliver(1, Chat(std::format("!w {} how much?", bob)));
	Sync(f, 1);
	const Protocol::ChatTagged whisper{ alice, Wire(Channel::kWhisper), 0, bob, "how much?" };
	CHECK((Take(f, 1).tagged == std::vector{ whisper }));  // back to the whisperer: what they said, and to whom
	CHECK((Take(f, 2).tagged == std::vector{ whisper }));
	const auto carol = Take(f, 3);
	CHECK(carol.tagged.empty());
	CHECK(carol.plain.empty());

	// To nobody, to oneself, with nothing to say, to a name where a number goes: an answer in plain words to the
	// whisperer alone.
	f.Advance(11s);  // past the chat burst
	for (const auto& line : { std::string{ "!w 99 hi" }, std::format("!w {} hi", alice), std::format("!w {}", bob), std::string{ "!w bob hi" } }) {
		f.fake->Deliver(1, Chat(line));
	}
	const auto answers = Take(f, 1);
	CHECK(answers.tagged.empty());
	CHECK(answers.plain.size() == 4);
	const auto nothing = Take(f, 2);
	CHECK(nothing.tagged.empty());
	CHECK(nothing.plain.empty());
}

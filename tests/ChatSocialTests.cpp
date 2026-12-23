// Fallout 4 Online: mute and ignore, /me, /roll, emotes named in a line and the chat log (src/game/ChatSocial.h).

#include "Test.h"

#include "ConfigRead.h"
#include "OnlineSocial.h"
#include "game/ChatEdit.h"
#include "game/ChatHudRules.h"
#include "game/ChatSettings.h"
#include "game/ChatSocial.h"

using ChatSocial::Kind;

TEST("chat social: the commands are told apart, with the rest of the line as the name or the action")
{
	const auto is = [](std::string_view a_line, Kind a_kind, std::string_view a_rest = {}) {
		const auto parsed = ChatSocial::Parse(a_line);
		return parsed.kind == a_kind && parsed.rest == a_rest;
	};
	CHECK(is("/mute amy", Kind::kMute, "amy"));
	CHECK(is("/MUTE  Sole Survivor ", Kind::kMute, "Sole Survivor"));  // a name may have spaces
	CHECK(is("/unmute amy", Kind::kUnmute, "amy"));
	CHECK(is("/ignore amy", Kind::kIgnore, "amy"));
	CHECK(is("/unignore amy", Kind::kUnignore, "amy"));
	CHECK(is("/ignore", Kind::kIgnoreList));
	CHECK(is("/me waves at the camera", Kind::kMe, "waves at the camera"));
	CHECK(is("/roll 20", Kind::kRoll, "20"));
	CHECK(is("/roll 2d6", Kind::kRoll, "2d6"));
	// With nothing after them they say how they go.
	for (const auto line : { "/mute", "/unmute", "/unignore", "/me", "/me   " }) {
		CHECK(is(line, Kind::kUsage));
	}
	// The loot roll and everything else are not ours.
	for (const auto line : { "/roll", "/roll need", "/roll greed", "/stats", "/chat hide", "hello", "", "mute amy", "!help", "/muted amy", "/mean it" }) {
		CHECK(is(line, Kind::kNone));
	}
	// Tab finishes them too.
	for (const auto command : { "/me", "/mute", "/unmute", "/ignore", "/unignore", "/chat" }) {
		CHECK(std::ranges::count(ChatEdit::COMMANDS, std::string_view{ command }) == 1);
	}
}

TEST("chat social: a muted or ignored player is hidden whatever the capitals of their name; the ignore file keeps the ignored")
{
	ChatSocial::Quiet quiet;
	CHECK(!quiet.Hides("amy"));
	quiet.muted.insert(ChatSocial::Key(" Amy "));
	CHECK(quiet.Hides("amy"));
	CHECK(quiet.Hides("AMY"));
	CHECK(!quiet.Hides("amyb"));
	CHECK(!quiet.Hides(""));
	quiet.ignored.insert(ChatSocial::Key("Zed The Great"));
	CHECK(quiet.Hides("zed the great"));
	quiet.muted.clear();
	CHECK(!quiet.Hides("amy"));

	const auto file = ChatSocial::FormatIgnored(quiet.ignored);
	CHECK(file == "zed the great\n");
	CHECK(ChatSocial::ParseIgnored(file) == quiet.ignored);
	// A file edited by hand: empty lines, Windows line ends, capitals and control characters are put right.
	CHECK((ChatSocial::ParseIgnored("Amy\r\n\r\n  Zed \n\tbob\x01\n") == std::set<std::string>{ "amy", "zed", "bob" }));
	CHECK(ChatSocial::ParseIgnored("").empty());
	// Never more than the cap, however long the file.
	std::string big;
	for (int i = 0; i < 500; ++i) {
		big += std::format("player{}\n", i);
	}
	CHECK(ChatSocial::ParseIgnored(big).size() == ChatSocial::MAX_IGNORED);
	CHECK(ChatSocial::Key(std::string(200, 'A')).size() == ChatSocial::MAX_NAME);
}

TEST("chat social: /roll takes a top number or dice, within limits, and says what was rolled")
{
	using ChatSocial::Dice;
	CHECK((ChatSocial::ParseDice("20") == Dice{ 1, 20 }));
	CHECK((ChatSocial::ParseDice("2d6") == Dice{ 2, 6 }));
	CHECK((ChatSocial::ParseDice("d20") == Dice{ 1, 20 }));
	CHECK((ChatSocial::ParseDice("10D1000") == Dice{ 10, 1000 }));
	for (const auto bad : { "", "0", "1", "1001", "11d6", "0d6", "2d1", "2d", "d", "abc", "2d6x", "-5", "2 d6", "2d6d6" }) {
		CHECK(!ChatSocial::ParseDice(bad));
	}
	CHECK(ChatSocial::RollLine(Dice{ 1, 20 }, { 14 }) == "[Roll] 14 (1-20)");
	CHECK(ChatSocial::RollLine(Dice{ 2, 6 }, { 3, 5 }) == "[Roll] 2d6: 3 + 5 = 8");
	CHECK(ChatSocial::RollLine(Dice{ 3, 4 }, { 4, 4, 4 }) == "[Roll] 3d4: 4 + 4 + 4 = 12");
	// The longest roll still fits a chat line.
	CHECK(ChatSocial::RollLine(Dice{ 10, 1000 }, std::vector<unsigned>(10, 1000)).size() <= Protocol::MAX_CHAT_LENGTH);
}

TEST("chat social: a /me line is shown as what the player did, and the server's own action lines lose their \"Server:\"")
{
	CHECK(ChatSocial::ActionOf("/me waves") == std::optional<std::string>{ "waves" });
	CHECK(ChatSocial::ActionOf("/ME  dances a jig ") == std::optional<std::string>{ "dances a jig" });
	// As the server passes it on, with the speaker's clan tag and title before it.
	CHECK(ChatSocial::ActionOf("[Veteran] /me waves") == std::optional<std::string>{ "waves" });
	CHECK(ChatSocial::ActionOf("[Vault] [Veteran] /me waves") == std::optional<std::string>{ "waves" });
	CHECK(ChatSocial::ActionOf(OnlineSocial::WithTitle("Vault", OnlineSocial::WithTitle("Legend", "/me bows"))) == std::optional<std::string>{ "bows" });
	CHECK(!ChatSocial::ActionOf("[a] [b] [c] /me waves"));
	CHECK(!ChatSocial::ActionOf("[Veteran] hello /me waves"));
	CHECK(!ChatSocial::ActionOf("[unclosed /me waves"));
	for (const auto line : { "/me", "/me ", "/me    ", "waves", "/mean it", " /me waves", "" }) {
		CHECK(!ChatSocial::ActionOf(line));
	}
	using ChatHudRules::Entry;
	Entry action{ "amy", "waves", false, 1.0, 7 };
	action.action = true;
	const auto panel = ChatHudRules::BuildTyping({ action, { "amy", "hello", false, 1.0, 7 }, { "Server", "* amy waves.", true, 1.0 }, { "Server", "* ", true, 1.0 }, { "Server", "Welcome", true, 1.0 } },
		std::nullopt, false);
	REQUIRE(panel && panel->lines.size() == 5);
	CHECK(panel->lines[0].name == "* amy");
	CHECK(panel->lines[0].Whole() == "* amy waves");
	CHECK(panel->lines[0].trade == 7);  // still a name to click
	CHECK(panel->lines[1].Whole() == "amy: hello");
	CHECK(panel->lines[2].Whole() == "* amy waves.");
	CHECK(panel->lines[2].server);
	CHECK(panel->lines[3].Whole() == "Server: * ");  // nothing after the star: left as it came
	CHECK(panel->lines[4].Whole() == "Server: Welcome");
}

TEST("chat social: an emote named between colons in a line is found, the first of them, only if it is one we know")
{
	constexpr std::array<std::string_view, 3> known{ "wave", "cheer", "clap" };
	CHECK(ChatSocial::EmoteIn("hello :wave:", known) == std::optional<std::string>{ "wave" });
	CHECK(ChatSocial::EmoteIn(":CHEER: we did it", known) == std::optional<std::string>{ "cheer" });
	CHECK(ChatSocial::EmoteIn("a :nothing: then :clap: and :wave:", known) == std::optional<std::string>{ "clap" });
	CHECK(ChatSocial::EmoteIn("time is 14:05:wave:", known) == std::optional<std::string>{ "wave" });
	for (const auto line : { "", "wave", ":wave", "wave:", ": wave :", ":waves:", "::", "at 14:05 today" }) {
		CHECK(!ChatSocial::EmoteIn(line, known));
	}
	// Every emote the server knows can be named this way (Online.cpp's list is checked against it by eye: the same words).
	for (const auto& emote : OnlineSocial::EMOTES) {
		CHECK(ChatSocial::EmoteIn(std::format("x :{}: y", emote.word), std::array{ emote.word }).has_value());
	}
}

TEST("chat social: a chat log line has its time, who and what, on one line; /chat log turns the file on")
{
	CHECK(ChatSocial::LogLine("2026-12-23 14:05", "amy", "hello") == "[2026-12-23 14:05] amy: hello\n");
	CHECK(ChatSocial::LogLine("2026-12-23 14:05", "* amy", "waves") == "[2026-12-23 14:05] * amy: waves\n");
	CHECK(ChatSocial::LogLine("t", "a\nb", "two\r\nlines") == "[t] ab: twolines\n");
	Config::Settings settings;
	CHECK(!settings.chatLog);  // off unless asked for
	const auto result = ChatSettings::Command("/chat log on", settings);
	CHECK(settings.chatLog);
	CHECK((result.writes == std::vector<std::pair<std::string, std::string>>{ { "bChatLog", "true" } }));
	Config::Read("bChatLog = false\n", settings, [](bool, const std::string&) {});
	CHECK(!settings.chatLog);
}

// Fallout 4 Online: mentions, the chat sounds and the unread count (src/game/ChatNotices.h, ChatHudRules.h).

#include "Test.h"

#include "ConfigRead.h"
#include "game/ChatHudRules.h"
#include "game/ChatNotices.h"
#include "game/ChatSettings.h"
#include "game/ClickRates.h"

using namespace std::chrono_literals;
using ChatNotices::Sound;

TEST("chat notices: a line names us by our whole name, whatever its capitals, never inside a longer word")
{
	CHECK(ChatNotices::Mentions("hey amy, trade?", "Amy"));
	CHECK(ChatNotices::Mentions("AMY", "amy"));
	CHECK(ChatNotices::Mentions("@amy come here", "amy"));
	CHECK(ChatNotices::Mentions("thanks amy!", "amy"));
	CHECK(ChatNotices::Mentions("is that Sole Survivor?", "Sole Survivor"));
	CHECK(!ChatNotices::Mentions("amyloid", "amy"));
	CHECK(!ChatNotices::Mentions("camy", "amy"));
	CHECK(!ChatNotices::Mentions("amy_2 is here", "amy"));
	CHECK(!ChatNotices::Mentions("hello there", "amy"));
	CHECK(!ChatNotices::Mentions("", "amy"));
	CHECK(!ChatNotices::Mentions("am", "amy"));
	// No name, or one letter: every line would name it.
	CHECK(!ChatNotices::Mentions("a b c", ""));
	CHECK(!ChatNotices::Mentions("a b c", "a"));
	// Letters past ASCII are part of a word too.
	CHECK(!ChatNotices::Mentions("amy\xC3\xA9", "amy"));
	CHECK(ChatNotices::Mentions("\xC3\x96mer!", "\xC3\x96mer"));
}

TEST("chat notices: another player's line is heard, a mention with its own sound, spaced out; ours and the server's never")
{
	const ChatNotices::Clock::time_point start = ChatNotices::Clock::time_point{} + 100s;
	ChatNotices::Sounds                  sounds;
	CHECK(sounds.Pick(true, true, false, false, start) == Sound::kNone);   // the server's
	CHECK(sounds.Pick(true, false, true, false, start) == Sound::kNone);   // our own
	CHECK(sounds.Pick(false, false, false, true, start) == Sound::kNone);  // sounds off
	CHECK(sounds.Pick(true, false, false, false, start) == Sound::kMessage);
	CHECK(sounds.Pick(true, false, false, false, start + 1s) == Sound::kNone);  // too soon after it
	CHECK(sounds.Pick(true, false, false, true, start + 1s) == Sound::kMention);  // a mention is heard sooner
	CHECK(sounds.Pick(true, false, false, true, start + 1200ms) == Sound::kNone);  // but not twice at once
	CHECK(sounds.Pick(true, false, false, false, start + 2s) == Sound::kNone);
	CHECK(sounds.Pick(true, false, false, false, start + 2500ms) == Sound::kMessage);
	CHECK(std::string_view{ ChatNotices::SoundName(Sound::kMessage) } == "UIMenuFocus");
	CHECK(std::string_view{ ChatNotices::SoundName(Sound::kMention) } == "UIMenuOK");
	CHECK(ChatNotices::SoundName(Sound::kNone) == nullptr);
	// However busy the chat, the sounds stay under what ClickWatch takes for a repeating sound.
	ChatNotices::Sounds busy;
	std::uint32_t       played = 0;
	for (auto at = 0ms; at < ClickRates::WINDOW; at += 10ms) {
		played += busy.Pick(true, false, false, true, start + at) != Sound::kNone;
	}
	CHECK(played <= ClickRates::InfoOf(ClickRates::Source::kChatSound).limit);
	// The very first line is heard, whenever it comes.
	ChatNotices::Sounds fresh;
	CHECK(fresh.Pick(true, false, false, false, ChatNotices::Clock::time_point{}) == Sound::kMessage);
}

TEST("chat notices: /chat sound turns the sounds off and on; the one-time tip is an ini key the mod turns off")
{
	Config::Settings settings;
	CHECK(settings.chatSound);
	CHECK(settings.chatTip);
	auto result = ChatSettings::Command("/chat sound off", settings);
	CHECK(!settings.chatSound);
	CHECK((result.writes == std::vector<std::pair<std::string, std::string>>{ { "bChatSound", "false" } }));
	result = ChatSettings::Command("/chat sound on", settings);
	CHECK(settings.chatSound);
	Config::Read("bChatSound = false\nbChatTip = false\n", settings, [](bool, const std::string&) {});
	CHECK(!settings.chatSound);
	CHECK(!settings.chatTip);
}

TEST("chat notices: a line that names us is marked, and a hidden talk counts what came from other players")
{
	using ChatHudRules::Entry;
	using ChatHudRules::Scene;
	std::vector<Entry> talk{ { "Server", "amy joined", true, 9.0, 0, false, {}, true }, { "You", "hi zed", false, 8.0, 3, true, {}, true }, { "zed", "hi amy", false, 5.0, 7, false, {}, true },
		{ "zed", "trade?", false, 2.0, 7 } };
	const auto panel = ChatHudRules::BuildTyping(talk, std::nullopt, false);
	REQUIRE(panel && panel->lines.size() == 4);
	CHECK(!panel->lines[0].mention);  // the server's and our own never are
	CHECK(!panel->lines[1].mention);
	CHECK(panel->lines[2].mention);
	CHECK(!panel->lines[3].mention);

	// Hidden six seconds ago: the two lines from zed since are unread; the server's and our own are not counted.
	CHECK(ChatHudRules::Unread(talk, 6.0) == 2);
	CHECK(ChatHudRules::Unread(talk, 3.0) == 1);
	CHECK(ChatHudRules::Unread(talk, 1.0) == 0);
	CHECK(ChatHudRules::Unread(talk, 100.0) == 2);
	CHECK(ChatHudRules::Unread({}, 100.0) == 0);
	const auto hidden = ChatHudRules::BuildTyping(talk, std::nullopt, false, {}, "Y", {}, Scene{ .hidden = true, .unread = 2 });
	REQUIRE(hidden.has_value());
	CHECK(hidden->lines.empty());
	CHECK(hidden->badge == "New messages: 2 - Shift + Y to show");
	CHECK(!ChatHudRules::BuildTyping(talk, std::nullopt, false, {}, "Y", {}, Scene{ .hidden = true, .unread = 0 }));
	CHECK(ChatHudRules::BuildTyping(talk, std::nullopt, false, {}, "Y", {}, Scene{ .unread = 2 })->badge.empty());  // not hidden: the lines themselves show
	CHECK(ChatHudRules::BuildTyping(talk, ChatHudRules::Typing{}, false, {}, "Y", {}, Scene{ .hidden = true, .unread = 2 })->badge.empty());  // open: they are being read
	CHECK(!ChatHudRules::BuildTyping(talk, std::nullopt, false, {}, "Y", {}, Scene{ .busy = true, .hidden = true, .unread = 2 }));
	// The badge has its own row in the box.
	const auto with = ChatHudRules::LayOut(*hidden, 0, 0, {}, 0, 0, 21.0);
	const auto without = ChatHudRules::LayOut(*ChatHudRules::BuildTyping(talk, ChatHudRules::Typing{}, false), 0, 0, {}, 0, 0, 21.0);
	CHECK(with.height == ChatHudRules::PAD_Y * 2.0 + 21.0);
	CHECK(with.badgeTop == ChatHudRules::PAD_Y);
	CHECK(without.height == ChatHudRules::PAD_Y * 2.0);
}

TEST("chat notices: a whisper has a sound of its own, heard as soon as a mention is")
{
	using namespace std::chrono_literals;
	ChatNotices::Sounds sounds;
	const auto          t0 = ChatNotices::Clock::time_point{} + 1h;
	CHECK(sounds.Pick(true, false, false, false, t0, true) == ChatNotices::Sound::kWhisper);
	CHECK(sounds.Pick(true, false, false, false, t0 + 100ms, true) == ChatNotices::Sound::kNone);  // not twice at once
	CHECK(sounds.Pick(true, false, false, false, t0 + ChatNotices::MENTION_GAP, true) == ChatNotices::Sound::kWhisper);
	CHECK(sounds.Pick(true, false, true, false, t0 + 10s, true) == ChatNotices::Sound::kNone);  // our own, come back
	CHECK(sounds.Pick(false, false, false, false, t0 + 20s, true) == ChatNotices::Sound::kNone);  // sounds off
	CHECK(std::string_view{ ChatNotices::SoundName(ChatNotices::Sound::kWhisper) } != ChatNotices::SoundName(ChatNotices::Sound::kMention));
	CHECK(std::string_view{ ChatNotices::SoundName(ChatNotices::Sound::kWhisper) } != ChatNotices::SoundName(ChatNotices::Sound::kMessage));
}

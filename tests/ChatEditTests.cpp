// Fallout 4 Online: the line being typed in the chat box (src/game/ChatEdit.h).

#include "Test.h"

#include "game/ChatEdit.h"
#include "game/ChatHudRules.h"

namespace
{
	ChatEdit::State Typed(std::string_view a_text)
	{
		ChatEdit::State state;
		for (const unsigned char c : a_text) {
			ChatEdit::Type(state, c, 160);
		}
		return state;
	}

	bool Press(ChatEdit::State& a_state, std::uint32_t a_key, const std::vector<std::string>& a_names = {}, std::size_t a_talk = 0)
	{
		return ChatEdit::Key(a_state, a_key, a_names, 160, a_talk);
	}
}

TEST("chat line: typing goes in at the cursor, which the arrows, Home and End move")
{
	auto line = Typed("helo");
	CHECK(line.text == "helo");
	CHECK(line.cursor == 4);
	CHECK(Press(line, ChatEdit::KEY_LEFT));
	CHECK(ChatEdit::Type(line, 'l', 160));
	CHECK(line.text == "hello");
	CHECK(line.cursor == 4);
	CHECK(Press(line, ChatEdit::KEY_HOME));
	CHECK(line.cursor == 0);
	CHECK(!Press(line, ChatEdit::KEY_LEFT));  // nowhere to go: nothing to draw again
	CHECK(!Press(line, ChatEdit::KEY_HOME));
	CHECK(ChatEdit::Type(line, 'O', 160));
	CHECK(line.text == "Ohello");
	CHECK(Press(line, ChatEdit::KEY_END));
	CHECK(line.cursor == 6);
	CHECK(!Press(line, ChatEdit::KEY_RIGHT));
	// What doesn't type stays out, as does anything past the limit.
	CHECK(!ChatEdit::Type(line, '\n', 160));
	CHECK(!ChatEdit::Type(line, '<', 160));
	CHECK(!ChatEdit::Type(line, 0x263A, 160));
	CHECK(!ChatEdit::Type(line, 'x', 6));
	CHECK(line.text == "Ohello");
}

TEST("chat line: Backspace takes the character before the cursor, Delete the one after")
{
	auto line = Typed("abcd");
	Press(line, ChatEdit::KEY_LEFT);
	Press(line, ChatEdit::KEY_LEFT);
	CHECK(Press(line, ChatEdit::KEY_BACKSPACE));
	CHECK(line.text == "acd");
	CHECK(line.cursor == 1);
	CHECK(Press(line, ChatEdit::KEY_DELETE));
	CHECK(line.text == "ad");
	CHECK(line.cursor == 1);
	Press(line, ChatEdit::KEY_END);
	CHECK(!Press(line, ChatEdit::KEY_DELETE));
	Press(line, ChatEdit::KEY_HOME);
	CHECK(!Press(line, ChatEdit::KEY_BACKSPACE));
	CHECK(line.text == "ad");
}

TEST("chat line: Up brings back the lines sent, Down the way back to what was being typed")
{
	ChatEdit::State line;
	CHECK(!Press(line, ChatEdit::KEY_UP));  // nothing sent yet
	for (const auto text : { "one", "two", "two", "   ", "three" }) {
		for (const unsigned char c : std::string_view{ text }) {
			ChatEdit::Type(line, c, 160);
		}
		CHECK(ChatEdit::Send(line) == text);
		CHECK(line.text.empty());
	}
	CHECK((line.history == std::vector<std::string>{ "one", "two", "three" }));  // not twice in a row, nor an empty one
	for (const unsigned char c : std::string_view{ "draft" }) {
		ChatEdit::Type(line, c, 160);
	}
	CHECK(Press(line, ChatEdit::KEY_UP));
	CHECK(line.text == "three");
	CHECK(line.cursor == 5);
	CHECK(Press(line, ChatEdit::KEY_UP));
	CHECK(Press(line, ChatEdit::KEY_UP));
	CHECK(line.text == "one");
	CHECK(!Press(line, ChatEdit::KEY_UP));  // the oldest
	CHECK(Press(line, ChatEdit::KEY_DOWN));
	CHECK(line.text == "two");
	CHECK(Press(line, ChatEdit::KEY_DOWN));
	CHECK(Press(line, ChatEdit::KEY_DOWN));
	CHECK(line.text == "draft");
	CHECK(!Press(line, ChatEdit::KEY_DOWN));
	// Only so many are kept.
	for (int i = 0; i < 30; ++i) {
		line.text = std::format("line {}", i);
		ChatEdit::Send(line);
	}
	CHECK(line.history.size() == ChatEdit::HISTORY);
	CHECK(line.history.back() == "line 29");
}

TEST("chat line: Esc keeps the line for the next time; sending clears it")
{
	auto line = Typed("not yet");
	line.scroll = 8;
	ChatEdit::Close(line);
	CHECK(line.text == "not yet");
	CHECK(line.cursor == 7);
	CHECK(line.scroll == 0);
	CHECK(ChatEdit::Send(line) == "not yet");
	CHECK(line.text.empty());
	CHECK(line.cursor == 0);
}

TEST("chat line: Tab finishes a player's name, and goes on to the next match")
{
	const std::vector<std::string> names{ "Nora", "Nick", "amy" };
	auto line = Typed("hi n");
	CHECK(Press(line, ChatEdit::KEY_TAB, names));
	CHECK(line.text == "hi Nora");
	CHECK(line.cursor == 7);
	CHECK(Press(line, ChatEdit::KEY_TAB, names));
	CHECK(line.text == "hi Nick");
	CHECK(Press(line, ChatEdit::KEY_TAB, names));
	CHECK(line.text == "hi Nora");  // round again
	// Typing ends it: the next Tab starts from the new word.
	ChatEdit::Type(line, ' ', 160);
	ChatEdit::Type(line, 'a', 160);
	CHECK(Press(line, ChatEdit::KEY_TAB, names));
	CHECK(line.text == "hi Nora amy");
	// No match, or nothing typed: nothing happens.
	auto none = Typed("hi z");
	CHECK(!Press(none, ChatEdit::KEY_TAB, names));
	CHECK(none.text == "hi z");
	auto empty = Typed("hi ");
	CHECK(!Press(empty, ChatEdit::KEY_TAB, names));
	// In the middle of a line the rest stays where it was.
	auto middle = Typed("n there");
	middle.cursor = 1;
	CHECK(Press(middle, ChatEdit::KEY_TAB, names));
	CHECK(middle.text == "Nora there");
	CHECK(middle.cursor == 4);
	// Never past the limit.
	auto full = Typed("n");
	CHECK(!ChatEdit::Key(full, ChatEdit::KEY_TAB, names, 3, 0));
	CHECK(full.text == "n");
}

TEST("chat line: Tab finishes a command, and the commands that match show under the line")
{
	auto line = Typed("!pa");
	CHECK((ChatEdit::Suggestions(line) == std::vector<std::string>{ "!party invite", "!party accept", "!party leave" }));
	CHECK(Press(line, ChatEdit::KEY_TAB));
	CHECK(line.text == "!party invite");
	CHECK(Press(line, ChatEdit::KEY_TAB));
	CHECK(line.text == "!party accept");
	CHECK(ChatEdit::Suggestions(line).empty());  // typed whole: nothing left to suggest
	auto slash = Typed("/ti");
	CHECK(Press(slash, ChatEdit::KEY_TAB));
	CHECK(slash.text == "/tips");
	// Past the command's word, Tab is for names again.
	auto mail = Typed("!mail n");
	CHECK(Press(mail, ChatEdit::KEY_TAB, { "Nora" }));
	CHECK(mail.text == "!mail Nora");
	// A plain line suggests nothing; a bare ! lists the first few.
	CHECK(ChatEdit::Suggestions(Typed("hello")).empty());
	CHECK(ChatEdit::Suggestions(Typed("")).empty());
	CHECK(ChatEdit::Suggestions(Typed("!")).size() == ChatEdit::SUGGESTIONS);
	CHECK(ChatEdit::Suggestions(Typed("!zzz")).empty());
	// Every command is one the line can hold, and none is there twice.
	for (const auto command : ChatEdit::COMMANDS) {
		CHECK(command.size() > 1);
		CHECK(command.front() == '!' || command.front() == '/');
		CHECK(std::ranges::count(ChatEdit::COMMANDS, command) == 1);
	}
}

TEST("chat line: Page Up scrolls the talk back, never past its oldest line; the counter shows near the limit")
{
	ChatEdit::State line;
	CHECK(!Press(line, ChatEdit::KEY_PAGE_UP, {}, 0));
	CHECK(!Press(line, ChatEdit::KEY_PAGE_UP, {}, 1));
	CHECK(Press(line, ChatEdit::KEY_PAGE_UP, {}, 10));
	CHECK(line.scroll == ChatEdit::SCROLL_STEP);
	CHECK(Press(line, ChatEdit::KEY_PAGE_UP, {}, 10));
	CHECK(Press(line, ChatEdit::KEY_PAGE_UP, {}, 10));
	CHECK(line.scroll == 9);
	CHECK(!Press(line, ChatEdit::KEY_PAGE_UP, {}, 10));
	CHECK(Press(line, ChatEdit::KEY_PAGE_DOWN, {}, 10));
	CHECK(line.scroll == 5);
	CHECK(Press(line, ChatEdit::KEY_PAGE_DOWN, {}, 10));
	CHECK(Press(line, ChatEdit::KEY_PAGE_DOWN, {}, 10));
	CHECK(line.scroll == 0);
	CHECK(!Press(line, ChatEdit::KEY_PAGE_DOWN, {}, 10));
	CHECK(ChatEdit::Counter(Typed("short"), 160).empty());
	CHECK(ChatEdit::Counter(Typed(std::string(120, 'a')), 160) == "120/160");
	CHECK(ChatEdit::Counter(Typed(std::string(119, 'a')), 160).empty());
	// The keys the chat box hands over are the ones that do something here.
	for (const auto key : { ChatEdit::KEY_TAB, ChatEdit::KEY_PAGE_UP, ChatEdit::KEY_PAGE_DOWN, ChatEdit::KEY_END, ChatEdit::KEY_HOME, ChatEdit::KEY_LEFT, ChatEdit::KEY_UP,
			 ChatEdit::KEY_RIGHT, ChatEdit::KEY_DOWN, ChatEdit::KEY_DELETE }) {
		CHECK(ChatEdit::Edits(key));
	}
	CHECK(!ChatEdit::Edits('A'));
	CHECK(!ChatEdit::Edits(0x0D));  // Enter sends
	CHECK(!ChatEdit::Edits(0x1B));  // Esc closes
}

TEST("chat box: the cursor shows inside the line, the note under it, and a scrolled talk says so")
{
	using ChatHudRules::Entry;
	const auto end = ChatHudRules::BuildTyping({}, ChatHudRules::Typing{ "hello", "", "", 0 }, true);
	CHECK(end->input == "Say: hello_");
	const auto inside = ChatHudRules::BuildTyping({}, ChatHudRules::Typing{ "hel", "lo", "", 0 }, false);
	CHECK(inside->input == "Say: hel|lo");
	CHECK(*inside == *ChatHudRules::BuildTyping({}, ChatHudRules::Typing{ "hel", "lo", "", 0 }, true));  // a bar that stays: no redraw for a blink
	const auto noted = ChatHudRules::BuildTyping({}, ChatHudRules::Typing{ "!pa", "", "!party invite   !party accept", 0 }, false);
	CHECK(noted->hint == "!party invite   !party accept");
	std::vector<Entry> talk;
	for (int i = 0; i < 20; ++i) {
		talk.push_back({ "amy", std::format("line {}", i), false, 100.0 });
	}
	const auto back = ChatHudRules::BuildTyping(talk, ChatHudRules::Typing{ "", "", "", 4 }, false);
	CHECK(back->lines.back().text == "line 15");
	CHECK(back->lines.size() == ChatHudRules::TYPING_LINES);
	CHECK(back->hint == "Older messages - Page Down for the newest");
	// Scrolled further than there is talk: the oldest line is still there.
	const auto far = ChatHudRules::BuildTyping(talk, ChatHudRules::Typing{ "", "", "", 500 }, false);
	CHECK(far->lines.size() == 1);
	CHECK(far->lines.back().text == "line 0");
	CHECK(ChatHudRules::BuildTyping({}, ChatHudRules::Typing{ "", "", "", 3 }, false)->lines.empty());
}

TEST("chat line: Tab on an empty line starts a whisper back, and the channel words are among the commands")
{
	ChatEdit::State line;
	CHECK(ChatEdit::Key(line, ChatEdit::KEY_TAB, { "Nora" }, 160, 0));
	CHECK(line.text == "/r ");
	CHECK(line.cursor == 3);
	CHECK(!ChatEdit::Key(line, ChatEdit::KEY_TAB, { "Nora" }, 160, 0));  // not empty now: Tab is for names, and none is started
	CHECK(line.text == "/r ");
	ChatEdit::State tiny;
	CHECK(!ChatEdit::Key(tiny, ChatEdit::KEY_TAB, {}, 2, 0));  // no room for it
	CHECK(tiny.text.empty());
	for (const auto word : { "/p", "/c", "/t", "/w", "/r", "/g" }) {
		CHECK(std::ranges::count(ChatEdit::COMMANDS, std::string_view{ word }) == 1);
	}
}

TEST("chat edit: plain talk is told from a command for the game or the server")
{
	CHECK(ChatEdit::IsTalk("hello"));
	CHECK(ChatEdit::IsTalk("  hello"));
	CHECK(ChatEdit::IsTalk("1/2"));
	CHECK(!ChatEdit::IsTalk(""));
	CHECK(!ChatEdit::IsTalk("   "));
	CHECK(!ChatEdit::IsTalk("/w amy psst"));
	CHECK(!ChatEdit::IsTalk("!daily"));
	CHECK(!ChatEdit::IsTalk(" /chat hide"));
}

#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Fallout 4 Online: the line being typed in the chat box (ChatHud), kept free of the game so it can be tested: a
// cursor that moves inside the line, the lines sent before (Up and Down), names and commands finished by Tab, the
// commands that match what is typed so far, and how far back the talk is scrolled. The text is plain ASCII (what the
// chat box lets through), so a character is a byte.
namespace ChatEdit
{
	// Windows virtual keys, as the game's input events carry them.
	inline constexpr std::uint32_t KEY_BACKSPACE = 0x08, KEY_TAB = 0x09, KEY_PAGE_UP = 0x21, KEY_PAGE_DOWN = 0x22, KEY_END = 0x23, KEY_HOME = 0x24, KEY_LEFT = 0x25, KEY_UP = 0x26,
								   KEY_RIGHT = 0x27, KEY_DOWN = 0x28, KEY_DELETE = 0x2E;

	inline constexpr std::size_t HISTORY = 20;        // lines sent that Up brings back
	inline constexpr std::size_t SCROLL_STEP = 4;     // lines of talk a Page Up goes back
	inline constexpr std::size_t COUNTER_FROM = 40;   // the counter shows with this many characters left or fewer
	inline constexpr std::size_t SUGGESTIONS = 6;     // commands listed under the line

	// The keys the line takes besides what types (the chat box's menu hands them over, held ones again and again).
	[[nodiscard]] constexpr bool Edits(std::uint32_t a_key)
	{
		return a_key == KEY_TAB || a_key == KEY_PAGE_UP || a_key == KEY_PAGE_DOWN || a_key == KEY_END || a_key == KEY_HOME || a_key == KEY_LEFT || a_key == KEY_UP || a_key == KEY_RIGHT ||
			   a_key == KEY_DOWN || a_key == KEY_DELETE;
	}

	// The commands Tab finishes and the list under the line shows: the server's own ('!') and the game's ('/').
	inline constexpr std::array<std::string_view, 58> COMMANDS{ "!help", "!me", "!top", "!events", "!players", "!pvp on", "!pvp off", "!wanted", "!party invite", "!party accept",
		"!party leave", "!clan", "!c", "!mail", "!board", "!daily", "!season", "!news", "!karma", "!titles", "!emotes", "!shield", "!wave", "!dance", "!cheer", "!salute", "!laugh", "!bow",
		"!shrug", "!thumbsup", "!facepalm", "!sit", "/stats", "/quests", "/bounty", "/roll", "/tips", "/chat", "/me", "/mute", "/unmute", "/ignore", "/unignore", "/p", "/c", "/t", "/w", "/r", "/g",
		"!lfg", "!report", "/friend", "/unfriend", "/friends", "/item", "/loc", "/help", "/quest" };

	inline constexpr std::string_view REPLY = "/r ";  // what Tab on an empty line types

	// Whether a line being typed is talk the others will read: something typed, and not a command for the game ("/w
	// amy ...", "/chat ...") or the server ("!daily"). "/me" and the channels' "/p" are talk too, but say nothing here:
	// who is typing is only said of plain lines.
	[[nodiscard]] inline bool IsTalk(std::string_view a_text)
	{
		const auto first = a_text.find_first_not_of(' ');
		return first != std::string_view::npos && a_text[first] != '/' && a_text[first] != '!';
	}

	struct State
	{
		std::string              text;
		std::size_t              cursor = 0;   // before this character; text.size() = at the end
		std::vector<std::string> history;      // oldest first
		std::optional<std::size_t> historyAt;  // which of them shows (Up and Down)
		std::string              draft;        // what was typed before Up was pressed
		std::size_t              scroll = 0;   // newest lines of the talk scrolled past (Page Up)
		// Tab pressed again goes to the next match: what was typed (the word's start and the letters), and which match shows.
		std::size_t              tabStart = 0;
		std::string              tabTyped;
		std::size_t              tabIndex = 0;
		bool                     tabbing = false;
	};

	[[nodiscard]] inline bool StartsWithNoCase(std::string_view a_text, std::string_view a_start)
	{
		return a_text.size() >= a_start.size() &&
			   std::equal(a_start.begin(), a_start.end(), a_text.begin(), [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); });
	}

	// The commands that start with what is typed, when the line is a command still on its first words.
	[[nodiscard]] inline std::vector<std::string> Suggestions(const State& a_state)
	{
		std::vector<std::string> list;
		if (a_state.text.empty() || (a_state.text.front() != '!' && a_state.text.front() != '/')) {
			return list;
		}
		for (const auto command : COMMANDS) {
			if (StartsWithNoCase(command, a_state.text) && command != a_state.text && list.size() < SUGGESTIONS) {
				list.emplace_back(command);
			}
		}
		return list;
	}

	// A character typed at the cursor. False when it doesn't go in (not plain text, or the line is full).
	inline bool Type(State& a_state, std::uint32_t a_character, std::size_t a_max)
	{
		if (a_character < 0x20 || a_character > 0x7E || a_character == '<' || a_character == '>' || a_state.text.size() >= a_max) {
			return false;
		}
		a_state.cursor = (std::min)(a_state.cursor, a_state.text.size());
		a_state.text.insert(a_state.text.begin() + static_cast<std::ptrdiff_t>(a_state.cursor), static_cast<char>(a_character));
		++a_state.cursor;
		a_state.tabbing = false;
		a_state.historyAt.reset();
		return true;
	}

	// Tab: the word the cursor ends is finished to the next match: a command when the line starts as one and the
	// cursor is still in it, else a player's name.
	inline bool Complete(State& a_state, const std::vector<std::string>& a_names, std::size_t a_max)
	{
		if (!a_state.tabbing) {
			const auto before = std::string_view{ a_state.text }.substr(0, a_state.cursor);
			const bool command = !before.empty() && (before.front() == '!' || before.front() == '/') && before.find(' ') == std::string_view::npos;
			const auto space = before.find_last_of(' ');
			a_state.tabStart = command || space == std::string_view::npos ? 0 : space + 1;
			a_state.tabTyped = std::string{ before.substr(a_state.tabStart) };
			a_state.tabIndex = 0;
			if (a_state.tabTyped.empty()) {
				return false;
			}
		}
		std::vector<std::string> matches;
		if (a_state.tabStart == 0 && (a_state.tabTyped.front() == '!' || a_state.tabTyped.front() == '/')) {
			for (const auto command : COMMANDS) {
				if (StartsWithNoCase(command, a_state.tabTyped)) {
					matches.emplace_back(command);
				}
			}
		} else {
			for (const auto& name : a_names) {
				if (StartsWithNoCase(name, a_state.tabTyped)) {
					matches.push_back(name);
				}
			}
		}
		if (matches.empty()) {
			a_state.tabbing = false;
			return false;
		}
		const auto& match = matches[a_state.tabIndex % matches.size()];
		const auto  rest = a_state.text.substr((std::min)(a_state.cursor, a_state.text.size()));
		auto        next = a_state.text.substr(0, a_state.tabStart) + match + rest;
		if (next.size() > a_max) {
			return false;
		}
		a_state.text = std::move(next);
		a_state.cursor = a_state.tabStart + match.size();
		a_state.tabbing = true;
		++a_state.tabIndex;
		return true;
	}

	// A key that edits. True when anything changed (the box is drawn again).
	inline bool Key(State& a_state, std::uint32_t a_key, const std::vector<std::string>& a_names, std::size_t a_max, std::size_t a_talk)
	{
		a_state.cursor = (std::min)(a_state.cursor, a_state.text.size());
		if (a_key == KEY_TAB) {
			// On an empty line: the start of a whisper back to whoever whispered last, in one key.
			if (a_state.text.empty() && REPLY.size() <= a_max) {
				a_state.text = REPLY;
				a_state.cursor = a_state.text.size();
				a_state.tabbing = false;
				return true;
			}
			return Complete(a_state, a_names, a_max);
		}
		a_state.tabbing = false;
		switch (a_key) {
		case KEY_BACKSPACE:
			if (a_state.cursor == 0) {
				return false;
			}
			a_state.text.erase(a_state.cursor - 1, 1);
			--a_state.cursor;
			a_state.historyAt.reset();
			return true;
		case KEY_DELETE:
			if (a_state.cursor >= a_state.text.size()) {
				return false;
			}
			a_state.text.erase(a_state.cursor, 1);
			a_state.historyAt.reset();
			return true;
		case KEY_LEFT:
			return a_state.cursor > 0 ? (--a_state.cursor, true) : false;
		case KEY_RIGHT:
			return a_state.cursor < a_state.text.size() ? (++a_state.cursor, true) : false;
		case KEY_HOME:
			return std::exchange(a_state.cursor, 0) != 0;
		case KEY_END:
			return std::exchange(a_state.cursor, a_state.text.size()) != a_state.text.size();
		case KEY_UP:
			if (a_state.history.empty() || a_state.historyAt == 0) {
				return false;
			}
			if (!a_state.historyAt) {
				a_state.draft = a_state.text;
				a_state.historyAt = a_state.history.size();
			}
			--*a_state.historyAt;
			a_state.text = a_state.history[*a_state.historyAt];
			a_state.cursor = a_state.text.size();
			return true;
		case KEY_DOWN:
			if (!a_state.historyAt) {
				return false;
			}
			if (++*a_state.historyAt >= a_state.history.size()) {
				a_state.historyAt.reset();
				a_state.text = a_state.draft;
			} else {
				a_state.text = a_state.history[*a_state.historyAt];
			}
			a_state.cursor = a_state.text.size();
			return true;
		case KEY_PAGE_UP:
			{
				const auto most = a_talk > 0 ? a_talk - 1 : 0;  // the oldest line always stays in sight
				const auto next = (std::min)(a_state.scroll + SCROLL_STEP, most);
				return std::exchange(a_state.scroll, next) != next;
			}
		case KEY_PAGE_DOWN:
			{
				const auto next = a_state.scroll > SCROLL_STEP ? a_state.scroll - SCROLL_STEP : 0;
				return std::exchange(a_state.scroll, next) != next;
			}
		default:
			return false;
		}
	}

	// The line was sent: it is kept for Up (not twice in a row, nor an empty one) and the line is clear again.
	inline std::string Send(State& a_state)
	{
		auto sent = std::exchange(a_state.text, {});
		if (sent.find_first_not_of(' ') != std::string::npos && (a_state.history.empty() || a_state.history.back() != sent)) {
			a_state.history.push_back(sent);
			if (a_state.history.size() > HISTORY) {
				a_state.history.erase(a_state.history.begin());
			}
		}
		a_state.cursor = 0;
		a_state.historyAt.reset();
		a_state.draft.clear();
		a_state.scroll = 0;
		a_state.tabbing = false;
		return sent;
	}

	// The box was closed without sending (Esc): the line stays as a draft for the next time; the talk is back at its end.
	inline void Close(State& a_state)
	{
		a_state.scroll = 0;
		a_state.tabbing = false;
		a_state.historyAt.reset();
	}

	// "134/160", once the line is nearly full; else "".
	[[nodiscard]] inline std::string Counter(const State& a_state, std::size_t a_max)
	{
		return a_state.text.size() + COUNTER_FROM >= a_max ? std::to_string(a_state.text.size()) + "/" + std::to_string(a_max) : std::string{};
	}
}

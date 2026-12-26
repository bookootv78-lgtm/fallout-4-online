#pragma once

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Fallout 4 Online: how a bot player gets on with the others (bot/main.cpp --social). Kept free of the network so it can
// be tested. No mind of its own here: these are the rules a bot keeps with nobody deciding for it.
//
// - Text chat: it greets whoever joins, and answers a line that greets it or names it. It never answers an answer of
//   its own kind twice in a row to the same player (two bots would go on for ever), and not the server's lines.
// - Parties: it takes an invitation ("!party accept") unless it dislikes who asks. Who it dislikes is in its opinions
//   file, one player a line: "name|score" (below 0: disliked), kept by whoever runs it from what happened before.
//   Bots ask each other: of two, the one with the lower player ID asks, once.
// - Aloud or typed: it speaks aloud (a recorded line: common/BotLines.h) only to someone near enough to hear, in the same
//   place; to anyone else it types.
namespace BotSocial
{
	using Clock = std::chrono::steady_clock;

	inline constexpr float EARSHOT = 1500.0f;  // units (a person is about 128 tall): about a room and a half
	inline constexpr auto  ANSWER_GAP = std::chrono::seconds(20);  // between two answers to the same player
	// A line said aloud is typed as well this long after someone out of earshot wrote in the text chat.
	inline constexpr auto  CHAT_OWED_FOR = std::chrono::seconds(90);

	[[nodiscard]] inline std::string Lower(std::string_view a_text)
	{
		std::string out(a_text);
		std::ranges::transform(out, out.begin(), [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return out;
	}

	// ---- opinions ----------------------------------------------------------------------------------------------------

	// "name|score" a line; "#" a comment. A name twice: the last counts. A line that is neither is left out.
	[[nodiscard]] inline std::map<std::string, int> ParseOpinions(std::string_view a_text)
	{
		std::map<std::string, int> out;
		while (!a_text.empty()) {
			const auto end = a_text.find('\n');
			auto       line = a_text.substr(0, end);
			a_text.remove_prefix(end == std::string_view::npos ? a_text.size() : end + 1);
			while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
				line.remove_suffix(1);
			}
			const auto bar = line.rfind('|');
			if (line.empty() || line.front() == '#' || bar == std::string_view::npos || bar == 0) {
				continue;
			}
			int        score = 0;
			bool       negative = false;
			auto       digits = line.substr(bar + 1);
			while (!digits.empty() && digits.front() == ' ') {
				digits.remove_prefix(1);
			}
			if (!digits.empty() && (digits.front() == '-' || digits.front() == '+')) {
				negative = digits.front() == '-';
				digits.remove_prefix(1);
			}
			if (digits.empty() || digits.size() > 6 || !std::ranges::all_of(digits, [](const unsigned char c) { return std::isdigit(c) != 0; })) {
				continue;
			}
			for (const char c : digits) {
				score = score * 10 + (c - '0');
			}
			auto name = line.substr(0, bar);
			while (!name.empty() && name.back() == ' ') {
				name.remove_suffix(1);
			}
			out[Lower(name)] = negative ? -score : score;
		}
		return out;
	}

	[[nodiscard]] inline bool Dislikes(const std::map<std::string, int>& a_opinions, std::string_view a_name)
	{
		const auto it = a_opinions.find(Lower(a_name));
		return it != a_opinions.end() && it->second < 0;
	}

	// ---- parties -----------------------------------------------------------------------------------------------------

	// Who the server says invites us ("<name> invites you to their party: ..."), or nothing: any other line.
	[[nodiscard]] inline std::optional<std::string> InviterIn(std::string_view a_serverLine)
	{
		constexpr std::string_view MARK = " invites you to their party";
		const auto at = a_serverLine.find(MARK);
		if (at == std::string_view::npos || at == 0) {
			return std::nullopt;
		}
		return std::string(a_serverLine.substr(0, at));
	}

	// What a bot types back to an invitation: it joins, or says why not (a line of chat, never the command).
	[[nodiscard]] inline std::string AnswerToInvite(const std::map<std::string, int>& a_opinions, std::string_view a_inviter)
	{
		return Dislikes(a_opinions, a_inviter) ? std::format("no thanks, {}. not after last time.", a_inviter) : std::string("!party accept");
	}

	// Of two bots, which asks the other into a party: the one with the lower player ID (so only one of them does).
	[[nodiscard]] constexpr bool AsksFirst(std::uint32_t a_ours, std::uint32_t a_theirs)
	{
		return a_ours != 0 && a_theirs != 0 && a_ours < a_theirs;
	}

	// ---- text chat ---------------------------------------------------------------------------------------------------

	[[nodiscard]] inline bool Mentions(std::string_view a_text, std::string_view a_word)
	{
		const auto text = Lower(a_text);
		const auto word = Lower(a_word);
		if (word.empty()) {
			return false;
		}
		for (auto at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) {
			const bool before = at == 0 || !std::isalnum(static_cast<unsigned char>(text[at - 1]));
			const bool after = at + word.size() >= text.size() || !std::isalnum(static_cast<unsigned char>(text[at + word.size()]));
			if (before && after) {
				return true;
			}
		}
		return false;
	}

	[[nodiscard]] inline bool Greets(std::string_view a_text)
	{
		for (const std::string_view word : { "hi", "hello", "hey", "yo", "sup", "howdy" }) {
			if (Mentions(a_text, word)) {
				return true;
			}
		}
		return false;
	}

	struct Chat
	{
		std::string                              ourName;
		std::map<std::uint32_t, Clock::time_point> answered;  // when each player last got an answer

		// What to type back to a line of chat, or nothing. Never to the server (player 0), to ourselves, to a command, or
		// to the same player again within ANSWER_GAP (which is also what ends two bots answering each other).
		// A greeting that names somebody else and not us (a_others: the other players' names) is theirs to answer.
		[[nodiscard]] std::optional<std::string> Answer(std::uint32_t a_from, std::string_view a_fromName, std::string_view a_text, std::uint32_t a_ourId, Clock::time_point a_now,
			const std::vector<std::string>& a_others = {})
		{
			if (a_from == 0 || a_from == a_ourId || a_text.starts_with('!')) {
				return std::nullopt;
			}
			const bool named = Mentions(a_text, ourName);
			if (!named && !Greets(a_text)) {
				return std::nullopt;
			}
			if (!named && std::ranges::any_of(a_others, [&](const std::string& a_name) { return a_name != a_fromName && Mentions(a_text, a_name); })) {
				return std::nullopt;
			}
			if (const auto last = answered.find(a_from); last != answered.end() && a_now - last->second < ANSWER_GAP) {
				return std::nullopt;
			}
			answered[a_from] = a_now;
			if (Greets(a_text)) {
				return std::format("hey {}", a_fromName);
			}
			return std::format("yeah {}?", a_fromName);
		}
	};

	// ---- when whoever speaks for it says nothing ------------------------------------------------------------------------

	// A bot player whose words a program decides (--chat-answers 0) still answers a greeting, or a line that names it,
	// when that program has said nothing in time: a player who says hi is never left with no answer at all. The answer
	// is held; a line of the program's own drops it (the program answered). A greeting that names nobody is answered by
	// two bot players at most: each waits a little longer than the last, and one that has heard two others speak since
	// keeps quiet.
	struct Held
	{
		std::string       text;
		std::uint32_t     to = 0;        // who is answered
		bool              named = false; // their line named us: ours to answer whoever else speaks
		Clock::time_point due{};
		int               othersSpoke = 0;  // lines of chat from anyone but them since
	};

	// How long a bot player waits past the wait given, by its player ID: no two answer at the same moment.
	[[nodiscard]] constexpr std::chrono::milliseconds Turn(std::uint32_t a_ourId)
	{
		return std::chrono::milliseconds((a_ourId * 2654435761u >> 16) % 6000);
	}

	struct Silence
	{
		std::optional<Held> held;

		void Hold(std::string a_text, std::uint32_t a_to, bool a_named, Clock::time_point a_due)
		{
			held = Held{ std::move(a_text), a_to, a_named, a_due, 0 };
		}

		// A line of chat was heard from another player (before Hold, for the line that is answered).
		void Heard(std::uint32_t a_from)
		{
			if (held && a_from != 0 && a_from != held->to) {
				++held->othersSpoke;
			}
		}

		// Whoever speaks for the bot said something: nothing is owed.
		void Spoken() { held.reset(); }

		// What to type now, or nothing (not due yet, nothing held, or enough others answered).
		[[nodiscard]] std::optional<std::string> Due(Clock::time_point a_now)
		{
			if (!held || a_now < held->due) {
				return std::nullopt;
			}
			auto       text = std::move(held->text);
			const bool quiet = !held->named && held->othersSpoke >= 2;
			held.reset();
			return quiet ? std::nullopt : std::optional<std::string>{ std::move(text) };
		}
	};

	// ---- aloud or typed ----------------------------------------------------------------------------------------------

	struct Where
	{
		std::uint32_t cell = 0;
		std::uint32_t worldspace = 0;
		float         x = 0.0f, y = 0.0f, z = 0.0f;
	};

	// Whether someone there hears what is said here: the same place (the same interior, or both outside in the same
	// worldspace) and within EARSHOT.
	[[nodiscard]] inline bool Hears(const Where& a_speaker, const Where& a_other)
	{
		if (a_speaker.cell != a_other.cell || (a_speaker.cell == 0 && a_speaker.worldspace != a_other.worldspace)) {
			return false;
		}
		const float dx = a_speaker.x - a_other.x, dy = a_speaker.y - a_other.y, dz = a_speaker.z - a_other.z;
		return dx * dx + dy * dy + dz * dz <= EARSHOT * EARSHOT;
	}

	// Who wrote in the text chat lately. A line said aloud is owed to the text chat as well while ANY of them is too far
	// to hear it: not only whoever wrote last (a bot player standing beside us that answered in between is near, and
	// the player across the map who asked would then read nothing of what comes after).
	struct ChatWriters
	{
		std::map<std::uint32_t, Clock::time_point> wrote;  // when each player last wrote in the text chat

		void Wrote(std::uint32_t a_player, Clock::time_point a_now) { wrote[a_player] = a_now; }
		void Left(std::uint32_t a_player) { wrote.erase(a_player); }

		// a_hears(player): whether that player is near enough to hear us (false for one we know no place of).
		template <class Hears>
		[[nodiscard]] bool OwedInChat(Clock::time_point a_now, Hears&& a_hears)
		{
			std::erase_if(wrote, [&](const auto& a_entry) { return a_now - a_entry.second >= CHAT_OWED_FOR; });
			return std::ranges::any_of(wrote, [&](const auto& a_entry) { return !a_hears(a_entry.first); });
		}
	};
}

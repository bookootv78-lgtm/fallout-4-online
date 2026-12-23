#pragma once

// Fallout 4 Online: the world's news in chat (the event channel of common/ChatChannels.h): who joined and left, who
// reached a level or went down, kills, the server's events, bounties, the leaderboard, daily rewards, patch notes,
// seasons and restart warnings. Each line has a kind, so a player's chat box can leave the kinds they don't care for
// out ("/chat events deaths off"). Pure: the server writes the lines here and the game reads the kinds.

#include <array>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ChatEvents
{
	// On the wire (ChatTagged::kind), so a value keeps its meaning: new kinds go at the end.
	enum class Kind : std::uint8_t
	{
		kNone = 0,
		kJoin = 1,   // joined, left
		kKill,       // kill counts and PvP
		kLevel,      // a player reached a level
		kDeath,      // a player went down
		kWorld,      // the server's events: starting soon, started, over
		kBounty,     // wanted players
		kBoard,      // the leaderboard's first places, and the day's jobs
		kSettlement, // settlements
		kDaily,      // the daily reward
		kNews,       // patch notes
		kSeason,     // season events
		kRestart,    // restart warnings: never left out
	};
	inline constexpr auto LAST = Kind::kRestart;

	[[nodiscard]] constexpr Kind FromWire(std::uint8_t a_kind) noexcept
	{
		return a_kind <= static_cast<std::uint8_t>(LAST) ? static_cast<Kind>(a_kind) : Kind::kNone;
	}

	// What a player types for each kind in "/chat events <word> off". A restart warning has no word: it always shows.
	struct Word
	{
		std::string_view word;
		Kind             kind;
	};
	inline constexpr std::array<Word, 11> WORDS{ {
		{ "joins", Kind::kJoin },
		{ "kills", Kind::kKill },
		{ "levels", Kind::kLevel },
		{ "deaths", Kind::kDeath },
		{ "world", Kind::kWorld },
		{ "bounties", Kind::kBounty },
		{ "board", Kind::kBoard },
		{ "settlements", Kind::kSettlement },
		{ "daily", Kind::kDaily },
		{ "news", Kind::kNews },
		{ "seasons", Kind::kSeason },
	} };

	[[nodiscard]] constexpr std::optional<Kind> KindOfWord(std::string_view a_word) noexcept
	{
		for (const auto& entry : WORDS) {
			if (entry.word == a_word) {
				return entry.kind;
			}
		}
		return std::nullopt;
	}

	[[nodiscard]] constexpr std::string_view WordOf(Kind a_kind) noexcept
	{
		for (const auto& entry : WORDS) {
			if (entry.kind == a_kind) {
				return entry.word;
			}
		}
		return {};
	}

	// The kinds a player left out, as the ini keeps them: one bit each.
	[[nodiscard]] constexpr std::uint32_t Bit(Kind a_kind) noexcept
	{
		return a_kind == Kind::kNone || a_kind == Kind::kRestart ? 0u : 1u << static_cast<std::uint8_t>(a_kind);
	}

	[[nodiscard]] constexpr bool Hidden(std::uint32_t a_off, Kind a_kind) noexcept
	{
		return (a_off & Bit(a_kind)) != 0;
	}

	// Every bit a kind has: what "/chat events all off" sets, and what an ini's number is cut to.
	[[nodiscard]] constexpr std::uint32_t AllBits() noexcept
	{
		std::uint32_t bits = 0;
		for (const auto& entry : WORDS) {
			bits |= Bit(entry.kind);
		}
		return bits;
	}

	// The kind of a line the server sends as plain server talk, by how it starts ("[Event] ...", "[Daily] ..."): the
	// lines older parts of the server write. kNone: an answer or anything else, never left out.
	[[nodiscard]] constexpr Kind KindOfLine(std::string_view a_text) noexcept
	{
		struct Start
		{
			std::string_view start;
			Kind             kind;
		};
		constexpr std::array<Start, 5> STARTS{ {
			{ "[Event] ", Kind::kWorld },
			{ "[Season] ", Kind::kSeason },
			{ "[News] ", Kind::kNews },
			{ "[Daily] ", Kind::kDaily },
			{ "[Board] ", Kind::kBoard },
		} };
		for (const auto& entry : STARTS) {
			if (a_text.starts_with(entry.start)) {
				return entry.kind;
			}
		}
		if (a_text.find(" is WANTED for ") != std::string_view::npos || a_text.find(" brought down the wanted player ") != std::string_view::npos) {
			return Kind::kBounty;
		}
		return Kind::kNone;
	}

	// The server's lines.
	[[nodiscard]] inline std::string Joined(std::string_view a_name, std::size_t a_online)
	{
		return std::format("{} joined ({} online).", a_name, a_online);
	}

	[[nodiscard]] inline std::string Left(std::string_view a_name, std::size_t a_online)
	{
		return std::format("{} left ({} online).", a_name, a_online);
	}

	[[nodiscard]] inline std::string Levelled(std::string_view a_name, std::uint16_t a_level)
	{
		return std::format("{} reached level {}!", a_name, a_level);
	}

	[[nodiscard]] inline std::string Down(std::string_view a_name, std::string_view a_by = {})
	{
		return a_by.empty() ? std::format("{} went down.", a_name) : std::format("{} was brought down by {}.", a_name, a_by);
	}

	// A kill count worth a line: 10, 25, 50, then every hundred.
	[[nodiscard]] constexpr bool KillMilestone(std::uint64_t a_kills) noexcept
	{
		return a_kills == 10 || a_kills == 25 || a_kills == 50 || (a_kills >= 100 && a_kills % 100 == 0);
	}

	[[nodiscard]] inline std::string Kills(std::string_view a_name, std::uint64_t a_kills)
	{
		return std::format("{} has {} kills on this server.", a_name, a_kills);
	}

	// A legendary enemy's end, with its level where its runner said one.
	[[nodiscard]] inline std::string Legendary(std::string_view a_name, std::uint16_t a_level)
	{
		return a_level != 0 ? std::format("{} killed a legendary enemy (level {}).", a_name, a_level) : std::format("{} killed a legendary enemy.", a_name);
	}

	[[nodiscard]] inline std::string Leads(std::string_view a_name, std::string_view a_what)
	{
		return std::format("{} now leads the board for {}.", a_name, a_what);
	}

	// The leaderboard's lists in words, in the order of OnlineExtras::STAT_NAMES (kills, caps, bounties, events).
	[[nodiscard]] constexpr std::string_view BoardName(std::size_t a_list) noexcept
	{
		constexpr std::array<std::string_view, 4> NAMES{ "kills", "caps", "bounties", "event wins" };
		return a_list < NAMES.size() ? NAMES[a_list] : std::string_view{ "the board" };
	}

	[[nodiscard]] inline std::string SeasonStarted(std::string_view a_name, std::string_view a_line)
	{
		return std::format("{} has started! {}", a_name, a_line);
	}

	[[nodiscard]] inline std::string SeasonOver(std::string_view a_name)
	{
		return std::format("{} is over. See you next year.", a_name);
	}

	[[nodiscard]] inline std::string Settlement(std::size_t a_owned)
	{
		return std::format("A settlement was taken: {} now belong{} to this world.", a_owned, a_owned == 1 ? "s" : "");
	}

	// A restart's warnings: at these minutes before it, then at the last half minute.
	inline constexpr std::array<int, 6> RESTART_MINUTES{ 30, 15, 10, 5, 2, 1 };

	[[nodiscard]] inline std::string Restart(int a_minutes)
	{
		return std::format("The server restarts in {} minute{}. Get somewhere safe.", a_minutes, a_minutes == 1 ? "" : "s");
	}

	[[nodiscard]] inline std::string RestartNow()
	{
		return "The server restarts in 30 seconds. You can rejoin in a few minutes.";
	}

	// The warnings due between two looks at the clock: a_before and a_now are the seconds left at the last look and at
	// this one (a_before > a_now). Each is said once, the first look saying only the nearest one passed.
	[[nodiscard]] inline std::vector<std::string> RestartDue(long long a_before, long long a_now)
	{
		std::vector<std::string> out;
		for (const auto minutes : RESTART_MINUTES) {
			if (a_before > minutes * 60LL && a_now <= minutes * 60LL && a_now > 30) {
				out = { Restart(minutes) };  // the nearest only, when a look skipped several
			}
		}
		if (a_before > 30 && a_now <= 30 && a_now >= 0) {
			out = { RestartNow() };
		}
		return out;
	}
}

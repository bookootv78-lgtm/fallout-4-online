#pragma once

// Fallout 4 Online: keeping chat in order. A mute an admin gives for a time ("!mute 3 10"), a player's report of
// another to the admins ("!report 3 spam"), and the lines these say. Pure: the server keeps the state.

#include <charconv>
#include <chrono>
#include <cstdint>
#include <deque>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ChatModeration
{
	inline constexpr std::uint32_t MAX_MUTE_MINUTES = 24 * 60;
	inline constexpr std::size_t   REPORTS_KEPT = 50;
	inline constexpr std::size_t   REPORTS_SHOWN = 8;
	inline constexpr std::size_t   MAX_REASON = 120;
	inline constexpr auto          REPORT_EVERY = std::chrono::seconds(60);  // one report a minute from a player
	inline constexpr auto          MUTED_TOLD_EVERY = std::chrono::seconds(10);
	inline constexpr auto          TYPING_EVERY = std::chrono::seconds(2);  // the server passes on "is typing" this often for a player

	// "<n>" or "<n> <rest>": the player number a command is about, and what follows it.
	struct About
	{
		std::uint32_t    player = 0;
		std::string_view rest;
	};

	[[nodiscard]] inline std::optional<About> ParseAbout(std::string_view a_args)
	{
		const auto space = a_args.find(' ');
		const auto word = a_args.substr(0, space);
		About      out;
		const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), out.player);
		if (word.empty() || error != std::errc{} || end != word.data() + word.size() || out.player == 0) {
			return std::nullopt;
		}
		if (space != std::string_view::npos) {
			out.rest = a_args.substr(space + 1);
			out.rest.remove_prefix((std::min)(out.rest.size(), out.rest.find_first_not_of(' ')));
		}
		return out;
	}

	// A chat line's number, made of its text as the server sent it (FNV-1a, never 0): what an admin's "delete this
	// line" names it by, since the lines themselves carry no numbers.
	[[nodiscard]] constexpr std::uint32_t LineKey(std::string_view a_text) noexcept
	{
		std::uint32_t hash = 2166136261u;
		for (const char c : a_text) {
			hash = (hash ^ static_cast<std::uint8_t>(c)) * 16777619u;
		}
		return hash != 0 ? hash : 1;
	}

	// The line of "!del <n> <line>": eight hex digits, as the name menu sends them. None given: all their lines (0).
	// Anything else: nothing is deleted (nullopt).
	[[nodiscard]] inline std::optional<std::uint32_t> DelLine(std::string_view a_rest)
	{
		if (a_rest.empty()) {
			return 0u;
		}
		std::uint32_t line = 0;
		const auto [end, error] = std::from_chars(a_rest.data(), a_rest.data() + a_rest.size(), line, 16);
		if (a_rest.size() != 8 || error != std::errc{} || end != a_rest.data() + a_rest.size() || line == 0) {
			return std::nullopt;
		}
		return line;
	}

	// The minutes of "!mute <n> <minutes>": none given is a mute until an admin ends it (0). Not a number, or more
	// than a day: no mute at all (nullopt).
	[[nodiscard]] inline std::optional<std::uint32_t> MuteMinutes(std::string_view a_rest)
	{
		if (a_rest.empty()) {
			return 0u;
		}
		std::uint32_t minutes = 0;
		const auto [end, error] = std::from_chars(a_rest.data(), a_rest.data() + a_rest.size(), minutes);
		if (error != std::errc{} || end != a_rest.data() + a_rest.size() || minutes == 0 || minutes > MAX_MUTE_MINUTES) {
			return std::nullopt;
		}
		return minutes;
	}

	[[nodiscard]] inline std::string MutedFor(std::string_view a_name, std::uint32_t a_minutes)
	{
		return a_minutes == 0 ? std::format("{} is muted.", a_name) : std::format("{} is muted for {} minute{}.", a_name, a_minutes, a_minutes == 1 ? "" : "s");
	}

	[[nodiscard]] inline std::string YouAreMuted(std::uint32_t a_minutes)
	{
		return a_minutes == 0 ? std::string{ "[Mute] An admin muted you: the others can't read your chat." } :
								std::format("[Mute] An admin muted you for {} minute{}: the others can't read your chat until then.", a_minutes, a_minutes == 1 ? "" : "s");
	}

	// What a muted player is told when they type (a_left: the seconds left of a timed mute, none for one with no end).
	[[nodiscard]] inline std::string StillMuted(std::optional<long long> a_left)
	{
		if (!a_left) {
			return "[Mute] You are muted: nobody saw that.";
		}
		const auto minutes = (*a_left + 59) / 60;
		return std::format("[Mute] You are muted for {} more minute{}: nobody saw that.", minutes, minutes == 1 ? "" : "s");
	}

	inline constexpr std::string_view UNMUTED = "[Mute] You can chat again.";

	// A player's report of another: who, about whom (their names as they were then, and their numbers for the log),
	// and why.
	struct Report
	{
		std::uint32_t from = 0;
		std::uint32_t about = 0;
		std::string   fromName;
		std::string   aboutName;
		std::string   reason;

		bool operator==(const Report&) const = default;
	};

	[[nodiscard]] inline std::string ReportLine(const Report& a_report)
	{
		return a_report.reason.empty() ? std::format("[Report] {} reported {} (player {}).", a_report.fromName, a_report.aboutName, a_report.about) :
										 std::format("[Report] {} reported {} (player {}): {}", a_report.fromName, a_report.aboutName, a_report.about, a_report.reason);
	}

	// The reports of this server run, the newest last; the oldest make room.
	class Reports
	{
	public:
		void Add(Report a_report)
		{
			if (a_report.reason.size() > MAX_REASON) {
				a_report.reason.resize(MAX_REASON);
			}
			reports.push_back(std::move(a_report));
			while (reports.size() > REPORTS_KEPT) {
				reports.pop_front();
			}
		}

		[[nodiscard]] std::size_t Size() const { return reports.size(); }

		// The last few, oldest first, for an admin's !reports.
		[[nodiscard]] std::vector<std::string> Lines() const
		{
			std::vector<std::string> out;
			if (reports.empty()) {
				out.emplace_back("[Report] No reports since the server started.");
				return out;
			}
			for (auto i = reports.size() > REPORTS_SHOWN ? reports.size() - REPORTS_SHOWN : 0; i < reports.size(); ++i) {
				out.push_back(ReportLine(reports[i]));
			}
			return out;
		}

	private:
		std::deque<Report> reports;
	};
}

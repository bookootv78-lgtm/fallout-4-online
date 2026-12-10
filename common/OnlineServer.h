#pragma once

#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Fallout 4 Online: the pieces of a public 24/7 dedicated server that need no game (Server::Options' "public server" part):
// the server's own clock, chat commands, and the small files it keeps beside the session (companions, admins, events).
// Pure, so tests/OnlineServerTests.cpp tests them on their own.
namespace OnlineServer
{
	using Clock = std::chrono::steady_clock;

	// The session's time of day, kept by the server: started from a game's report (or the saved session's time) and moved on
	// at the game's own speed, timeScale game seconds a real second (the game's TimeScale global, 20 by default), whoever is in.
	class ServerClock
	{
	public:
		explicit ServerClock(float a_timeScale = 20.0f) :
			scale(a_timeScale > 0.0f && a_timeScale <= 10000.0f ? a_timeScale : 20.0f)
		{}

		[[nodiscard]] bool Started() const { return started; }

		void Start(float a_hour, float a_days, Clock::time_point a_now)
		{
			if (!std::isfinite(a_hour) || !std::isfinite(a_days) || a_hour < 0.0f || a_hour >= 24.0f || a_days < 0.0f) {
				return;
			}
			started = true;
			hour0 = a_hour;
			days0 = a_days;
			at0 = a_now;
		}

		// The hour (0..24) and GameDaysPassed now.
		[[nodiscard]] std::pair<float, float> At(Clock::time_point a_now) const
		{
			const double seconds = (std::max)(0.0, std::chrono::duration<double>(a_now - at0).count());
			const double hours = seconds * scale / 3600.0;
			double       hour = std::fmod(hour0 + hours, 24.0);
			if (hour < 0.0) {
				hour += 24.0;
			}
			if (hour >= 23.999) {
				hour = 23.999;  // a report never says 24
			}
			return { static_cast<float>(hour), static_cast<float>(days0 + hours / 24.0) };
		}

	private:
		float             scale;
		bool              started = false;
		double            hour0 = 0.0;
		double            days0 = 0.0;
		Clock::time_point at0{};
	};

	// A chat line that starts with '/': a command for the server ("/kick 3" -> name "kick", args { "3" }). Names are lower case.
	struct Command
	{
		std::string              name;
		std::vector<std::string> args;
		std::string              rest;  // everything after the name, spaces kept (for /say)
	};

	[[nodiscard]] inline std::optional<Command> ParseCommand(std::string_view a_text)
	{
		if (a_text.size() < 2 || a_text[0] != '/') {
			return std::nullopt;
		}
		Command command;
		std::string_view rest = a_text.substr(1);
		const auto nameEnd = rest.find(' ');
		for (const char c : rest.substr(0, nameEnd)) {
			command.name.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
		}
		if (command.name.empty()) {
			return std::nullopt;
		}
		rest = nameEnd == std::string_view::npos ? std::string_view{} : rest.substr(nameEnd + 1);
		while (!rest.empty() && rest.front() == ' ') {
			rest.remove_prefix(1);
		}
		command.rest = std::string{ rest };
		while (!rest.empty()) {
			const auto end = rest.find(' ');
			if (end != 0) {
				command.args.emplace_back(rest.substr(0, end));
			}
			if (end == std::string_view::npos) {
				break;
			}
			rest.remove_prefix(end + 1);
		}
		return command;
	}

	[[nodiscard]] inline std::optional<std::uint32_t> Number(std::string_view a_text)
	{
		std::uint32_t value = 0;
		const auto [end, error] = std::from_chars(a_text.data(), a_text.data() + a_text.size(), value);
		return error == std::errc{} && end == a_text.data() + a_text.size() ? std::optional{ value } : std::nullopt;
	}

	// Two hex numbers a line: a companion's reference and the hello identity of the player who keeps them.
	struct HeldCompanion
	{
		enum class Kind : std::uint8_t
		{
			kKept,    // "<ref> <identity>": kept for the first player to recruit them
			kLost,    // "lost <ref> <identity>": they fell while that player's; never that player's again
			kLocked,  // "locked <ref>": fell; nobody's until the daily reset
		};

		std::uint32_t refId = 0;
		std::uint64_t identity = 0;
		Kind          kind = Kind::kKept;

		bool operator==(const HeldCompanion&) const = default;
	};

	[[nodiscard]] inline std::vector<HeldCompanion> ParseCompanions(std::string_view a_text)
	{
		std::vector<HeldCompanion> out;
		while (!a_text.empty()) {
			const auto end = a_text.find('\n');
			auto       line = a_text.substr(0, end);
			a_text = end == std::string_view::npos ? std::string_view{} : a_text.substr(end + 1);
			while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
				line.remove_suffix(1);
			}
			HeldCompanion held;
			if (line.starts_with("lost ")) {
				held.kind = HeldCompanion::Kind::kLost;
				line.remove_prefix(5);
			} else if (line.starts_with("locked ")) {
				held.kind = HeldCompanion::Kind::kLocked;
				line.remove_prefix(7);
				if (std::from_chars(line.data(), line.data() + line.size(), held.refId, 16).ec == std::errc{} && held.refId != 0) {
					out.push_back(held);
				}
				continue;
			}
			const auto space = line.find(' ');
			if (line.empty() || line[0] == '#' || space == std::string_view::npos) {
				continue;
			}
			const auto ref = line.substr(0, space);
			const auto id = line.substr(space + 1);
			if (std::from_chars(ref.data(), ref.data() + ref.size(), held.refId, 16).ec != std::errc{} ||
				std::from_chars(id.data(), id.data() + id.size(), held.identity, 16).ec != std::errc{} || held.refId == 0 || held.identity == 0) {
				continue;
			}
			out.push_back(held);
		}
		return out;
	}

	[[nodiscard]] inline std::string FormatCompanions(const std::vector<HeldCompanion>& a_held)
	{
		std::string out = "# Fallout 4 Online: companions kept for the first player to recruit them (reference, player identity),\n"
		                  "# lost for good by a player whose companion fell (lost reference identity), and fallen till the reset (locked reference)\n";
		for (const auto& held : a_held) {
			switch (held.kind) {
			case HeldCompanion::Kind::kKept:
				out += std::format("{:08X} {:016X}\n", held.refId, held.identity);
				break;
			case HeldCompanion::Kind::kLost:
				out += std::format("lost {:08X} {:016X}\n", held.refId, held.identity);
				break;
			case HeldCompanion::Kind::kLocked:
				out += std::format("locked {:08X}\n", held.refId);
				break;
			}
		}
		return out;
	}

	// One identity a line, in hex: the games that logged in as admins.
	[[nodiscard]] inline std::vector<std::uint64_t> ParseIdentities(std::string_view a_text)
	{
		std::vector<std::uint64_t> out;
		while (!a_text.empty()) {
			const auto end = a_text.find('\n');
			auto       line = a_text.substr(0, end);
			a_text = end == std::string_view::npos ? std::string_view{} : a_text.substr(end + 1);
			while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
				line.remove_suffix(1);
			}
			std::uint64_t id = 0;
			if (!line.empty() && line[0] != '#' && std::from_chars(line.data(), line.data() + line.size(), id, 16).ec == std::errc{} && id != 0) {
				out.push_back(id);
			}
		}
		return out;
	}

	[[nodiscard]] inline std::optional<std::string> ReadFile(const std::string& a_path)
	{
		std::ifstream in{ a_path, std::ios::binary };
		if (!in) {
			return std::nullopt;
		}
		return std::string{ std::istreambuf_iterator<char>{ in }, std::istreambuf_iterator<char>{} };
	}

	// Written whole to a_path.tmp, then moved over a_path, so a crash mid-write never leaves half a file.
	inline bool WriteFile(const std::string& a_path, std::string_view a_text)
	{
		const auto temp = a_path + ".tmp";
		{
			std::ofstream out{ temp, std::ios::binary | std::ios::trunc };
			if (!out) {
				return false;
			}
			out.write(a_text.data(), static_cast<std::streamsize>(a_text.size()));
			if (!out) {
				return false;
			}
		}
		std::error_code error;
		std::filesystem::rename(temp, a_path, error);
		return !error;
	}

	// A name as it goes into the events file and on to Discord: printable, no markup or mentions, at most 32 characters.
	[[nodiscard]] inline std::string CleanName(std::string_view a_name)
	{
		std::string out;
		for (const unsigned char c : a_name) {
			if (out.size() >= 32) {
				break;
			}
			if (c >= 0x20 && c != 0x7F && c != '@' && c != '<' && c != '>' && c != '`' && c != '*' && c != '_' && c != '|' && c != '~') {
				out.push_back(static_cast<char>(c));
			}
		}
		return out.empty() ? std::string{ "a player" } : out;
	}
}

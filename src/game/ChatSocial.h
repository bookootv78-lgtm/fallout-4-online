#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <format>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// Fallout 4 Online: the chat box's social commands, kept free of the game so they can be tested. Whom we don't hear
// (/mute for this launch, /ignore for good), /me actions, /roll dice, an emote named in a line (":wave:"), and the
// lines of the chat log file.
namespace ChatSocial
{
	inline constexpr std::size_t MAX_IGNORED = 200;
	inline constexpr std::size_t MAX_NAME = 64;
	inline constexpr unsigned    MAX_DICE = 10;
	inline constexpr unsigned    MAX_SIDES = 1000;

	[[nodiscard]] inline std::string Trim(std::string_view a_text)
	{
		const auto first = a_text.find_first_not_of(" \t\r\n");
		if (first == std::string_view::npos) {
			return {};
		}
		const auto last = a_text.find_last_not_of(" \t\r\n");
		return std::string{ a_text.substr(first, last - first + 1) };
	}

	// A name as it is compared: trimmed, ASCII letters lowered ("Amy " and "amy" are one player).
	[[nodiscard]] inline std::string Key(std::string_view a_name)
	{
		auto key = Trim(a_name).substr(0, MAX_NAME);
		std::ranges::transform(key, key.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
		return key;
	}

	// Whom we don't hear: their chat lines are not shown and their trade requests are declined unseen.
	struct Quiet
	{
		std::set<std::string> muted;    // until the game closes
		std::set<std::string> ignored;  // kept in a file beside the ini

		[[nodiscard]] bool Hides(std::string_view a_name) const
		{
			const auto key = Key(a_name);
			return !key.empty() && (muted.contains(key) || ignored.contains(key));
		}
	};

	// The ignore file: one name a line. Reading drops empty lines, control characters and anything past the cap.
	[[nodiscard]] inline std::set<std::string> ParseIgnored(std::string_view a_file)
	{
		std::set<std::string> names;
		for (std::size_t at = 0; at <= a_file.size() && names.size() < MAX_IGNORED;) {
			const auto end = (std::min)(a_file.find('\n', at), a_file.size());
			std::string line{ a_file.substr(at, end - at) };
			std::erase_if(line, [](unsigned char c) { return c < 0x20 || c == 0x7F; });
			if (auto key = Key(line); !key.empty()) {
				names.insert(std::move(key));
			}
			at = end + 1;
		}
		return names;
	}

	[[nodiscard]] inline std::string FormatIgnored(const std::set<std::string>& a_names)
	{
		std::string out;
		for (const auto& name : a_names) {
			out += name + "\n";
		}
		return out;
	}

	enum class Kind : std::uint8_t
	{
		kNone,        // not one of ours
		kMute,
		kUnmute,
		kIgnore,
		kUnignore,
		kIgnoreList,  // "/ignore" alone
		kMe,          // "/me waves": sent as it is, shown as "* amy waves"
		kRoll,        // "/roll 20", "/roll 2d6" (a bare /roll, or need and greed, is the loot roll: not ours)
		kUsage,       // one of ours with nothing after it
	};

	struct Parsed
	{
		Kind        kind = Kind::kNone;
		std::string rest;  // the name, the action, the dice
	};

	[[nodiscard]] inline Parsed Parse(std::string_view a_line)
	{
		const auto line = Trim(a_line);
		if (line.empty() || line[0] != '/') {
			return {};
		}
		const auto space = line.find(' ');
		auto       word = line.substr(1, space == std::string::npos ? std::string::npos : space - 1);
		std::ranges::transform(word, word.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
		auto rest = space == std::string::npos ? std::string{} : Trim(std::string_view{ line }.substr(space + 1));
		constexpr std::array<std::pair<std::string_view, Kind>, 5> named{ { { "mute", Kind::kMute }, { "unmute", Kind::kUnmute }, { "ignore", Kind::kIgnore }, { "unignore", Kind::kUnignore },
			{ "me", Kind::kMe } } };
		for (const auto& [name, kind] : named) {
			if (word == name) {
				if (rest.empty()) {
					return { kind == Kind::kIgnore ? Kind::kIgnoreList : Kind::kUsage, {} };
				}
				return { kind, std::move(rest) };
			}
		}
		if (word == "roll" && !rest.empty() && rest != "need" && rest != "greed") {
			return { Kind::kRoll, std::move(rest) };
		}
		return {};
	}

	// ---- /roll ----------------------------------------------------------------------------------------------------

	struct Dice
	{
		unsigned count = 1;
		unsigned sides = 100;

		bool operator==(const Dice&) const = default;
	};

	// "20" (one roll, 1 to 20), "2d6", "d20". None for anything else, no dice, too many, or a die with under two sides.
	[[nodiscard]] inline std::optional<Dice> ParseDice(std::string_view a_text)
	{
		const auto number = [](std::string_view a_part) -> std::optional<unsigned> {
			unsigned value = 0;
			const auto [end, error] = std::from_chars(a_part.data(), a_part.data() + a_part.size(), value);
			return !a_part.empty() && error == std::errc{} && end == a_part.data() + a_part.size() ? std::optional{ value } : std::nullopt;
		};
		Dice       dice;
		const auto d = a_text.find_first_of("dD");
		if (d == std::string_view::npos) {
			const auto sides = number(a_text);
			if (!sides) {
				return std::nullopt;
			}
			dice.sides = *sides;
		} else {
			const auto count = d == 0 ? std::optional{ 1U } : number(a_text.substr(0, d));
			const auto sides = number(a_text.substr(d + 1));
			if (!count || !sides) {
				return std::nullopt;
			}
			dice.count = *count;
			dice.sides = *sides;
		}
		if (dice.count < 1 || dice.count > MAX_DICE || dice.sides < 2 || dice.sides > MAX_SIDES) {
			return std::nullopt;
		}
		return dice;
	}

	// What everyone reads: "[Roll] 14 (1-20)", "[Roll] 2d6: 3 + 5 = 8".
	[[nodiscard]] inline std::string RollLine(const Dice& a_dice, const std::vector<unsigned>& a_rolls)
	{
		if (a_rolls.size() == 1) {
			return std::format("[Roll] {} (1-{})", a_rolls[0], a_dice.sides);
		}
		std::string parts;
		unsigned    sum = 0;
		for (const auto roll : a_rolls) {
			parts += (parts.empty() ? "" : " + ") + std::to_string(roll);
			sum += roll;
		}
		return std::format("[Roll] {}d{}: {} = {}", a_dice.count, a_dice.sides, parts, sum);
	}

	// ---- /me ------------------------------------------------------------------------------------------------------

	// A chat line that is an action ("/me waves"): what was done, or none for an ordinary line. The server puts the
	// speaker's clan tag and title before what they typed ("[Vault] [Veteran] /me waves"): those are passed over.
	[[nodiscard]] inline std::optional<std::string> ActionOf(std::string_view a_text)
	{
		for (int tags = 0; tags < 2 && a_text.starts_with('['); ++tags) {
			const auto close = a_text.find("] ");
			if (close == std::string_view::npos || close > 40) {
				break;
			}
			a_text.remove_prefix(close + 2);
		}
		if (a_text.size() > 4 && (a_text.starts_with("/me ") || a_text.starts_with("/ME ") || a_text.starts_with("/Me "))) {
			if (auto action = Trim(a_text.substr(4)); !action.empty()) {
				return action;
			}
		}
		return std::nullopt;
	}

	// ---- :emotes: -------------------------------------------------------------------------------------------------

	// The first emote named in a line between colons (":wave:"), of those a_known: none when there is none.
	template <class Words>
	[[nodiscard]] inline std::optional<std::string> EmoteIn(std::string_view a_text, const Words& a_known)
	{
		for (std::size_t open = a_text.find(':'); open != std::string_view::npos; open = a_text.find(':', open + 1)) {
			const auto close = a_text.find(':', open + 1);
			if (close == std::string_view::npos) {
				break;
			}
			auto word = std::string{ a_text.substr(open + 1, close - open - 1) };
			std::ranges::transform(word, word.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
			for (const auto& known : a_known) {
				if (word == known) {
					return word;
				}
			}
		}
		return std::nullopt;
	}

	// ---- the chat log file ----------------------------------------------------------------------------------------

	// One line of the file: "[2026-12-23 14:05] amy: hello". Never a line break in it.
	[[nodiscard]] inline std::string LogLine(std::string_view a_stamp, std::string_view a_who, std::string_view a_text)
	{
		auto line = std::format("[{}] {}: {}", a_stamp, a_who, a_text);
		std::erase_if(line, [](unsigned char c) { return c < 0x20 || c == 0x7F; });
		return line + "\n";
	}
}

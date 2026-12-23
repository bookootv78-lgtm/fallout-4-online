#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

// Fallout 4 Online: what the chat box shows beside a player's name. The server says what only it knows of each
// player (kPlayerBadges: an admin, wanted, looking for a group, their clan's tag and their title); the game adds what
// it knows itself (their level, whether they are in our party). Shared by both, and kept free of both so it can be
// tested.
namespace ChatBadges
{
	// PlayerBadges::flags on the wire.
	enum Flag : std::uint8_t
	{
		kAdmin = 1 << 0,   // logged in as the server's admin: their name shows in gold
		kWanted = 1 << 1,  // wanted for attacking a player who wasn't fighting back
		kLfg = 1 << 2,     // looking for a group (!lfg)
	};
	inline constexpr std::uint8_t KNOWN_FLAGS = kAdmin | kWanted | kLfg;

	inline constexpr std::size_t   MAX_TAG = 12;    // a clan's tag, as the wire carries it
	inline constexpr std::size_t   MAX_TITLE = 32;  // and a title
	inline constexpr std::uint32_t GOLD = 0xFFD24A;  // an admin's name

	// Everything known of a player, for their name in chat.
	struct Badge
	{
		bool                         admin = false;
		bool                         wanted = false;
		bool                         lfg = false;
		bool                         party = false;  // in our party
		std::string                  tag;            // their clan's ("BOS")
		std::string                  title;          // "Veteran"
		std::optional<std::uint16_t> level;

		bool operator==(const Badge&) const = default;
	};

	// The marks before and after a name, as the player's language has them ("[Wanted]", "[P]", "[LFG]", "L{level}").
	struct Words
	{
		std::string wanted = "[Wanted]";
		std::string party = "[P]";
		std::string lfg = "[LFG]";
		std::string level = "L";
	};

	// A name with what is known of its player around it: "[Wanted] [P] [BOS] amy L12 (Veteran) [LFG]".
	[[nodiscard]] inline std::string Decorate(std::string_view a_name, const Badge& a_badge, const Words& a_words = {})
	{
		std::string out;
		if (a_badge.wanted) {
			out += a_words.wanted + " ";
		}
		if (a_badge.party) {
			out += a_words.party + " ";
		}
		if (!a_badge.tag.empty()) {
			out += "[" + a_badge.tag + "] ";
		}
		out += a_name;
		if (a_badge.level) {
			out += std::format(" {}{}", a_words.level, *a_badge.level);
		}
		if (!a_badge.title.empty()) {
			out += " (" + a_badge.title + ")";
		}
		if (a_badge.lfg) {
			out += " " + a_words.lfg;
		}
		return out;
	}

	// A line of talk without the tag and title the server writes before it ("[BOS] [Veteran] hello"): they show
	// beside the name instead. Only the very tag and title the server says this player has are taken off, so a
	// player who types "[Admin] hello" still says just that.
	[[nodiscard]] inline std::string Strip(std::string_view a_text, std::string_view a_tag, std::string_view a_title)
	{
		for (const auto part : { a_tag, a_title }) {
			if (part.empty()) {
				continue;
			}
			const auto lead = "[" + std::string{ part } + "] ";
			if (!a_text.starts_with(lead)) {
				return std::string{ a_text };  // not as the server writes it: left as it came
			}
			a_text.remove_prefix(lead.size());
		}
		return std::string{ a_text };
	}

	// A color of their own for each player's name, the same every time and in everyone's game: picked by the name
	// from a few that read on the box's dark plate (none of them a channel's color, an admin's gold or the box's red).
	inline constexpr std::array<std::uint32_t, 8> NAME_COLORS{ 0x8FD3FF, 0xA5F0C5, 0xF7C59F, 0xD7B4FF, 0xFFE08A, 0x9BE7E3, 0xFFB3C7, 0xC8E68C };

	[[nodiscard]] constexpr std::uint32_t NameColor(std::string_view a_name)
	{
		std::uint32_t hash = 2166136261u;  // FNV-1a, capitals as small letters
		for (const unsigned char c : a_name) {
			hash = (hash ^ static_cast<std::uint32_t>(c >= 'A' && c <= 'Z' ? c + 32 : c)) * 16777619u;
		}
		return NAME_COLORS[hash % NAME_COLORS.size()];
	}
}

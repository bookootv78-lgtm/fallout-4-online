#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Fallout 4 Online: the chat's channels. A line of plain talk goes to everyone as it always did (kChatRelay); a line
// on any other channel goes as a kChatTagged, which says the channel, so the game's chat box can give it its own
// color and tab. Shared by the server, which sorts the lines, and the game, which reads what the player typed
// ("/p hello") and shows what comes. Kept free of both so it can be tested.
namespace ChatChannels
{
	enum class Channel : std::uint8_t
	{
		kAll = 0,       // plain talk, to everyone
		kParty = 1,     // the speaker's party alone
		kClan = 2,      // the speaker's clan alone
		kTrade = 3,     // buying and selling: to everyone, in its own tab
		kWhisper = 4,   // one player to another
		kAnnounce = 5,  // the server's own word (an admin's !say, the console's say)
		kEvent = 6,     // something that happened in the world (a join, a bounty): the box can filter these by kind
	};
	inline constexpr std::uint8_t LAST = static_cast<std::uint8_t>(Channel::kEvent);

	// A channel from the wire: one this build doesn't know reads as plain talk.
	[[nodiscard]] constexpr Channel FromWire(std::uint8_t a_value)
	{
		return a_value <= LAST ? static_cast<Channel>(a_value) : Channel::kAll;
	}

	// The server's command for a channel ("!p hello"), "" for plain talk and for the channels nobody types on.
	[[nodiscard]] constexpr std::string_view Command(Channel a_channel)
	{
		switch (a_channel) {
		case Channel::kParty:
			return "!p";
		case Channel::kClan:
			return "!c";
		case Channel::kTrade:
			return "!t";
		case Channel::kWhisper:
			return "!w";
		default:
			return {};
		}
	}

	namespace detail
	{
		[[nodiscard]] constexpr char Lower(char a_c)
		{
			return a_c >= 'A' && a_c <= 'Z' ? static_cast<char>(a_c + 32) : a_c;
		}

		[[nodiscard]] constexpr bool StartsWith(std::string_view a_text, std::string_view a_start)
		{
			if (a_text.size() < a_start.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a_start.size(); ++i) {
				if (Lower(a_text[i]) != Lower(a_start[i])) {
					return false;
				}
			}
			return true;
		}

		[[nodiscard]] constexpr std::string_view Trim(std::string_view a_text)
		{
			const auto first = a_text.find_first_not_of(' ');
			if (first == std::string_view::npos) {
				return {};
			}
			return a_text.substr(first, a_text.find_last_not_of(' ') - first + 1);
		}
	}

	// What a typed line asks for: "/p hello" (party), "/c" (clan), "/t" (trade), "/g" (everyone, whatever tab is
	// open), "/w amy hello" (a whisper) and "/r hello" (a whisper back to whoever whispered last).
	struct Typed
	{
		Channel     channel = Channel::kAll;
		bool        reply = false;  // "/r": a whisper to whoever whispered last
		std::string rest;           // the text; for a whisper still with the name before it ("amy hello")

		bool operator==(const Typed&) const = default;
	};

	// None for a line that is none of these (plain talk, another command).
	[[nodiscard]] inline std::optional<Typed> Parse(std::string_view a_line)
	{
		struct Word
		{
			std::string_view word;
			Channel          channel;
			bool             reply;
		};
		constexpr Word WORDS[]{
			{ "/p", Channel::kParty, false }, { "/party", Channel::kParty, false }, { "/c", Channel::kClan, false },     { "/clan", Channel::kClan, false },
			{ "/t", Channel::kTrade, false }, { "/trade", Channel::kTrade, false }, { "/g", Channel::kAll, false },      { "/all", Channel::kAll, false },
			{ "/w", Channel::kWhisper, false }, { "/whisper", Channel::kWhisper, false }, { "/tell", Channel::kWhisper, false }, { "/r", Channel::kWhisper, true },
			{ "/reply", Channel::kWhisper, true },
		};
		a_line = detail::Trim(a_line);
		const auto space = a_line.find(' ');
		const auto word = a_line.substr(0, space);
		for (const auto& known : WORDS) {
			if (word.size() == known.word.size() && detail::StartsWith(word, known.word)) {
				return Typed{ known.channel, known.reply, std::string{ space == std::string_view::npos ? std::string_view{} : detail::Trim(a_line.substr(space + 1)) } };
			}
		}
		return std::nullopt;
	}

	// Whom a whisper is to: the players' names (each with its number) against the start of "amy hello there". The
	// longest whole name the text starts with wins (names may hold spaces); failing that, the first word as the
	// start of exactly one name ("am hello"). The answer says which player and where the text begins.
	struct Named
	{
		std::uint32_t player = 0;
		std::string   text;

		bool operator==(const Named&) const = default;
	};

	[[nodiscard]] inline std::optional<Named> Whom(std::string_view a_rest, const std::vector<std::pair<std::uint32_t, std::string>>& a_players)
	{
		a_rest = detail::Trim(a_rest);
		const std::pair<std::uint32_t, std::string>* best = nullptr;
		for (const auto& player : a_players) {
			const auto& name = player.second;
			if (name.empty() || !detail::StartsWith(a_rest, name) || (a_rest.size() > name.size() && a_rest[name.size()] != ' ')) {
				continue;
			}
			if (!best || name.size() > best->second.size()) {
				best = &player;
			}
		}
		if (best) {
			return Named{ best->first, std::string{ detail::Trim(a_rest.substr(best->second.size())) } };
		}
		const auto space = a_rest.find(' ');
		const auto word = a_rest.substr(0, space);
		if (word.empty()) {
			return std::nullopt;
		}
		for (const auto& player : a_players) {
			if (detail::StartsWith(player.second, word)) {
				if (best) {
					return std::nullopt;  // two players start that way
				}
				best = &player;
			}
		}
		if (!best) {
			return std::nullopt;
		}
		return Named{ best->first, std::string{ space == std::string_view::npos ? std::string_view{} : detail::Trim(a_rest.substr(space + 1)) } };
	}
}

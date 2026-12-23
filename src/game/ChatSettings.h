#pragma once

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ChatEvents.h"
#include "Config.h"
#include "Text.h"
#include "game/ChatHudRules.h"

// Fallout 4 Online: how the player sets the chat box's look. "/chat box large" and the like, typed in chat, change
// the settings and are kept in the ini; the box itself reads them as a ChatHudRules::Look. Kept free of the game so
// it can be tested.
namespace ChatSettings
{
	// The look the settings ask for. a_hudColor is the game's HUD color (the power armor HUD's in a frame), where
	// it could be read: with bChatHudColor it takes the place of the box's red.
	[[nodiscard]] inline ChatHudRules::Look LookOf(const Config::Settings& a_settings, std::optional<std::uint32_t> a_hudColor = std::nullopt)
	{
		ChatHudRules::Look look;
		look.size = (std::min<std::uint8_t>)(a_settings.chatSize, 2);
		look.text = (std::min<std::uint8_t>)(a_settings.chatTextSize, 2);
		look.opacity = (std::min<std::uint8_t>)(a_settings.chatOpacity, 100);
		look.seconds = std::clamp<std::uint16_t>(a_settings.chatSeconds, 5, 120);
		look.corner = static_cast<ChatHudRules::Corner>((std::min<std::uint8_t>)(a_settings.chatCorner, 3));
		look.timestamps = a_settings.chatTimestamps;
		look.compact = a_settings.chatCompact;
		look.details = a_settings.chatDetails;
		look.nameTint = a_settings.chatNameTint;
		if (a_settings.chatHudColor && a_hudColor) {
			look.accent = *a_hudColor & 0xFFFFFF;
		}
		return look;
	}

	// What a "/chat ..." line did.
	struct Result
	{
		bool                                             handled = false;  // it was a /chat line
		std::vector<std::pair<std::string, std::string>> writes;           // ini lines to keep ("iChatSize", "2")
		std::optional<bool>                              hide;             // hide or show the talk
		std::string                                      say;              // what to tell the player
	};

	namespace detail
	{
		[[nodiscard]] inline std::vector<std::string> Words(std::string_view a_text)
		{
			std::vector<std::string> words;
			std::string              word;
			for (const unsigned char c : a_text) {
				if (c == ' ') {
					if (!word.empty()) {
						words.push_back(std::exchange(word, {}));
					}
				} else {
					word.push_back(static_cast<char>(std::tolower(c)));
				}
			}
			if (!word.empty()) {
				words.push_back(std::move(word));
			}
			return words;
		}

		[[nodiscard]] inline std::optional<std::uint8_t> Step(std::string_view a_word)
		{
			if (a_word == "small" || a_word == "0") {
				return std::uint8_t{ 0 };
			}
			if (a_word == "normal" || a_word == "medium" || a_word == "1") {
				return std::uint8_t{ 1 };
			}
			if (a_word == "large" || a_word == "big" || a_word == "2") {
				return std::uint8_t{ 2 };
			}
			return std::nullopt;
		}

		[[nodiscard]] inline std::optional<bool> Switch(std::string_view a_word)
		{
			if (a_word == "on" || a_word == "yes" || a_word == "true" || a_word == "1") {
				return true;
			}
			if (a_word == "off" || a_word == "no" || a_word == "false" || a_word == "0") {
				return false;
			}
			return std::nullopt;
		}

		// The on/off settings: the word typed after /chat, the setting it turns and its ini key. None for another word.
		[[nodiscard]] inline std::pair<bool*, const char*> SwitchOf(Config::Settings& a_settings, std::string_view a_word)
		{
			if (a_word == "timestamps") {
				return { &a_settings.chatTimestamps, "bChatTimestamps" };
			}
			if (a_word == "compact") {
				return { &a_settings.chatCompact, "bChatCompact" };
			}
			if (a_word == "sound") {
				return { &a_settings.chatSound, "bChatSound" };
			}
			if (a_word == "log") {
				return { &a_settings.chatLog, "bChatLog" };
			}
			if (a_word == "bubbles") {
				return { &a_settings.chatBubbles, "bChatBubbles" };
			}
			if (a_word == "details") {
				return { &a_settings.chatDetails, "bChatDetails" };
			}
			if (a_word == "tint") {
				return { &a_settings.chatNameTint, "bChatNameTint" };
			}
			return { nullptr, "" };
		}

		[[nodiscard]] inline std::optional<std::uint32_t> Number(std::string_view a_word)
		{
			std::uint32_t value = 0;
			const auto [end, error] = std::from_chars(a_word.data(), a_word.data() + a_word.size(), value);
			return error == std::errc{} && end == a_word.data() + a_word.size() ? std::optional{ value } : std::nullopt;
		}

		[[nodiscard]] inline std::optional<std::uint8_t> CornerOf(std::string_view a_word)
		{
			constexpr std::pair<std::string_view, std::uint8_t> names[]{ { "bl", 0 }, { "bottomleft", 0 }, { "bottom-left", 0 }, { "tl", 1 }, { "topleft", 1 }, { "top-left", 1 },
				{ "tr", 2 }, { "topright", 2 }, { "top-right", 2 }, { "br", 3 }, { "bottomright", 3 }, { "bottom-right", 3 } };
			for (const auto& [name, corner] : names) {
				if (a_word == name) {
					return corner;
				}
			}
			return std::nullopt;
		}
	}

	// The ini key for a corner the box was dragged to.
	[[nodiscard]] inline std::pair<std::string, std::string> CornerWrite(ChatHudRules::Corner a_corner)
	{
		return { "iChatCorner", std::to_string(static_cast<int>(a_corner)) };
	}

	// A line typed in chat: "/chat box large" and the like change a_settings; anything else is not ours (handled
	// false). A setting or value that is not known changes nothing and says how the command goes.
	[[nodiscard]] inline Result Command(std::string_view a_line, Config::Settings& a_settings)
	{
		const auto words = detail::Words(a_line);
		if (words.empty() || words[0] != "/chat") {
			return {};
		}
		Result result;
		result.handled = true;
		const auto setting = words.size() > 1 ? std::string_view{ words[1] } : std::string_view{};
		const auto value = words.size() > 2 ? std::string_view{ words[2] } : std::string_view{};
		const auto done = [&](std::string_view a_key, const std::string& a_value) {
			result.writes.emplace_back(std::string{ a_key }, a_value);
			result.say = ::Text::Format("chat.set_done", { { "setting", std::string{ setting } }, { "value", std::string{ value } } });
		};
		if (setting == "events") {
			// "/chat events deaths off": a kind of world news left out of chat, or all of them. Alone, it says which are.
			const auto which = value;
			const auto on = words.size() > 3 ? detail::Switch(words[3]) : std::nullopt;
			const auto kind = ChatEvents::KindOfWord(which);
			if (on && (kind || which == "all")) {
				const auto bits = kind ? ChatEvents::Bit(*kind) : ChatEvents::AllBits();
				a_settings.chatEventsOff = *on ? (a_settings.chatEventsOff & ~bits) : (a_settings.chatEventsOff | bits);
				result.writes.emplace_back("iChatEventsOff", std::to_string(a_settings.chatEventsOff & ChatEvents::AllBits()));
				result.say = ::Text::Format("chat.set_done", { { "setting", std::string{ which } }, { "value", std::string{ words[3] } } });
			} else {
				std::string off;
				for (const auto& entry : ChatEvents::WORDS) {
					if (ChatEvents::Hidden(a_settings.chatEventsOff, entry.kind)) {
						off += (off.empty() ? "" : " ") + std::string{ entry.word };
					}
				}
				result.say = ::Text::Format("chat.events_usage", { { "off", off.empty() ? std::string{ "-" } : off } });
			}
		} else if (setting == "hide" || setting == "show") {
			result.hide = setting == "hide";
			result.say = ::Text::Get(*result.hide ? "chat.hidden" : "chat.shown");
		} else if (const auto step = detail::Step(value); step && (setting == "box" || setting == "size" || setting == "text")) {
			(setting == "text" ? a_settings.chatTextSize : a_settings.chatSize) = *step;
			done(setting == "text" ? "iChatTextSize" : "iChatSize", std::to_string(*step));
		} else if (const auto number = detail::Number(value); number && setting == "opacity" && *number <= 100) {
			a_settings.chatOpacity = static_cast<std::uint8_t>(*number);
			done("iChatOpacity", std::to_string(*number));
		} else if (number && setting == "time" && *number >= 5 && *number <= 120) {
			a_settings.chatSeconds = static_cast<std::uint16_t>(*number);
			done("iChatSeconds", std::to_string(*number));
		} else if (const auto corner = detail::CornerOf(value); corner && setting == "corner") {
			a_settings.chatCorner = *corner;
			done("iChatCorner", std::to_string(*corner));
		} else if ((setting == "color" || setting == "colour") && (value == "hud" || value == "red")) {
			a_settings.chatHudColor = value == "hud";
			done("bChatHudColor", value == "hud" ? "true" : "false");
		} else if (const auto on = detail::Switch(value); on && detail::SwitchOf(a_settings, setting).first) {
			const auto [flag, key] = detail::SwitchOf(a_settings, setting);
			*flag = *on;
			done(key, *on ? "true" : "false");
		} else {
			result.say = ::Text::Get("chat.set_usage");
		}
		return result;
	}
}

#pragma once

#include "FormIds.h"
#include "Protocol.h"

#include <charconv>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

// Fallout 4 Online: the lines a bot player says (bot/main.cpp --lines-file). Kept free of the network so it can be tested.
//
// A bot player speaks as a player does: it names a recorded line (the TOPIC_INFO it is from, its response number, and the
// voice type it is said in) and every game that has that mod plays the voice file at the bot's stand-in; a game without
// it shows the text (Protocol::Line). Whoever decides what the bot says (a person, a program) writes one line a time to a
// file the bot reads as it grows:
//
//     InfoPlugin.esp|00ABCD|1|VoicePlugin.esp|000F12|The words, as the subtitle has them
//
// the plugin the TOPIC_INFO is from and its form ID there (the top byte, the plugin's place in a load order, is left
// out or ignored), the response number (1 and up), the plugin the voice type is from and its form ID there, and the
// text. A line with only text ("|||||Hello" or just "Hello") is typed, not spoken. A line that starts "chat:" goes to
// the text chat everyone reads, whoever is near. "#" starts a comment.
namespace BotLines
{
	struct Entry
	{
		std::string   infoPlugin;
		std::uint32_t info = 0;  // the form's ID within its plugin
		std::uint8_t  response = 0;
		std::string   voicePlugin;
		std::uint32_t voiceType = 0;
		std::string   text;
		bool          chat = false;  // "chat:": for the text chat, not said

		bool operator==(const Entry&) const = default;
	};

	namespace detail
	{
		constexpr std::string_view Trim(std::string_view a_text)
		{
			while (!a_text.empty() && (a_text.front() == ' ' || a_text.front() == '\t')) {
				a_text.remove_prefix(1);
			}
			while (!a_text.empty() && (a_text.back() == ' ' || a_text.back() == '\t' || a_text.back() == '\r' || a_text.back() == '\n')) {
				a_text.remove_suffix(1);
			}
			return a_text;
		}

		inline bool Number(std::string_view a_text, std::uint32_t& a_out, int a_base)
		{
			if (a_text.empty()) {
				return false;
			}
			const auto [end, error] = std::from_chars(a_text.data(), a_text.data() + a_text.size(), a_out, a_base);
			return error == std::errc{} && end == a_text.data() + a_text.size();
		}
	}

	// One line of the file; nothing for a blank one, a comment, or one that names a recorded line badly (a number that is
	// none, a response of 0 or past 255, a form with no plugin): such a line is skipped whole, never half said.
	[[nodiscard]] inline std::optional<Entry> Parse(std::string_view a_line)
	{
		a_line = detail::Trim(a_line);
		if (a_line.starts_with("\xEF\xBB\xBF")) {
			a_line = detail::Trim(a_line.substr(3));
		}
		if (a_line.empty() || a_line.front() == '#') {
			return std::nullopt;
		}
		if (a_line.starts_with("chat:")) {
			Entry chat;
			chat.chat = true;
			chat.text = std::string(detail::Trim(a_line.substr(5)));
			return chat.text.empty() ? std::nullopt : std::optional{ chat };
		}
		std::string_view part[6];
		std::size_t      count = 0;
		for (std::string_view rest = a_line; count < 6;) {
			const auto bar = count < 5 ? rest.find('|') : std::string_view::npos;
			part[count++] = detail::Trim(rest.substr(0, bar));
			if (bar == std::string_view::npos) {
				break;
			}
			rest.remove_prefix(bar + 1);
		}
		Entry out;
		if (count < 6) {
			// No five bars: the whole line is words to type.
			out.text = std::string(a_line);
			return out;
		}
		out.text = std::string(part[5]);
		const bool named = !part[0].empty() || !part[1].empty() || !part[2].empty() || !part[3].empty() || !part[4].empty();
		if (!named) {
			return out.text.empty() ? std::nullopt : std::optional{ out };
		}
		std::uint32_t response = 0;
		if (part[0].empty() || part[3].empty() || !detail::Number(part[1], out.info, 16) || !detail::Number(part[4], out.voiceType, 16) ||
			!detail::Number(part[2], response, 10) || response == 0 || response > 255) {
			return std::nullopt;
		}
		out.infoPlugin = std::string(part[0]);
		out.voicePlugin = std::string(part[3]);
		out.response = static_cast<std::uint8_t>(response);
		return out;
	}

	// The message for an entry, its forms numbered as the session numbers them (a_session: the session's plugin table,
	// Protocol::PluginTable). Where the session has not the line's plugins, or has sent no table yet, the line is typed:
	// its three numbers are 0, as a game sends a line it could not place.
	[[nodiscard]] inline Protocol::Line ToLine(const Entry& a_entry, const FormIds::Table& a_session)
	{
		Protocol::Line line;
		line.text = a_entry.text;
		if (a_entry.infoPlugin.empty()) {
			return line;
		}
		const auto form = [&](const std::string& a_plugin, std::uint32_t a_id) -> std::optional<std::uint32_t> {
			const auto place = a_session.Find(a_plugin);
			if (!place) {
				return std::nullopt;
			}
			return FormIds::Compose(*place, a_id & (place->light ? FormIds::LIGHT_LOCAL : FormIds::FULL_LOCAL));
		};
		const auto info = form(a_entry.infoPlugin, a_entry.info);
		const auto voice = form(a_entry.voicePlugin, a_entry.voiceType);
		if (info && voice && *info != 0 && *voice != 0) {
			line.info = *info;
			line.response = a_entry.response;
			line.voiceType = *voice;
		}
		return line;
	}

	// ---- what the bot hears, for whoever decides what it says (bot/main.cpp --events-file) ---------------------------

	// A string as JSON writes it.
	[[nodiscard]] inline std::string Json(std::string_view a_text)
	{
		std::string out = "\"";
		for (const char c : a_text) {
			switch (c) {
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\r': out += "\\r"; break;
			case '\t': out += "\\t"; break;
			default:
				if (static_cast<unsigned char>(c) < 0x20) {
					out += std::format("\\u{:04x}", static_cast<unsigned>(static_cast<unsigned char>(c)));
				} else {
					out += c;
				}
			}
		}
		out += '"';
		return out;
	}

	// One event a line: {"t":"chat","id":3,"name":"Sam","text":"hi"}. a_name and a_text are left out when empty.
	[[nodiscard]] inline std::string Event(std::string_view a_type, std::uint32_t a_id, std::string_view a_name = {}, std::string_view a_text = {})
	{
		std::string out = std::format("{{\"t\":{},\"id\":{}", Json(a_type), a_id);
		if (!a_name.empty()) {
			out += ",\"name\":" + Json(a_name);
		}
		if (!a_text.empty()) {
			out += ",\"text\":" + Json(a_text);
		}
		return out + "}";
	}
}

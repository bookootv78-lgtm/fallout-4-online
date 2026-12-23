#pragma once

// Fallout 4 Online: commands typed in chat that the server answers itself ("!top", "!events", "!kick 2").
//
// A chat line from a player that starts with '!' goes to the server's table (Server.cpp handleChat) and is never passed on
// to the others. The answers go back as server lines (ChatLine with playerId 0), to the caller alone or to everyone.
// '!' rather than '/': the game swallows '/' lines itself (src/game/Extras.cpp Command), so a '!' line reaches the server
// from every client, old ones too.
//
// Pure logic, no network: the server fills a Table at start and asks it for each '!' line.

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ChatCommands
{
	inline constexpr char PREFIX = '!';

	// Who typed the command.
	struct Caller
	{
		std::uint32_t id = 0;        // the player's id in this run
		std::uint64_t identity = 0;  // their game's identity (Hello::identity): the same each time they join
		std::string   name;
		bool          admin = false;  // logged in as the server's admin (the admin commands' own business)
	};

	// One answer line: to one player (to = their id) or to everyone (to = 0).
	struct Reply
	{
		std::uint32_t to = 0;
		std::string   text;
		// A line on a channel (common/ChatChannels.h; 0: the server's plain answer): who said it (0: the server), an
		// event's kind, and for a whisper whom it is to.
		std::uint8_t  channel = 0;
		std::uint32_t from = 0;
		std::uint32_t whisperTo = 0;
		std::uint8_t  kind = 0;

		bool operator==(const Reply&) const = default;
	};
	using Replies = std::vector<Reply>;

	// a_args: what follows the command's word, spaces at the ends trimmed.
	using Handler = std::function<Replies(const Caller& a_caller, std::string_view a_args)>;

	[[nodiscard]] inline std::string Lower(std::string_view a_text)
	{
		std::string out{ a_text };
		std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return out;
	}

	[[nodiscard]] inline std::string_view Trim(std::string_view a_text)
	{
		const auto first = a_text.find_first_not_of(' ');
		if (first == std::string_view::npos) {
			return {};
		}
		return a_text.substr(first, a_text.find_last_not_of(' ') - first + 1);
	}

	class Table
	{
	public:
		// a_name without the '!', any case (matched case-blind). a_help is the line !help shows for it ("" hides it).
		// a_adminOnly: refused for a caller who isn't admin. A second Add of the same name replaces the first.
		void Add(std::string_view a_name, std::string a_help, Handler a_handler, bool a_adminOnly = false)
		{
			auto name = Lower(a_name);
			std::erase_if(entries, [&](const Entry& a_entry) { return a_entry.name == name; });
			entries.push_back({ std::move(name), std::move(a_help), std::move(a_handler), a_adminOnly });
		}

		[[nodiscard]] static bool IsCommand(std::string_view a_text) { return !a_text.empty() && a_text.front() == PREFIX; }

		// The answers to a line that IsCommand; an unknown command is answered with how to get the list.
		[[nodiscard]] Replies Run(const Caller& a_caller, std::string_view a_text) const
		{
			a_text = Trim(a_text.substr(1));
			const auto space = a_text.find(' ');
			const auto word = Lower(a_text.substr(0, space));
			const auto args = space == std::string_view::npos ? std::string_view{} : Trim(a_text.substr(space + 1));
			if (word.empty() || word == "help" || word == "commands") {
				return Help(a_caller);
			}
			for (const auto& entry : entries) {
				if (entry.name != word) {
					continue;
				}
				if (entry.adminOnly && !a_caller.admin) {
					return { { a_caller.id, "Only the server's admin can do that." } };
				}
				return entry.handler(a_caller, args);
			}
			return { { a_caller.id, "Unknown command !" + word + ". Type !help for the list." } };
		}

		// The commands this caller may use, a few to a line (a chat line holds 160 characters).
		[[nodiscard]] Replies Help(const Caller& a_caller) const
		{
			Replies     out;
			std::string line = "Commands:";
			for (const auto& entry : entries) {
				if (entry.help.empty() || (entry.adminOnly && !a_caller.admin)) {
					continue;
				}
				const auto item = (line.empty() ? "" : " ") + entry.help + ";";
				if (line.size() + item.size() > 150) {
					out.push_back({ a_caller.id, line });
					line.clear();
				}
				line += item;
			}
			out.push_back({ a_caller.id, line });
			return out;
		}

	private:
		struct Entry
		{
			std::string name;
			std::string help;
			Handler     handler;
			bool        adminOnly = false;
		};
		std::vector<Entry> entries;
	};
}

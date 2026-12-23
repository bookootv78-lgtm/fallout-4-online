#pragma once

// Fallout 4 Online: a friends list the player keeps ("/friend amy", "/friends"), a line that shows an item they carry
// ("/item stim") or where they are ("/loc"), and which line of the world's news is a friend coming or going. Pure: the
// game keeps the list in a file beside the ini (as the ignore list is) and knows what the player carries.

#include "game/ChatSocial.h"

#include <cstdint>
#include <format>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace ChatFriends
{
	inline constexpr std::size_t MAX_FRIENDS = 100;

	enum class Kind : std::uint8_t
	{
		kNone,      // not one of ours
		kFriend,    // "/friend amy"
		kUnfriend,  // "/unfriend amy"
		kList,      // "/friends", or "/friend" alone
		kItem,      // "/item stimpak"
		kLocation,  // "/loc"
		kHelp,      // "/help"
		kUsage,     // one of ours with what it needs missing
	};

	struct Parsed
	{
		Kind        kind = Kind::kNone;
		std::string rest;
	};

	[[nodiscard]] inline Parsed Parse(std::string_view a_line)
	{
		const auto line = ChatSocial::Trim(a_line);
		if (line.empty() || line[0] != '/') {
			return {};
		}
		const auto space = line.find(' ');
		auto       word = line.substr(1, space == std::string::npos ? std::string::npos : space - 1);
		std::ranges::transform(word, word.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
		auto rest = space == std::string::npos ? std::string{} : ChatSocial::Trim(std::string_view{ line }.substr(space + 1));
		if (word == "friends" || (word == "friend" && rest.empty())) {
			return { Kind::kList, {} };
		}
		if (word == "friend") {
			return { Kind::kFriend, std::move(rest) };
		}
		if (word == "unfriend") {
			return rest.empty() ? Parsed{ Kind::kUsage, {} } : Parsed{ Kind::kUnfriend, std::move(rest) };
		}
		if (word == "item") {
			return rest.empty() ? Parsed{ Kind::kUsage, {} } : Parsed{ Kind::kItem, std::move(rest) };
		}
		if (word == "loc" || word == "location" || word == "where") {
			return { Kind::kLocation, {} };
		}
		if (word == "help") {
			return { Kind::kHelp, {} };
		}
		return {};
	}

	// Whether a name is on the list (names are compared as ChatSocial::Key makes them).
	[[nodiscard]] inline bool Has(const std::set<std::string>& a_friends, std::string_view a_name)
	{
		const auto key = ChatSocial::Key(a_name);
		return !key.empty() && a_friends.contains(key);
	}

	// "/friends": each friend, with those playing now first and marked. a_here: the names of the players here.
	struct Listed
	{
		std::vector<std::string> online;
		std::vector<std::string> offline;
	};

	[[nodiscard]] inline Listed List(const std::set<std::string>& a_friends, const std::vector<std::string>& a_here)
	{
		Listed out;
		std::set<std::string> here;
		for (const auto& name : a_here) {
			here.insert(ChatSocial::Key(name));
		}
		for (const auto& name : a_friends) {
			(here.contains(name) ? out.online : out.offline).push_back(name);
		}
		return out;
	}

	[[nodiscard]] inline std::string Joined(const std::vector<std::string>& a_names)
	{
		std::string out;
		for (const auto& name : a_names) {
			out += (out.empty() ? "" : ", ") + name;
		}
		return out;
	}

	// The world's news of a player joining or leaving ("amy joined (3 online)."): who, and which. None for any other line.
	struct Came
	{
		std::string name;
		bool        joined = false;
	};

	[[nodiscard]] inline std::optional<Came> CameOrWent(std::string_view a_text)
	{
		for (const auto& [mark, joined] : { std::pair<std::string_view, bool>{ " joined (", true }, { " left (", false } }) {
			// The last such mark: a name may hold the words itself.
			if (const auto at = a_text.rfind(mark); at != std::string_view::npos && at > 0 && a_text.ends_with(" online).")) {
				return Came{ std::string{ a_text.substr(0, at) }, joined };
			}
		}
		return std::nullopt;
	}

	// The item of a_names that "/item <what>" means: the one named so (whatever its capitals), else the only one
	// whose name starts so, else the only one whose name holds it. None when nothing or more than one fits.
	[[nodiscard]] inline std::optional<std::size_t> FindItem(const std::vector<std::string>& a_names, std::string_view a_what)
	{
		const auto what = ChatSocial::Key(a_what);
		if (what.empty()) {
			return std::nullopt;
		}
		std::optional<std::size_t> starts, holds;
		std::size_t                startCount = 0, holdCount = 0;
		for (std::size_t i = 0; i < a_names.size(); ++i) {
			auto name = std::string{ a_names[i] };
			std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
			if (name == what) {
				return i;
			}
			if (name.starts_with(what)) {
				starts = i;
				++startCount;
			}
			if (name.find(what) != std::string::npos) {
				holds = i;
				++holdCount;
			}
		}
		return startCount == 1 ? starts : startCount == 0 && holdCount == 1 ? holds : std::nullopt;
	}

	// What everyone reads.
	[[nodiscard]] inline std::string ItemLine(std::string_view a_name, std::uint32_t a_count)
	{
		return a_count > 1 ? std::format("[Item] {} x{}", a_name, a_count) : std::format("[Item] {}", a_name);
	}

	// A quest and what it asks for now: "[Quest] The First Step: Talk to Sturges". The game's own marks in an
	// objective ("<Alias=Dog>") are left out: no game shows them filled in from another's quest.
	[[nodiscard]] inline std::string QuestLine(std::string_view a_quest, std::string_view a_objective)
	{
		std::string objective;
		bool        mark = false;
		for (const char c : a_objective) {
			if (c == '<') {
				mark = true;
			} else if (c == '>') {
				mark = false;
			} else if (!mark) {
				objective.push_back(c);
			}
		}
		objective = ChatSocial::Trim(objective);
		return objective.empty() ? std::format("[Quest] {}", a_quest) : std::format("[Quest] {}: {}", a_quest, objective);
	}

	// Which of the quests "/quest <what>" means: the first when nothing is asked for, else the first whose name holds
	// it (whatever its capitals). None when none does, or there are no quests.
	[[nodiscard]] inline std::optional<std::size_t> FindQuest(const std::vector<std::string>& a_names, std::string_view a_what)
	{
		const auto what = ChatSocial::Key(a_what);
		for (std::size_t i = 0; i < a_names.size(); ++i) {
			auto name = std::string{ a_names[i] };
			std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
			if (what.empty() || name.find(what) != std::string::npos) {
				return i;
			}
		}
		return std::nullopt;
	}

	[[nodiscard]] inline std::string LocationLine(std::string_view a_place)
	{
		return std::format("[Location] I'm at {}.", a_place);
	}
}

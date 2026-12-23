#pragma once

#include "FormIds.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Fallout 4 Online: the looks a server's keeper approves for its players' stand-ins (Options::looksFile, --looks-file).
// Kept free of the network and the game so it can be tested.
//
// A player asks to be shown as an NPC (Hello.appearance). A game places a friend's stand-in from one of the two plain
// settlers, or from its own ini's pick, and from nothing else on a friend's word: any other NPC brings its own scripts
// and factions into that game (src/game/RemoteEdits.h, AllowedAppearance). A server's keeper can vouch for more: the
// character of a mod every player there has (mod-rules.txt requires it), so a bot player can be shown as that
// character. The file names them one a line,
//
//     Plugin.esp|00ABCD        # the plugin the NPC is from, and its form ID there (the load-order byte left out)
//
// and the server tells each game that joins which of them the session's plugins can name (kApprovedLooks). A game then
// places a friend who asks for one of those as it. What the keeper vouches for is theirs to judge: the NPC's own
// scripts run on the stand-in, in every player's game.
namespace ApprovedLooks
{
	inline constexpr std::size_t MAX = 32;  // as Protocol::MAX_APPROVED_LOOKS

	struct Entry
	{
		std::string   plugin;
		std::uint32_t id = 0;  // the form's ID within its plugin

		bool operator==(const Entry&) const = default;
	};

	// The file's entries, at most MAX, none twice. "#" starts a comment; a line that is no entry is left out.
	[[nodiscard]] inline std::vector<Entry> Parse(std::string_view a_text)
	{
		std::vector<Entry> out;
		if (a_text.starts_with("\xEF\xBB\xBF")) {
			a_text.remove_prefix(3);
		}
		while (!a_text.empty() && out.size() < MAX) {
			const auto end = a_text.find('\n');
			auto       line = a_text.substr(0, end);
			a_text.remove_prefix(end == std::string_view::npos ? a_text.size() : end + 1);
			if (const auto comment = line.find('#'); comment != std::string_view::npos) {
				line = line.substr(0, comment);
			}
			const auto trim = [](std::string_view a_part) {
				while (!a_part.empty() && (a_part.front() == ' ' || a_part.front() == '\t')) {
					a_part.remove_prefix(1);
				}
				while (!a_part.empty() && (a_part.back() == ' ' || a_part.back() == '\t' || a_part.back() == '\r')) {
					a_part.remove_suffix(1);
				}
				return a_part;
			};
			const auto bar = line.rfind('|');
			if (bar == std::string_view::npos) {
				continue;
			}
			const auto    plugin = trim(line.substr(0, bar));
			const auto    digits = trim(line.substr(bar + 1));
			std::uint32_t id = 0;
			if (plugin.empty() || digits.empty() || digits.size() > 8) {
				continue;
			}
			const auto [stop, error] = std::from_chars(digits.data(), digits.data() + digits.size(), id, 16);
			if (error != std::errc{} || stop != digits.data() + digits.size() || (id & FormIds::FULL_LOCAL) == 0) {
				continue;
			}
			Entry entry{ std::string(plugin), id & FormIds::FULL_LOCAL };
			if (std::ranges::find(out, entry) == out.end()) {
				out.push_back(std::move(entry));
			}
		}
		return out;
	}

	// The entries as the session numbers them (a_session: the session's plugin table), those whose plugin it has.
	[[nodiscard]] inline std::vector<std::uint32_t> InSession(const std::vector<Entry>& a_entries, const FormIds::Table& a_session)
	{
		std::vector<std::uint32_t> out;
		for (const auto& entry : a_entries) {
			const auto place = a_session.Find(entry.plugin);
			if (!place) {
				continue;
			}
			const auto form = FormIds::Compose(*place, entry.id & (place->light ? FormIds::LIGHT_LOCAL : FormIds::FULL_LOCAL));
			if (form && *form != 0 && std::ranges::find(out, *form) == out.end()) {
				out.push_back(*form);
			}
		}
		return out;
	}

	// Whether a_base is one of the approved (a_approved: as the game was told, in its own numbering).
	[[nodiscard]] constexpr bool Has(std::span<const std::uint32_t> a_approved, std::uint32_t a_base)
	{
		return a_base != 0 && std::ranges::find(a_approved, a_base) != a_approved.end();
	}
}

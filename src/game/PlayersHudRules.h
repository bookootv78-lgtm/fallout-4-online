#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Name.h"
#include "Text.h"

// Fallout 4 Online: the players online list in the HUD's top-left corner (PlayersHud), kept free of the game so it
// can be tested: what the panel says (a header with the count, then one row per player with their level, our own
// player first), how big it is and where it sits. The panel is placed inside the part of the HUD's stage that is on
// the screen: on a screen that isn't 16:9 the stage's left edge is off it, and a list at a fixed spot lost the start
// of every name there.
namespace PlayersHudRules
{
	inline constexpr std::size_t MAX_ROWS = 10;      // more than this: the rest as "+N more"
	inline constexpr std::size_t NAME_LENGTH = 24;   // characters; longer names end in "..."

	struct Player
	{
		std::string                  name;
		std::optional<std::uint16_t> level;  // not known yet (no status heard from them)
		bool                         self = false;
		bool                         lfg = false;  // looking for a group (!lfg): marked after the name
	};

	// A name as it shows: control characters (a line break from a player's name would break the list) dropped, and
	// cut to NAME_LENGTH characters. Counted and cut in characters, never inside one: half a character shows as a box.
	[[nodiscard]] inline std::string Cut(std::string a_name)
	{
		std::erase_if(a_name, [](unsigned char c) { return c < 0x20 || c == 0x7F; });
		std::size_t characters = 0;
		std::size_t keep = 0;  // bytes of the first NAME_LENGTH - 3 characters
		for (std::size_t at = 0; at < a_name.size(); ++characters) {
			if (characters == NAME_LENGTH - 3) {
				keep = at;
			}
			const auto character = Name::Decode(a_name, at);
			at += character ? character->length : 1;  // a stray byte counts as one
		}
		if (characters > NAME_LENGTH) {
			a_name.resize(keep);
			a_name += "...";
		}
		return a_name.empty() ? std::string{ "?" } : a_name;
	}

	struct Row
	{
		std::string name;
		std::string level;  // "" = not known yet
		bool        self = false;

		bool operator==(const Row&) const = default;
	};

	// What the panel says.
	struct Panel
	{
		std::string      title;  // "PLAYERS ONLINE"
		std::string      count;  // "3", at the header's right
		std::vector<Row> rows;
		std::string      more;   // "+3 more", or "" when everyone fits

		bool operator==(const Panel&) const = default;
	};

	[[nodiscard]] inline Panel Build(std::vector<Player> a_players)
	{
		std::ranges::stable_sort(a_players, [](const Player& a, const Player& b) {
			if (a.self != b.self) {
				return a.self;
			}
			return std::ranges::lexicographical_compare(a.name, b.name, [](unsigned char x, unsigned char y) { return std::tolower(x) < std::tolower(y); });
		});
		Panel panel;
		panel.title = ::Text::Get("online.players_title");
		panel.count = std::to_string(a_players.size());
		const auto shown = (std::min)(a_players.size(), MAX_ROWS);
		for (std::size_t i = 0; i < shown; ++i) {
			const auto& player = a_players[i];
			panel.rows.push_back({ Cut(player.name) + (player.lfg ? " " + ::Text::Get("chat.mark_lfg") : std::string{}), player.level ? ::Text::Format("online.players_level", { { "level", *player.level } }) : std::string{}, player.self });
		}
		if (a_players.size() > shown) {
			panel.more = ::Text::Format("online.players_more", { { "n", a_players.size() - shown } });
		}
		return panel;
	}

	// The panel's measures, in the HUD stage's units (1280 x 720 on a 16:9 screen).
	inline constexpr double MARGIN_X = 28.0;      // from the screen's edge
	inline constexpr double MARGIN_Y = 22.0;
	inline constexpr double PAD_X = 12.0;         // from the panel's edge to its text
	inline constexpr double PAD_Y = 7.0;
	inline constexpr double ACCENT = 3.0;         // the colored bar down the left edge
	inline constexpr double HEADER_HEIGHT = 20.0;
	inline constexpr double RULE_GAP = 5.0;       // header, rule, rows
	inline constexpr double ROW_HEIGHT = 19.0;
	inline constexpr double COLUMN_GAP = 20.0;    // between a name and its level
	inline constexpr double MIN_WIDTH = 176.0;
	inline constexpr double TITLE_SIZE = 12.0;
	inline constexpr double ROW_SIZE = 15.0;
	inline constexpr double GUTTER = 4.0;         // a text field is this much wider than its text

	// How wide a text is when the HUD can't say (about what the game's bold font takes).
	[[nodiscard]] inline double EstimateWidth(std::string_view a_text, double a_size)
	{
		std::size_t characters = 0;
		for (std::size_t at = 0; at < a_text.size(); ++characters) {
			const auto character = Name::Decode(a_text, at);
			at += character ? character->length : 1;
		}
		return static_cast<double>(characters) * a_size * 0.70;
	}

	// The width a text field takes: the wider of what the HUD measured and the estimate, plus the gutter. Never the
	// measure alone: in a game the HUD measured the names narrower than it then drew them (the list came out at its
	// least width with seven players in it), and a field as wide as that measure cut every name off. A field too wide
	// costs nothing; one too narrow loses letters.
	[[nodiscard]] inline double FieldWidth(std::optional<double> a_measured, std::string_view a_text, double a_size)
	{
		const auto estimate = EstimateWidth(a_text, a_size);
		const auto text = a_measured && *a_measured > estimate ? *a_measured : estimate;
		return text + GUTTER + 2.0;
	}

	// The widths of the panel's texts, as FieldWidth gave them.
	struct Widths
	{
		double title = 0.0;
		double count = 0.0;
		double name = 0.0;   // the widest name (or the "+N more" line)
		double level = 0.0;  // the widest level, 0 when no level is known
	};

	struct Size
	{
		double width = 0.0;
		double height = 0.0;
	};

	// Wide enough that nothing in it is cut, whatever the names are.
	[[nodiscard]] inline Size SizeOf(const Panel& a_panel, const Widths& a_widths)
	{
		const auto header = a_widths.title + COLUMN_GAP + a_widths.count;
		const auto row = a_widths.name + (a_widths.level > 0.0 ? COLUMN_GAP + a_widths.level : 0.0);
		const auto lines = a_panel.rows.size() + (a_panel.more.empty() ? 0 : 1);
		return { (std::max)(MIN_WIDTH, ACCENT + PAD_X * 2.0 + (std::max)(header, row)),
			PAD_Y * 2.0 + HEADER_HEIGHT + (lines ? RULE_GAP + static_cast<double>(lines) * ROW_HEIGHT : 0.0) };
	}

	// Where a row's text starts, down from the panel's top.
	[[nodiscard]] inline double RowTop(std::size_t a_row)
	{
		return PAD_Y + HEADER_HEIGHT + RULE_GAP + static_cast<double>(a_row) * ROW_HEIGHT;
	}

	// The part of the HUD's stage that is on the screen (Movie::GetVisibleFrameRect), in its own units.
	struct Stage
	{
		double left = 0.0;
		double top = 0.0;
		double right = 1280.0;
		double bottom = 720.0;
	};

	struct Spot
	{
		double x = MARGIN_X;
		double y = MARGIN_Y;
		double scale = 1.0;
	};

	// The panel's top-left corner: a margin in from the screen's own corner, wherever on the stage that is. A panel
	// too wide or tall for the screen is drawn smaller, down to half size. A stage that makes no sense (no size, or
	// not a number) is taken as the whole 16:9 stage.
	[[nodiscard]] inline Spot Place(Stage a_stage, const Size& a_size)
	{
		if (!(a_stage.right - a_stage.left >= 100.0) || !(a_stage.bottom - a_stage.top >= 100.0)) {
			a_stage = {};
		}
		Spot spot;
		spot.x = a_stage.left + MARGIN_X;
		spot.y = a_stage.top + MARGIN_Y;
		const auto roomX = a_stage.right - a_stage.left - MARGIN_X * 2.0;
		const auto roomY = a_stage.bottom - a_stage.top - MARGIN_Y * 2.0;
		if (a_size.width > 0.0 && a_size.height > 0.0) {
			spot.scale = std::clamp((std::min)(roomX / a_size.width, roomY / a_size.height), 0.5, 1.0);
		}
		return spot;
	}

	// Fallout 4 Online: the list sits beside the chat box, as a table of the players next to the talk (the keeper's
	// wish: "put the names in a chart by the chat instead of up top"). Where the chat box is, as the list needs it.
	struct Beside
	{
		bool   right = false;     // the chat box is in a right corner: the list goes to its left
		bool   top = false;       // in a top corner: both hang down from the same line
		double chatWidth = 400.0;
		double edgeGap = 132.0;   // the chat box's own gap from the screen's bottom (or top, in a top corner)

		bool operator==(const Beside&) const = default;
	};

	// Between the chat box and the list: a hairline, so the two read as one box with the players as its second
	// column (the keeper: "put them like in the chat somehow incorporate").
	inline constexpr double BESIDE_GAP = 2.0;

	// Beside the chat box, towards the middle of the screen, its bottom edge level with the box's (in a top corner
	// its top edge). A list too big for the room left is drawn smaller, down to half size, and never off the screen.
	[[nodiscard]] inline Spot PlaceBeside(Stage a_stage, const Size& a_size, const Beside& a_beside)
	{
		if (!(a_stage.right - a_stage.left >= 100.0) || !(a_stage.bottom - a_stage.top >= 100.0)) {
			a_stage = {};
		}
		const auto chat = std::isfinite(a_beside.chatWidth) ? std::clamp(a_beside.chatWidth, 0.0, 800.0) : 400.0;
		const auto gap = std::isfinite(a_beside.edgeGap) ? std::clamp(a_beside.edgeGap, 0.0, 400.0) : 132.0;
		const auto roomX = a_stage.right - a_stage.left - MARGIN_X * 2.0 - chat - BESIDE_GAP;
		const auto roomY = a_stage.bottom - a_stage.top - gap - MARGIN_Y;
		Spot       spot;
		if (a_size.width > 0.0 && a_size.height > 0.0) {
			spot.scale = std::clamp((std::min)(roomX / a_size.width, roomY / a_size.height), 0.5, 1.0);
		}
		const auto width = a_size.width * spot.scale;
		const auto height = a_size.height * spot.scale;
		spot.x = a_beside.right ? a_stage.right - MARGIN_X - chat - BESIDE_GAP - width : a_stage.left + MARGIN_X + chat + BESIDE_GAP;
		spot.x = std::clamp(spot.x, a_stage.left, (std::max)(a_stage.left, a_stage.right - width));
		spot.y = a_beside.top ? a_stage.top + gap : a_stage.bottom - gap - height;
		spot.y = std::clamp(spot.y, a_stage.top, (std::max)(a_stage.top, a_stage.bottom - height));
		return spot;
	}
}

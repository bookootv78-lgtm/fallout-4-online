#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Name.h"
#include "Text.h"
#include "game/PlayersHudRules.h"

// Fallout 4 Online: the chat box in the HUD's bottom-left corner (ChatHud), kept free of the game so it can be
// tested: which lines show and for how long, what the box says while a line is being typed, how big it is and where
// it sits. Like the players list (PlayersHudRules), it is placed inside the part of the HUD's stage that is on the
// screen, and it shares that panel's measures so the two look like one set.
namespace ChatHudRules
{
	inline constexpr double      SHOW_FOR = 20.0;       // seconds a line stays up when nobody is typing
	inline constexpr std::size_t IDLE_LINES = 6;        // the newest lines shown then
	inline constexpr std::size_t TYPING_LINES = 10;     // while typing: more of the talk, whatever its age
	inline constexpr std::size_t MAX_ROWS = 12;         // rows of text, as far as can be told before the HUD wraps them
	inline constexpr std::size_t NAME_LENGTH = PlayersHudRules::NAME_LENGTH;

	// The box's measures, in the HUD stage's units (1280 x 720 on a 16:9 screen).
	inline constexpr double WIDTH = 400.0;
	inline constexpr double MARGIN_X = PlayersHudRules::MARGIN_X;
	inline constexpr double BOTTOM_GAP = 132.0;         // from the screen's bottom: clear of the health bar and compass
	inline constexpr double TOP_GAP = 150.0;            // and never up into the players list
	inline constexpr double PAD_X = PlayersHudRules::PAD_X;
	inline constexpr double PAD_Y = PlayersHudRules::PAD_Y;
	inline constexpr double ACCENT = PlayersHudRules::ACCENT;
	inline constexpr double TEXT_SIZE = PlayersHudRules::ROW_SIZE;
	inline constexpr double ROW_HEIGHT = PlayersHudRules::ROW_HEIGHT;
	inline constexpr double RULE_GAP = 6.0;             // the talk, a thin rule, the line being typed
	inline constexpr double TEXT_WIDTH = WIDTH - ACCENT - PAD_X * 2.0;

	// One chat line as Online keeps it.
	struct Entry
	{
		std::string who;     // "Server", "You" or a player's name
		std::string text;
		bool        server = false;
		double      age = 0.0;  // seconds since it came
	};

	// A text as the box shows it: no control characters (a line break in a line would pass for a second line).
	[[nodiscard]] inline std::string Clean(std::string a_text)
	{
		std::erase_if(a_text, [](unsigned char c) { return c < 0x20 || c == 0x7F; });
		return a_text;
	}

	// How long a text is to the HUD, whose text fields count in UTF-16 units: a character past U+FFFF takes two.
	[[nodiscard]] inline std::size_t Utf16Length(std::string_view a_text)
	{
		std::size_t units = 0;
		for (std::size_t at = 0; at < a_text.size();) {
			const auto character = Name::Decode(a_text, at);
			units += character && character->point > 0xFFFF ? 2 : 1;  // a stray byte shows as one box
			at += character ? character->length : 1;
		}
		return units;
	}

	// About how many rows a line takes once the HUD has wrapped it to the box's width.
	[[nodiscard]] inline std::size_t EstimateRows(std::string_view a_line)
	{
		const auto width = PlayersHudRules::EstimateWidth(a_line, TEXT_SIZE);
		return static_cast<std::size_t>((std::max)(1.0, std::ceil(width / TEXT_WIDTH)));
	}

	// A name in the talk, to be colored: where it starts and ends in the box's text, in the HUD's own count.
	struct NameSpan
	{
		std::size_t begin = 0;
		std::size_t end = 0;
		bool        server = false;

		bool operator==(const NameSpan&) const = default;
	};

	// What the box says.
	struct Panel
	{
		std::string           log;    // the lines, oldest first, one per line; "" for none
		std::vector<NameSpan> names;
		bool                  typing = false;
		std::string           input;  // "Say: hello_" (typing only)
		std::string           hint;   // "Enter sends - Esc closes" (typing, nothing typed yet)

		bool operator==(const Panel&) const = default;
	};

	// The box for these lines (oldest first), or none when there is nothing to show: nobody is typing and every line
	// has had its time. a_typed is the line being typed, or none when the chat key hasn't opened the box.
	[[nodiscard]] inline std::optional<Panel> Build(const std::vector<Entry>& a_entries, const std::optional<std::string>& a_typed, bool a_cursor)
	{
		struct Line
		{
			std::string name;
			std::string text;
			bool        server = false;
		};
		// Newest first, until the box is full.
		std::vector<Line> lines;
		std::size_t       rows = 0;
		const auto        most = a_typed ? TYPING_LINES : IDLE_LINES;
		for (auto entry = a_entries.rbegin(); entry != a_entries.rend() && lines.size() < most; ++entry) {
			if (!a_typed && entry->age >= SHOW_FOR) {
				break;  // older ones came before it
			}
			Line line{ PlayersHudRules::Cut(entry->who) + ":", Clean(entry->text), entry->server };
			const auto takes = EstimateRows(line.name + " " + line.text);
			if (!lines.empty() && rows + takes > MAX_ROWS) {
				break;
			}
			rows += takes;
			lines.push_back(std::move(line));
		}
		if (lines.empty() && !a_typed) {
			return std::nullopt;
		}
		Panel       panel;
		std::size_t at = 0;  // in UTF-16 units
		for (auto line = lines.rbegin(); line != lines.rend(); ++line) {
			if (!panel.log.empty()) {
				panel.log += "\n";
				++at;
			}
			const auto name = Utf16Length(line->name);
			panel.names.push_back({ at, at + name, line->server });
			panel.log += line->name + " " + line->text;
			at += name + 1 + Utf16Length(line->text);
		}
		if (a_typed) {
			panel.typing = true;
			panel.input = ::Text::Get("chat.say") + " " + Clean(*a_typed) + (a_cursor ? "_" : "");
			if (a_typed->empty()) {
				panel.hint = ::Text::Get("chat.box_hint");
			}
		}
		return panel;
	}

	// How tall a wrapped text is when the HUD can't say.
	[[nodiscard]] inline double EstimateHeight(std::string_view a_text)
	{
		std::size_t rows = 0;
		for (std::size_t at = 0; at <= a_text.size();) {
			const auto end = (std::min)(a_text.find('\n', at), a_text.size());
			rows += EstimateRows(a_text.substr(at, end - at));
			at = end + 1;
		}
		return static_cast<double>(rows) * ROW_HEIGHT;
	}

	// The height a text field takes: what the HUD measured plus the gutter, or the estimate when it measured nothing.
	[[nodiscard]] inline double FieldHeight(std::optional<double> a_measured, std::string_view a_text)
	{
		if (a_text.empty()) {
			return 0.0;
		}
		const auto text = a_measured && *a_measured > 0.0 ? *a_measured : EstimateHeight(a_text);
		return text + PlayersHudRules::GUTTER + 2.0;
	}

	// Where the box's parts sit, down from its top.
	struct Layout
	{
		double width = WIDTH;
		double height = 0.0;
		double logTop = PAD_Y;
		double ruleTop = 0.0;   // the thin rule over the line being typed; only while typing with lines above it
		bool   rule = false;
		double inputTop = 0.0;  // the line being typed, and the hint under it
		double hintTop = 0.0;
	};

	[[nodiscard]] inline Layout LayOut(const Panel& a_panel, double a_logHeight, double a_inputHeight, double a_hintHeight)
	{
		Layout layout;
		auto   at = PAD_Y + a_logHeight;
		if (a_panel.typing) {
			if (a_logHeight > 0.0) {
				layout.rule = true;
				layout.ruleTop = at + RULE_GAP / 2.0;
				at += RULE_GAP + 1.0;
			}
			layout.inputTop = at;
			at += a_inputHeight;
			layout.hintTop = at;
			at += a_hintHeight;
		}
		layout.height = at + PAD_Y;
		return layout;
	}

	// The box's top-left corner: a margin in from the screen's left edge, its bottom a fixed gap over the screen's
	// bottom so it grows upwards and stays clear of the health bar. A box too tall for the room between that and the
	// players list is drawn smaller, down to half size. A stage that makes no sense is taken as the whole 16:9 stage.
	[[nodiscard]] inline PlayersHudRules::Spot Place(PlayersHudRules::Stage a_stage, const Layout& a_layout)
	{
		if (!(a_stage.right - a_stage.left >= 100.0) || !(a_stage.bottom - a_stage.top >= 100.0)) {
			a_stage = {};
		}
		PlayersHudRules::Spot spot;
		const auto            roomX = a_stage.right - a_stage.left - MARGIN_X * 2.0;
		const auto            roomY = a_stage.bottom - a_stage.top - BOTTOM_GAP - TOP_GAP;
		if (a_layout.width > 0.0 && a_layout.height > 0.0) {
			spot.scale = std::clamp((std::min)(roomX / a_layout.width, roomY / a_layout.height), 0.5, 1.0);
		}
		spot.x = a_stage.left + MARGIN_X;
		spot.y = a_stage.bottom - BOTTOM_GAP - a_layout.height * spot.scale;
		return spot;
	}
}

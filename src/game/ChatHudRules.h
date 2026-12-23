#pragma once

#include <algorithm>
#include <array>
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
		std::string   who;     // "Server", "You" or a player's name
		std::string   text;
		bool          server = false;
		double        age = 0.0;  // seconds since it came
		std::uint32_t player = 0;  // who said it: 0 for the server
		bool          self = false;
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

	// One line of the talk as the box shows it: "name: text", the name colored (its first `name` UTF-16 units).
	struct Line
	{
		std::string   name;        // "amy:"
		std::string   text;
		bool          server = false;
		std::uint32_t trade = 0;   // another player's line: a click on the name asks them to trade (0: not one to click)

		[[nodiscard]] std::string Whole() const { return name + " " + text; }

		bool operator==(const Line&) const = default;
	};

	// What a click in the box does.
	enum class Click : std::uint8_t
	{
		kNone,
		kTrade,    // a name: ask that player to trade
		kAccept,   // the trade request over the talk
		kDecline,
		kBlock,    // decline, and no more requests from that player
	};

	// A trade request that waits for our answer, shown over the talk.
	struct Ask
	{
		std::string              text;     // "amy wants to trade"
		std::vector<std::string> buttons;  // Accept, Decline, Block: while the box is open (there is a cursor then)
		std::string              hint;     // else how to get to them: "Press Y to answer"

		bool operator==(const Ask&) const = default;
	};
	inline constexpr std::array<Click, 3> ASK_BUTTONS{ Click::kAccept, Click::kDecline, Click::kBlock };

	// What the box says.
	struct Panel
	{
		std::optional<Ask> ask;
		std::vector<Line>  lines;  // oldest first
		bool               typing = false;
		std::string        input;  // "Say: hello_" (typing only)
		std::string        hint;   // "Enter sends - Esc closes" (typing, nothing typed yet)

		bool operator==(const Panel&) const = default;
	};

	// The line being typed (ChatEdit): what is before the cursor and after it, a note for under the line (matching
	// commands, the character counter) and how many of the newest lines the talk is scrolled past.
	struct Typing
	{
		std::string before;
		std::string after;
		std::string note;
		std::size_t scroll = 0;

		bool operator==(const Typing&) const = default;
	};

	// The box for these lines (oldest first), or none when there is nothing to show: nobody is typing, nobody asks
	// for a trade and every line has had its time. a_typed is the line being typed, or none when the chat key hasn't
	// opened the box. a_asking is the player whose trade request waits ("" for none); a_chatKey names the chat key.
	[[nodiscard]] inline std::optional<Panel> BuildTyping(const std::vector<Entry>& a_entries, const std::optional<Typing>& a_typed, bool a_cursor, const std::string& a_asking = {},
		const std::string& a_chatKey = {})
	{
		// Newest first, until the box is full.
		std::vector<Line> lines;
		std::size_t       rows = 0;
		const auto        most = a_typed ? TYPING_LINES : IDLE_LINES;
		// Scrolled back (Page Up, typing only): the newest lines are passed over, the oldest always left in sight.
		const auto skip = a_typed && !a_entries.empty() ? (std::min)(a_typed->scroll, a_entries.size() - 1) : std::size_t{ 0 };
		for (auto entry = a_entries.rbegin() + static_cast<std::ptrdiff_t>(skip); entry != a_entries.rend() && lines.size() < most; ++entry) {
			if (!a_typed && entry->age >= SHOW_FOR) {
				break;  // older ones came before it
			}
			Line line{ PlayersHudRules::Cut(entry->who) + ":", Clean(entry->text), entry->server, entry->server || entry->self ? 0 : entry->player };
			const auto takes = EstimateRows(line.Whole());
			if (!lines.empty() && rows + takes > MAX_ROWS) {
				break;
			}
			rows += takes;
			lines.push_back(std::move(line));
		}
		if (lines.empty() && !a_typed && a_asking.empty()) {
			return std::nullopt;
		}
		Panel panel;
		panel.lines.assign(lines.rbegin(), lines.rend());
		if (!a_asking.empty()) {
			Ask ask;
			ask.text = ::Text::Format("chat.trade_ask", { { "player", PlayersHudRules::Cut(a_asking) } });
			if (a_typed) {
				ask.buttons = { ::Text::Get("trade.accept"), ::Text::Get("trade.decline"), ::Text::Get("chat.trade_block") };
			} else {
				ask.hint = ::Text::Format("chat.trade_ask_hint", { { "key", a_chatKey } });
			}
			panel.ask = std::move(ask);
		}
		if (a_typed) {
			panel.typing = true;
			// The cursor: at the end it blinks; inside the line it is a bar that stays, so the text doesn't jump about.
			const auto after = Clean(a_typed->after);
			panel.input = ::Text::Get("chat.say") + " " + Clean(a_typed->before) + (after.empty() ? (a_cursor ? "_" : "") : "|") + after;
			if (skip > 0) {
				panel.hint = ::Text::Get("chat.box_scrolled");
			} else if (!a_typed->note.empty()) {
				panel.hint = Clean(a_typed->note);
			} else if (a_typed->before.empty() && a_typed->after.empty()) {
				const bool names = std::ranges::any_of(panel.lines, [](const Line& a_line) { return a_line.trade != 0; });
				panel.hint = ::Text::Get(names ? "chat.box_hint_trade" : "chat.box_hint");
			}
		}
		return panel;
	}

	// The same for a line with its cursor at the end and nothing more to say about it.
	[[nodiscard]] inline std::optional<Panel> Build(const std::vector<Entry>& a_entries, const std::optional<std::string>& a_typed, bool a_cursor, const std::string& a_asking = {},
		const std::string& a_chatKey = {})
	{
		return BuildTyping(a_entries, a_typed ? std::optional{ Typing{ *a_typed, {}, {}, 0 } } : std::nullopt, a_cursor, a_asking, a_chatKey);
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

	inline constexpr double ASK_GAP = 4.0;         // between the request's text and its buttons
	inline constexpr double BUTTON_HEIGHT = 24.0;
	inline constexpr double BUTTON_GAP = 8.0;
	inline constexpr double BUTTON_PAD = 10.0;     // a button's text from its sides

	// Where the box's parts sit, down from its top.
	struct Layout
	{
		double              width = WIDTH;
		double              height = 0.0;
		double              askTop = 0.0;      // the trade request's text
		double              buttonsTop = 0.0;  // its buttons, or its hint
		double              askRuleTop = 0.0;  // the rule under it
		bool                askRule = false;
		std::vector<double> lineTops;
		double              ruleTop = 0.0;   // the thin rule over the line being typed; only while typing with lines above it
		bool                rule = false;
		double              inputTop = 0.0;  // the line being typed, and the hint under it
		double              hintTop = 0.0;
	};

	// a_askHeight is the request's text, a_askRow its buttons or hint (both 0 with no request); a_lines the height of
	// each line of the talk.
	[[nodiscard]] inline Layout LayOut(const Panel& a_panel, double a_askHeight, double a_askRow, const std::vector<double>& a_lines, double a_inputHeight, double a_hintHeight)
	{
		Layout layout;
		auto   at = PAD_Y;
		const bool below = !a_lines.empty() || a_panel.typing;
		if (a_panel.ask) {
			layout.askTop = at;
			at += a_askHeight + ASK_GAP;
			layout.buttonsTop = at;
			at += a_askRow;
			if (below) {
				layout.askRule = true;
				layout.askRuleTop = at + RULE_GAP / 2.0;
				at += RULE_GAP + 1.0;
			}
		}
		for (const auto line : a_lines) {
			layout.lineTops.push_back(at);
			at += line;
		}
		if (a_panel.typing) {
			if (!a_lines.empty()) {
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

	// A place in the box a click does something, in the box's own units from its top-left corner.
	struct Target
	{
		double        left = 0.0;
		double        top = 0.0;
		double        right = 0.0;
		double        bottom = 0.0;
		Click         click = Click::kNone;
		std::uint32_t player = 0;  // kTrade: whom
	};

	// A name in the talk: its first row, as wide as the name (a little more, to be easy to hit).
	[[nodiscard]] inline Target NameTarget(double a_lineTop, double a_nameWidth, std::uint32_t a_player)
	{
		const auto left = ACCENT + PAD_X;
		return { left - 4.0, a_lineTop, left + a_nameWidth + 4.0, a_lineTop + ROW_HEIGHT + 3.0, Click::kTrade, a_player };
	}

	// The request's buttons, left to right: where each starts and how wide it is, from the width of its text.
	[[nodiscard]] inline std::vector<Target> ButtonTargets(double a_top, const std::vector<double>& a_textWidths)
	{
		std::vector<Target> targets;
		auto                at = ACCENT + PAD_X;
		for (std::size_t i = 0; i < a_textWidths.size() && i < ASK_BUTTONS.size(); ++i) {
			const auto width = a_textWidths[i] + BUTTON_PAD * 2.0;
			targets.push_back({ at, a_top, at + width, a_top + BUTTON_HEIGHT, ASK_BUTTONS[i], 0 });
			at += width + BUTTON_GAP;
		}
		return targets;
	}

	// A click on the screen, as fractions of it (0,0 top left to 1,1 bottom right), against the box's targets as they
	// were drawn: the box at a_spot on a_stage, the part of the HUD's stage that is on the screen.
	struct Hit
	{
		Click         click = Click::kNone;
		std::uint32_t player = 0;
	};

	[[nodiscard]] inline Hit HitTest(const std::vector<Target>& a_targets, PlayersHudRules::Stage a_stage, const PlayersHudRules::Spot& a_spot, double a_u, double a_v)
	{
		if (!(a_stage.right - a_stage.left >= 100.0) || !(a_stage.bottom - a_stage.top >= 100.0)) {
			a_stage = {};
		}
		if (!(a_spot.scale > 0.0) || !(a_u >= 0.0 && a_u <= 1.0 && a_v >= 0.0 && a_v <= 1.0)) {
			return {};
		}
		const auto x = (a_stage.left + a_u * (a_stage.right - a_stage.left) - a_spot.x) / a_spot.scale;
		const auto y = (a_stage.top + a_v * (a_stage.bottom - a_stage.top) - a_spot.y) / a_spot.scale;
		for (const auto& target : a_targets) {
			if (x >= target.left && x < target.right && y >= target.top && y < target.bottom) {
				return { target.click, target.player };
			}
		}
		return {};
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

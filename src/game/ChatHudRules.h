#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ChatBadges.h"
#include "ChatChannels.h"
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
	inline constexpr double POWER_ARMOR_GAP = 190.0;    // in power armor: clear of the frame's dashboard
	inline constexpr double FADE = 2.0;                 // seconds a line takes to fade out at the end of its time
	inline constexpr double SLIDE = 0.25;               // and to slide in as it comes
	inline constexpr double SLIDE_DISTANCE = 18.0;
	inline constexpr std::size_t COMPACT_LINES = 1;         // compact: only the newest line
	inline constexpr std::uint32_t RED = 0xFF3B3B;      // the players list's red (PlayersHud)

	// Which corner of the screen the box sits in.
	enum class Corner : std::uint8_t
	{
		kBottomLeft,
		kTopLeft,
		kTopRight,
		kBottomRight,
	};

	// How the player wants the box (the ini's iChat... and bChat... keys, set in game with /chat).
	struct Look
	{
		std::uint8_t  size = 1;      // 0 small, 1 normal, 2 large: how wide the box is and how many lines it holds
		std::uint8_t  text = 1;      // 0 small, 1 normal, 2 large letters
		std::uint8_t  opacity = 55;  // the dark plate behind the talk, percent
		std::uint16_t seconds = 20;  // how long a line stays up when nobody is typing
		Corner        corner = Corner::kBottomLeft;
		bool          timestamps = false;
		bool          compact = false;  // idle: only the newest line, on a faint plate
		std::uint32_t accent = RED;     // the bar's and the names' color (the HUD's own with bChatHudColor)
		bool          details = true;   // a name shows the player's level, title, clan tag and marks
		bool          nameTint = true;  // and has a color of its own

		bool operator==(const Look&) const = default;
	};

	// What the player is doing, as far as the box minds.
	struct Scene
	{
		bool combat = false;      // fighting: an idle box dims
		bool powerArmor = false;  // in a frame: the box sits higher
		bool busy = false;        // talking to someone, in VATS, the screen faded: an idle box hides
		bool hidden = false;      // the player hid the talk (Shift + the chat key)
		std::size_t unread = 0;   // other players' lines that came since (Unread)
		ChatChannels::Channel tab = ChatChannels::Channel::kAll;  // the tab that is open: what shows while typing, and where a line goes
		std::vector<std::string> typingNow;  // the other players typing a line now (their names)
	};

	// "amy is typing...", under the talk.
	[[nodiscard]] inline std::string TypingNote(const std::vector<std::string>& a_names)
	{
		if (a_names.empty()) {
			return {};
		}
		if (a_names.size() == 1) {
			return ::Text::Format("chat.typing_one", { { "player", PlayersHudRules::Cut(a_names[0]) } });
		}
		if (a_names.size() == 2) {
			return ::Text::Format("chat.typing_two", { { "player", PlayersHudRules::Cut(a_names[0]) }, { "other", PlayersHudRules::Cut(a_names[1]) } });
		}
		return ::Text::Get("chat.typing_many");
	}

	// The tabs along the top of the open box, left to right.
	inline constexpr std::array<ChatChannels::Channel, 5> TABS{ ChatChannels::Channel::kAll, ChatChannels::Channel::kParty, ChatChannels::Channel::kClan, ChatChannels::Channel::kTrade,
		ChatChannels::Channel::kWhisper };

	// A channel's color: its lines' names (a whisper and the server's word are that color all through). 0: the box's own.
	[[nodiscard]] constexpr std::uint32_t ChannelColor(ChatChannels::Channel a_channel)
	{
		switch (a_channel) {
		case ChatChannels::Channel::kParty:
			return 0x6FB7FF;  // blue
		case ChatChannels::Channel::kClan:
			return 0x7BE07B;  // green
		case ChatChannels::Channel::kTrade:
			return 0xFFB347;  // orange
		case ChatChannels::Channel::kWhisper:
			return 0xFF8AE2;  // pink
		case ChatChannels::Channel::kAnnounce:
			return 0xFFD24A;  // gold
		case ChatChannels::Channel::kEvent:
			return 0xB8C4CC;  // pale grey-blue
		default:
			return 0;
		}
	}
	inline constexpr double WHISPER_FLASH = 3.0;  // seconds the box's edge flashes for a whisper

	// The box's measures for a look.
	struct Measures
	{
		double      width = WIDTH;
		double      textSize = TEXT_SIZE;
		double      rowHeight = ROW_HEIGHT;
		double      textWidth = TEXT_WIDTH;
		std::size_t idleLines = IDLE_LINES;
		std::size_t typingLines = TYPING_LINES;
		std::size_t maxRows = MAX_ROWS;
		double      showFor = SHOW_FOR;
	};

	[[nodiscard]] constexpr Measures Measure(const Look& a_look)
	{
		Measures m;
		m.width = a_look.size == 0 ? 320.0 : a_look.size == 1 ? WIDTH : 520.0;
		m.idleLines = a_look.size == 0 ? 4 : a_look.size == 1 ? IDLE_LINES : 8;
		m.typingLines = a_look.size == 0 ? 7 : a_look.size == 1 ? TYPING_LINES : 14;
		m.maxRows = a_look.size == 0 ? 8 : a_look.size == 1 ? MAX_ROWS : 16;
		m.textSize = a_look.text == 0 ? 13.0 : a_look.text == 1 ? TEXT_SIZE : 18.0;
		m.rowHeight = a_look.text == 0 ? 17.0 : a_look.text == 1 ? ROW_HEIGHT : 23.0;
		m.textWidth = m.width - ACCENT - PAD_X * 2.0;
		m.showFor = static_cast<double>(std::clamp<std::uint16_t>(a_look.seconds, 5, 120));
		return m;
	}

	// A color mixed toward white, for the box's quieter texts (the server's name, hints).
	[[nodiscard]] constexpr std::uint32_t Soften(std::uint32_t a_color)
	{
		const auto mix = [](std::uint32_t a_part) { return a_part + (0xFF - a_part) * 45 / 100; };
		return mix(a_color >> 16 & 0xFF) << 16 | mix(a_color >> 8 & 0xFF) << 8 | mix(a_color & 0xFF);
	}

	// One chat line as Online keeps it.
	struct Entry
	{
		std::string   who;     // "Server", "You" or a player's name
		std::string   text;
		bool          server = false;
		double        age = 0.0;  // seconds since it came
		std::uint32_t player = 0;  // who said it: 0 for the server
		bool          self = false;
		std::string   stamp;       // when it came, as the player's clock had it ("14:05"); shown with timestamps on
		bool          mention = false;  // it names us (ChatNotices::Mentions)
		bool          action = false;   // a "/me" line: text is what the player did, shown as "* amy waves"
		ChatChannels::Channel channel = ChatChannels::Channel::kAll;
		std::string   to;               // our own whisper: whom it was to
		ChatBadges::Badge badge;        // what is known of who said it (never the server)
		std::uint32_t key = 0;          // the line's number, for an admin's "delete this line" (0: none)
	};

	// The marks around a name, in the player's language.
	[[nodiscard]] inline ChatBadges::Words BadgeWords()
	{
		return { ::Text::Get("chat.mark_wanted"), ::Text::Get("chat.mark_party"), ::Text::Get("chat.mark_lfg"), ::Text::Get("chat.mark_level") };
	}

	// Whether a line shows under a tab: everything under All, a channel's own lines under its tab, and the server's
	// word under every one.
	[[nodiscard]] constexpr bool Under(ChatChannels::Channel a_tab, ChatChannels::Channel a_line)
	{
		return a_tab == ChatChannels::Channel::kAll || a_line == a_tab || a_line == ChatChannels::Channel::kAnnounce;
	}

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
	[[nodiscard]] inline std::size_t EstimateRows(std::string_view a_line, const Measures& a_measures = {})
	{
		const auto width = PlayersHudRules::EstimateWidth(a_line, a_measures.textSize);
		return static_cast<std::size_t>((std::max)(1.0, std::ceil(width / a_measures.textWidth)));
	}

	// One line of the talk as the box shows it: "name: text", the name colored (its first `name` UTF-16 units).
	struct Line
	{
		std::string   name;        // "amy:"
		std::string   text;
		bool          server = false;
		std::uint32_t trade = 0;   // another player's line: a click on the name asks them to trade (0: not one to click)
		std::string   stamp;       // "14:05", before the name (timestamps on)
		double        alpha = 1.0; // fading out at the end of its time, in tenths
		double        shift = 0.0; // sliding in from the left as it comes
		bool          mention = false;  // it names us: marked
		std::uint32_t color = 0;        // the name's color (a channel's); 0: the box's own
		bool          whole = false;    // the text is that color too (a whisper, the server's word)
		std::uint32_t key = 0;          // the line's number: a right click on its name opens the menu for this line

		// What comes before the name, and the whole line as the box shows it.
		[[nodiscard]] std::string Before() const { return stamp.empty() ? std::string{} : stamp + " "; }
		[[nodiscard]] std::string Whole() const { return Before() + name + " " + text; }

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
		kInvite,       // the name menu: invite that player to our party
		kMute,         // hide their chat until the game closes
		kBlockTrades,  // no more trade requests from them
		kClose,        // the menu goes
		kPartyAccept,  // a party invite over the talk
		kPartyDecline,
		kQuick,        // a ready line ("Thanks"): which one is the target's number
		kTab,          // a tab along the top: which one is the target's number
		kWhisper,      // the name menu: start a whisper to that player
		kReport,       // the name menu: tell the admins about that player
		kDelete,       // the name menu, an admin's: take that player's lines out of everyone's chat
		kDeleteLine,   // ... or only the line whose name was clicked
		kHelp,         // the help panel: which page is the target's number
	};

	// A trade request that waits for our answer, shown over the talk.
	struct Ask
	{
		std::string              text;     // "amy wants to trade"
		std::vector<std::string> buttons;  // Accept, Decline, Block: while the box is open (there is a cursor then)
		std::string              hint;     // else how to get to them: "Press Y to answer"
		std::vector<Click>       clicks;   // what each button does; none given: a trade request's (ASK_BUTTONS)
		std::uint32_t            player = 0;  // the name menu: whose name was clicked

		bool operator==(const Ask&) const = default;
	};
	inline constexpr std::array<Click, 3> ASK_BUTTONS{ Click::kAccept, Click::kDecline, Click::kBlock };
	inline constexpr std::size_t QUICK_LINES = 4;

	// The menu a right click on a player's name opens: over the talk, where a trade request shows.
	// a_admin: our player is a server admin, whose menu can also take the player's lines out of everyone's chat.
	// a_line: the line whose name was clicked has a number, so the admin's menu can take out that line alone too.
	[[nodiscard]] inline Ask MenuAsk(const std::string& a_name, std::uint32_t a_player, bool a_admin = false, bool a_line = false)
	{
		Ask ask;
		ask.text = PlayersHudRules::Cut(a_name);
		ask.buttons = { ::Text::Get("chat.menu_trade"), ::Text::Get("chat.menu_whisper"), ::Text::Get("chat.menu_invite"), ::Text::Get("chat.menu_mute"), ::Text::Get("chat.menu_block"),
			::Text::Get("chat.menu_close") };
		ask.clicks = { Click::kTrade, Click::kWhisper, Click::kInvite, Click::kMute, Click::kBlockTrades, Click::kClose };
		// Report, and an admin's Delete lines, go in before Close.
		const auto add = [&](const char* a_key, Click a_click) {
			ask.buttons.insert(ask.buttons.end() - 1, ::Text::Get(a_key));
			ask.clicks.insert(ask.clicks.end() - 1, a_click);
		};
		add("chat.menu_report", Click::kReport);
		if (a_admin && a_line) {
			add("chat.menu_delete_line", Click::kDeleteLine);
		}
		if (a_admin) {
			add("chat.menu_delete", Click::kDelete);
		}
		ask.player = a_player;
		return ask;
	}

	// The ready lines a right click on the box itself opens: one click says one.
	[[nodiscard]] inline std::string QuickLine(std::size_t a_index)
	{
		switch (a_index) {
		case 0:
			return ::Text::Get("chat.quick_1");
		case 1:
			return ::Text::Get("chat.quick_2");
		case 2:
			return ::Text::Get("chat.quick_3");
		case 3:
			return ::Text::Get("chat.quick_4");
		default:
			return {};
		}
	}

	[[nodiscard]] inline Ask QuickAsk()
	{
		Ask ask;
		ask.text = ::Text::Get("chat.quick_title");
		for (std::size_t i = 0; i < QUICK_LINES; ++i) {
			ask.buttons.push_back(QuickLine(i));
			ask.clicks.push_back(Click::kQuick);
		}
		ask.buttons.push_back(::Text::Get("chat.menu_close"));
		ask.clicks.push_back(Click::kClose);
		return ask;
	}

	// "/help": what the chat box can do, a page for each part of it. Open, the box has a button for each page; idle, it
	// says how to get to them.
	inline constexpr std::size_t HELP_PAGES = 5;
	[[nodiscard]] inline Ask HelpAsk(std::size_t a_page, bool a_typing, const std::string& a_chatKey)
	{
		constexpr std::array<const char*, HELP_PAGES> TEXTS{ "chat.help_typing", "chat.help_channels", "chat.help_players", "chat.help_look", "chat.help_server" };
		constexpr std::array<const char*, HELP_PAGES> TABS{ "chat.help_tab_typing", "chat.help_tab_channels", "chat.help_tab_players", "chat.help_tab_look", "chat.help_tab_server" };
		Ask ask;
		ask.text = ::Text::Get(TEXTS[a_page < HELP_PAGES ? a_page : 0]);
		if (a_typing) {
			for (const auto* tab : TABS) {
				ask.buttons.push_back(::Text::Get(tab));
				ask.clicks.push_back(Click::kHelp);
			}
			ask.buttons.push_back(::Text::Get("chat.menu_close"));
			ask.clicks.push_back(Click::kClose);
		} else {
			ask.hint = ::Text::Format("chat.help_hint", { { "key", a_chatKey } });
		}
		return ask;
	}

	// A party invite that waits for our answer: its buttons while the box is open, else how to get to them.
	[[nodiscard]] inline Ask InviteAsk(const std::string& a_inviter, bool a_typing, const std::string& a_chatKey)
	{
		Ask ask;
		ask.text = ::Text::Format("chat.party_ask", { { "player", PlayersHudRules::Cut(a_inviter) } });
		if (a_typing) {
			ask.buttons = { ::Text::Get("trade.accept"), ::Text::Get("trade.decline") };
			ask.clicks = { Click::kPartyAccept, Click::kPartyDecline };
		} else {
			ask.hint = ::Text::Format("chat.trade_ask_hint", { { "key", a_chatKey } });
		}
		return ask;
	}

	// What the box says.
	struct Panel
	{
		std::optional<Ask> ask;
		std::vector<Line>  lines;  // oldest first
		bool               typing = false;
		std::string        input;  // "Say: hello_" (typing only)
		std::string        hint;   // "Enter sends - Esc closes" (typing, nothing typed yet)
		Look               look;
		double             plate = 0.55;  // how dark the plate behind it all is
		double             alpha = 1.0;   // the whole box: dimmed in a fight
		bool               bare = false;  // compact and idle: no bar down the side
		std::string        badge;         // the talk is hidden and lines came: "New messages: 3 - Shift + Y to show"
		bool               powerArmor = false;
		std::vector<std::string> tabs;    // "All", "Party"... along the top (typing only)
		std::size_t        tab = 0;       // which of them is open
		bool               flash = false; // a whisper just came: the bar down the side flashes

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
	// a_look is how the player wants the box, a_scene what they are doing: an idle box hides while they talk to
	// someone, dims in a fight, and shows no talk once they hid it. a_over is what shows over the talk in a trade
	// request's place: a name's menu, the ready lines, a party invite.
	[[nodiscard]] inline std::optional<Panel> BuildTyping(const std::vector<Entry>& a_entries, const std::optional<Typing>& a_typed, bool a_cursor, const std::string& a_asking = {},
		const std::string& a_chatKey = {}, const Look& a_look = {}, const Scene& a_scene = {}, const std::optional<Ask>& a_over = {})
	{
		if (a_scene.busy && !a_typed) {
			return std::nullopt;
		}
		const auto measures = Measure(a_look);
		const bool idle = !a_typed && a_asking.empty() && !a_over;
		// Newest first, until the box is full.
		std::vector<Line> lines;
		std::size_t       rows = 0;
		const auto        most = a_typed ? measures.typingLines : a_scene.hidden ? 0 : a_look.compact && idle ? (std::min)(COMPACT_LINES, measures.idleLines) : measures.idleLines;
		// Scrolled back (Page Up, typing only): the newest lines are passed over, the oldest always left in sight.
		const auto skip = a_typed && !a_entries.empty() ? (std::min)(a_typed->scroll, a_entries.size() - 1) : std::size_t{ 0 };
		bool flash = false;
		for (auto entry = a_entries.rbegin() + static_cast<std::ptrdiff_t>(skip); entry != a_entries.rend() && lines.size() < most; ++entry) {
			if (!a_typed && entry->age >= measures.showFor) {
				break;  // older ones came before it
			}
			// The open box shows its tab's lines; an idle one shows whatever comes.
			if (a_typed && !Under(a_scene.tab, entry->channel)) {
				continue;
			}
			// The name with what is known of the player around it: "[P] [BOS] amy L12 (Veteran)". (A whisper's name
			// is in a sentence of its own, bare.)
			const auto named = a_look.details && !entry->server ? Clean(ChatBadges::Decorate(PlayersHudRules::Cut(entry->who), entry->badge, BadgeWords())) : PlayersHudRules::Cut(entry->who);
			Line       line{ named + ":", Clean(entry->text), entry->server, entry->server || entry->self ? 0 : entry->player };
			// Its color: an admin's gold, else its channel's, else the player's own, else the box's.
			line.color = !entry->server && entry->badge.admin ? ChatBadges::GOLD
						 : ChannelColor(entry->channel) != 0 ? ChannelColor(entry->channel)
						 : a_look.nameTint && !entry->server ? ChatBadges::NameColor(entry->who)
						 : 0;
			switch (entry->channel) {
			case ChatChannels::Channel::kParty:
				line.name = ::Text::Get("chat.label_party") + " " + line.name;
				break;
			case ChatChannels::Channel::kClan:
				line.name = ::Text::Get("chat.label_clan") + " " + line.name;
				break;
			case ChatChannels::Channel::kTrade:
				line.name = ::Text::Get("chat.label_trade") + " " + line.name;
				break;
			case ChatChannels::Channel::kWhisper:
				// "amy whispers: hello", or for our own "To amy: hello".
				line.name = entry->self ? ::Text::Format("chat.whisper_to", { { "player", PlayersHudRules::Cut(entry->to) } }) : ::Text::Format("chat.whisper_from", { { "player", PlayersHudRules::Cut(entry->who) } });
				line.whole = true;
				flash = flash || (!entry->self && entry->age < WHISPER_FLASH);
				break;
			case ChatChannels::Channel::kAnnounce:
				line.whole = true;
				break;
			default:
				break;
			}
			if (entry->action && !entry->server && entry->channel == ChatChannels::Channel::kAll) {
				line.name = "* " + named;  // "* amy waves": no colon
			} else if (entry->server && line.text.starts_with("* ") && line.text.size() > 2) {
				line.name = "*";  // the server's own action lines ("* amy waves."): not "Server: * amy waves."
				line.text.erase(0, 2);
			}
			if (a_look.timestamps) {
				line.stamp = Clean(entry->stamp).substr(0, 8);
			}
			line.mention = entry->mention && !entry->self && !entry->server;
			line.key = line.trade != 0 ? entry->key : 0;
			// A line fades out over the last of its time (never while the box is open) and slides in as it comes, both
			// in a few steps: the box is drawn again only when a step changes.
			if (!a_typed && entry->age > measures.showFor - FADE) {
				line.alpha = (std::max)(1.0, std::ceil((measures.showFor - entry->age) / FADE * 10.0)) / 10.0;
			}
			if (entry->age >= 0.0 && entry->age < SLIDE) {
				line.shift = std::ceil((1.0 - entry->age / SLIDE) * 4.0) / 4.0 * SLIDE_DISTANCE;
			}
			const auto takes = EstimateRows(line.Whole(), measures);
			if (!lines.empty() && rows + takes > measures.maxRows) {
				break;
			}
			rows += takes;
			lines.push_back(std::move(line));
		}
		// Hidden, with lines the player has not seen: the box says how many, and how to see them.
		std::string badge;
		if (a_scene.hidden && !a_typed && a_scene.unread > 0) {
			badge = ::Text::Format("chat.unread", { { "count", std::to_string(a_scene.unread) }, { "key", a_chatKey } });
		} else if (!a_scene.hidden && !a_scene.busy) {
			badge = Clean(TypingNote(a_scene.typingNow));  // in the same place under the talk: who is typing now
		}
		if (lines.empty() && !a_typed && a_asking.empty() && badge.empty() && !a_over) {
			return std::nullopt;
		}
		Panel panel;
		panel.badge = std::move(badge);
		panel.lines.assign(lines.rbegin(), lines.rend());
		panel.look = a_look;
		panel.powerArmor = a_scene.powerArmor;
		panel.flash = flash && a_cursor;  // on and off with the cursor's blink
		// Darker while typing or asked: the line being typed must read on any ground. Compact and idle, a faint plate.
		const auto plate = static_cast<double>((std::min<std::uint8_t>)(a_look.opacity, 100)) / 100.0;
		panel.bare = a_look.compact && idle;
		panel.plate = !idle ? (std::max)(plate, 0.78) : panel.bare ? (std::min)(plate, 0.25) : plate;
		panel.alpha = idle && a_scene.combat ? 0.5 : 1.0;
		if (a_over) {
			panel.ask = a_over;
		} else if (!a_asking.empty()) {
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
			panel.tabs = { ::Text::Get("chat.tab_all"), ::Text::Get("chat.tab_party"), ::Text::Get("chat.tab_clan"), ::Text::Get("chat.tab_trade"), ::Text::Get("chat.tab_whisper") };
			panel.tab = static_cast<std::size_t>(std::ranges::find(TABS, a_scene.tab) - TABS.begin()) % TABS.size();
			// The cursor: at the end it blinks; inside the line it is a bar that stays, so the text doesn't jump about.
			const auto after = Clean(a_typed->after);
			const auto say = [&] {
				switch (a_scene.tab) {
				case ChatChannels::Channel::kParty:
					return ::Text::Get("chat.say_party");
				case ChatChannels::Channel::kClan:
					return ::Text::Get("chat.say_clan");
				case ChatChannels::Channel::kTrade:
					return ::Text::Get("chat.say_trade");
				case ChatChannels::Channel::kWhisper:
					return ::Text::Get("chat.say_whisper");
				default:
					return ::Text::Get("chat.say");
				}
			}();
			panel.input = say + " " + Clean(a_typed->before) + (after.empty() ? (a_cursor ? "_" : "") : "|") + after;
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

	// How many lines came from other players while the talk was hidden, a_hiddenFor seconds ago.
	[[nodiscard]] inline std::size_t Unread(const std::vector<Entry>& a_entries, double a_hiddenFor)
	{
		return static_cast<std::size_t>(std::ranges::count_if(a_entries, [&](const Entry& a_entry) { return !a_entry.server && !a_entry.self && a_entry.age < a_hiddenFor; }));
	}

	// Whether the box is in the middle of a fade or a slide: it is looked at more often then.
	[[nodiscard]] inline bool Animating(const std::vector<Entry>& a_entries, bool a_typing, const Look& a_look = {})
	{
		const auto showFor = Measure(a_look).showFor;
		return std::ranges::any_of(a_entries, [&](const Entry& a_entry) { return a_entry.age < SLIDE + 0.1 || (!a_typing && a_entry.age > showFor - FADE && a_entry.age < showFor); });
	}

	// The same for a line with its cursor at the end and nothing more to say about it.
	[[nodiscard]] inline std::optional<Panel> Build(const std::vector<Entry>& a_entries, const std::optional<std::string>& a_typed, bool a_cursor, const std::string& a_asking = {},
		const std::string& a_chatKey = {})
	{
		return BuildTyping(a_entries, a_typed ? std::optional{ Typing{ *a_typed, {}, {}, 0 } } : std::nullopt, a_cursor, a_asking, a_chatKey);
	}

	// How tall a wrapped text is when the HUD can't say.
	[[nodiscard]] inline double EstimateHeight(std::string_view a_text, const Measures& a_measures = {})
	{
		std::size_t rows = 0;
		for (std::size_t at = 0; at <= a_text.size();) {
			const auto end = (std::min)(a_text.find('\n', at), a_text.size());
			rows += EstimateRows(a_text.substr(at, end - at), a_measures);
			at = end + 1;
		}
		return static_cast<double>(rows) * a_measures.rowHeight;
	}

	// The height a text field takes: what the HUD measured plus the gutter, or the estimate when it measured nothing.
	[[nodiscard]] inline double FieldHeight(std::optional<double> a_measured, std::string_view a_text, const Measures& a_measures = {})
	{
		if (a_text.empty()) {
			return 0.0;
		}
		const auto text = a_measured && *a_measured > 0.0 ? *a_measured : EstimateHeight(a_text, a_measures);
		return text + PlayersHudRules::GUTTER + 2.0;
	}

	inline constexpr double ASK_GAP = 4.0;         // between the request's text and its buttons
	inline constexpr double BUTTON_HEIGHT = 24.0;
	inline constexpr double BUTTON_GAP = 8.0;
	inline constexpr double BUTTON_ROW_GAP = 4.0;  // between two rows of buttons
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
		double              badgeTop = 0.0;  // "New messages: 3", under whatever else shows
		double              tabsTop = 0.0;   // the tabs, over everything (typing only)
		Corner              corner = Corner::kBottomLeft;
		bool                powerArmor = false;
	};

	// a_askHeight is the request's text, a_askRow its buttons or hint (both 0 with no request); a_lines the height of
	// each line of the talk.
	[[nodiscard]] inline Layout LayOut(const Panel& a_panel, double a_askHeight, double a_askRow, const std::vector<double>& a_lines, double a_inputHeight, double a_hintHeight,
		double a_badgeHeight = 0.0, double a_tabsHeight = 0.0)
	{
		Layout layout;
		layout.width = Measure(a_panel.look).width;
		layout.corner = a_panel.look.corner;
		layout.powerArmor = a_panel.powerArmor;
		const auto pad = a_panel.bare ? PAD_Y / 2.0 : PAD_Y;
		auto       at = pad;
		if (a_tabsHeight > 0.0) {
			layout.tabsTop = at;
			at += a_tabsHeight + RULE_GAP;
		}
		const bool below = !a_lines.empty() || a_panel.typing || !a_panel.badge.empty();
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
		layout.badgeTop = at;
		at += a_panel.badge.empty() ? 0.0 : a_badgeHeight;
		layout.height = at + pad;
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
		std::uint32_t line = 0;    // a name in the talk: its line's number
	};

	// A name in the talk: its first row, as wide as the name (a little more, to be easy to hit).
	[[nodiscard]] inline Target NameTarget(double a_lineTop, double a_nameWidth, std::uint32_t a_player, double a_rowHeight = ROW_HEIGHT, std::uint32_t a_line = 0)
	{
		const auto left = ACCENT + PAD_X;
		return { left - 4.0, a_lineTop, left + a_nameWidth + 4.0, a_lineTop + a_rowHeight + 3.0, Click::kTrade, a_player, a_line };
	}

	// The request's buttons, left to right: where each starts and how wide it is, from the width of its text. One
	// that would pass the box's right edge starts a new row. a_clicks is what each does (none given: a trade
	// request's); a ready line's target carries which line it is, any other a_player.
	[[nodiscard]] inline std::vector<Target> ButtonTargets(double a_top, const std::vector<double>& a_textWidths, const std::vector<Click>& a_clicks = {}, std::uint32_t a_player = 0,
		double a_boxWidth = WIDTH)
	{
		std::vector<Target> targets;
		const auto          start = ACCENT + PAD_X;
		const auto          most = a_clicks.empty() ? ASK_BUTTONS.size() : a_clicks.size();
		auto                at = start;
		auto                top = a_top;
		for (std::size_t i = 0; i < a_textWidths.size() && i < most; ++i) {
			const auto width = a_textWidths[i] + BUTTON_PAD * 2.0;
			if (at > start && at + width > a_boxWidth - PAD_X) {
				at = start;
				top += BUTTON_HEIGHT + BUTTON_ROW_GAP;
			}
			const auto click = a_clicks.empty() ? ASK_BUTTONS[i] : a_clicks[i];
			targets.push_back({ at, top, at + width, top + BUTTON_HEIGHT, click, click == Click::kQuick || click == Click::kTab || click == Click::kHelp ? static_cast<std::uint32_t>(i) : a_player });
			at += width + BUTTON_GAP;
		}
		return targets;
	}

	// How tall those buttons are together, rows and all.
	[[nodiscard]] inline double ButtonsHeight(const std::vector<double>& a_textWidths, const std::vector<Click>& a_clicks = {}, double a_boxWidth = WIDTH)
	{
		const auto targets = ButtonTargets(0.0, a_textWidths, a_clicks, 0, a_boxWidth);
		return targets.empty() ? 0.0 : targets.back().bottom;
	}

	// A click on the screen, as fractions of it (0,0 top left to 1,1 bottom right), against the box's targets as they
	// were drawn: the box at a_spot on a_stage, the part of the HUD's stage that is on the screen.
	struct Hit
	{
		Click         click = Click::kNone;
		std::uint32_t player = 0;
		std::uint32_t line = 0;  // a name in the talk: its line's number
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
				return { target.click, target.player, target.line };
			}
		}
		return {};
	}

	// Where on the screen a point is, as the box's own units from its top-left corner; none off the screen.
	[[nodiscard]] inline std::optional<std::pair<double, double>> InBox(PlayersHudRules::Stage a_stage, const PlayersHudRules::Spot& a_spot, double a_u, double a_v)
	{
		if (!(a_stage.right - a_stage.left >= 100.0) || !(a_stage.bottom - a_stage.top >= 100.0)) {
			a_stage = {};
		}
		if (!(a_spot.scale > 0.0) || !(a_u >= 0.0 && a_u <= 1.0 && a_v >= 0.0 && a_v <= 1.0)) {
			return std::nullopt;
		}
		return std::pair{ (a_stage.left + a_u * (a_stage.right - a_stage.left) - a_spot.x) / a_spot.scale, (a_stage.top + a_v * (a_stage.bottom - a_stage.top) - a_spot.y) / a_spot.scale };
	}

	// Whether a point on the screen is on the box (a_width by a_height in its own units): where a drag of it starts.
	[[nodiscard]] inline bool OnBox(PlayersHudRules::Stage a_stage, const PlayersHudRules::Spot& a_spot, double a_width, double a_height, double a_u, double a_v)
	{
		const auto at = InBox(a_stage, a_spot, a_u, a_v);
		return at && at->first >= 0.0 && at->first < a_width && at->second >= 0.0 && at->second < a_height;
	}

	// The corner a point on the screen is nearest: where a dragged box is let go.
	[[nodiscard]] constexpr Corner CornerAt(double a_u, double a_v)
	{
		return a_u < 0.5 ? (a_v < 0.5 ? Corner::kTopLeft : Corner::kBottomLeft) : (a_v < 0.5 ? Corner::kTopRight : Corner::kBottomRight);
	}

	// The box's top-left corner on the stage. In a bottom corner its bottom is a fixed gap over the screen's bottom,
	// so it grows upwards and stays clear of the health bar (higher in power armor, over the frame's dashboard); in a
	// top corner it hangs down, at the left from under the players list. On the right it ends a margin in from the
	// screen's right edge. A box too tall for its room is drawn smaller, down to half size. A stage that makes no
	// sense is taken as the whole 16:9 stage.
	[[nodiscard]] inline PlayersHudRules::Spot Place(PlayersHudRules::Stage a_stage, const Layout& a_layout)
	{
		if (!(a_stage.right - a_stage.left >= 100.0) || !(a_stage.bottom - a_stage.top >= 100.0)) {
			a_stage = {};
		}
		PlayersHudRules::Spot spot;
		const bool            top = a_layout.corner == Corner::kTopLeft || a_layout.corner == Corner::kTopRight;
		const bool            right = a_layout.corner == Corner::kTopRight || a_layout.corner == Corner::kBottomRight;
		const auto            bottomGap = a_layout.powerArmor ? POWER_ARMOR_GAP : BOTTOM_GAP;
		const auto            topGap = a_layout.corner == Corner::kTopRight ? PlayersHudRules::MARGIN_Y : TOP_GAP;
		const auto            roomX = a_stage.right - a_stage.left - MARGIN_X * 2.0;
		const auto            roomY = a_stage.bottom - a_stage.top - bottomGap - topGap;
		if (a_layout.width > 0.0 && a_layout.height > 0.0) {
			spot.scale = std::clamp((std::min)(roomX / a_layout.width, roomY / a_layout.height), 0.5, 1.0);
		}
		spot.x = right ? a_stage.right - MARGIN_X - a_layout.width * spot.scale : a_stage.left + MARGIN_X;
		spot.y = top ? a_stage.top + topGap : a_stage.bottom - bottomGap - a_layout.height * spot.scale;
		return spot;
	}
}

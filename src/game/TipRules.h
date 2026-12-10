#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

// Fallout 4 Online: tips for a new player on the server, kept free of the game so it can be tested (Tips.cpp does what
// this answers). A character made with the launcher's fast start (its starter pack picked) gets them; an older
// character never does. First a welcome box with the server's rules, then one short line at a time in the HUD's corner:
// some as things first happen (the first fight, low health, the first follower, another player close by, leaving
// Diamond City, the first level), the rest one after another while nothing else is going on. Each tip shows once per
// character. Never during a menu, a loading screen or while the player is down; in a fight only the fight's own tips.
// "/tips off" in chat stops them, "/tips" shows them all again.
namespace TipRules
{
	using Clock = std::chrono::steady_clock;
	using namespace std::chrono_literals;

	enum class Tip : std::uint8_t
	{
		kWelcome,     // the box: the server's rules
		kMarket,      // Diamond City's traders and doctor
		kStory,       // where your story goes next
		kChat,        // chat and the server's ! commands
		kLeaveTown,   // out of Diamond City: walking, the marked settlement
		kFight,       // the first fight: stimpaks, being helped up
		kHurt,        // low health: heal now, what dying costs
		kFollower,    // the first follower: one owner, never again if it dies
		kPlayerNear,  // another player close by: PvP, trading, the new player's shield
		kLevelUp,     // the first level: perks, and that dying resets them
		kWitnesses,   // karma: people only know what they saw
		kLast,        // that's the lot: /tips and /tips off
		kCount
	};
	inline constexpr std::size_t COUNT = static_cast<std::size_t>(Tip::kCount);

	// Shown one after another while nothing else happens, in this order, after the welcome.
	inline constexpr std::array<Tip, 5> QUEUE{ Tip::kMarket, Tip::kStory, Tip::kChat, Tip::kWitnesses, Tip::kLast };

	inline constexpr auto GAP = 75s;          // between two tips of the queue
	inline constexpr auto EVENT_GAP = 20s;    // between any two tips (one that something just set off needs less)
	inline constexpr auto FIRST_WAIT = 20s;   // after the welcome box, before the first line

	// The language key of a tip's line ("tips.market"). The welcome has its box's keys instead.
	[[nodiscard]] constexpr std::string_view Key(Tip a_tip)
	{
		switch (a_tip) {
		case Tip::kMarket:
			return "tips.market";
		case Tip::kStory:
			return "tips.story";
		case Tip::kChat:
			return "tips.chat";
		case Tip::kLeaveTown:
			return "tips.leave_town";
		case Tip::kFight:
			return "tips.fight";
		case Tip::kHurt:
			return "tips.hurt";
		case Tip::kFollower:
			return "tips.follower";
		case Tip::kPlayerNear:
			return "tips.player_near";
		case Tip::kLevelUp:
			return "tips.level_up";
		case Tip::kWitnesses:
			return "tips.witnesses";
		case Tip::kLast:
			return "tips.last";
		default:
			return "";
		}
	}

	// What the game says right now (Tips.cpp reads it every second or so).
	struct Facts
	{
		bool onServer = false;      // in a session on a dedicated server (the server's rules apply)
		bool settled = false;       // in the world, no loading screen, the UI may be written to
		bool menuOpen = false;      // the Pip-Boy, a message box, the looks menu...
		bool starting = false;      // the fast start is still setting the character up (looks, S.P.E.C.I.A.L., pack)
		bool down = false;          // our player is down (bleeding out)
		bool inCombat = false;
		bool hurt = false;          // health under a third
		bool atStart = true;        // in or by Diamond City
		bool hasFollower = false;
		bool playerNear = false;    // another player's stand-in close by
		bool leveledUp = false;     // a level above the one the tips began at
	};

	// One character's tips (its co-save record).
	struct Book
	{
		bool          active = false;  // a new character of ours: tips on
		bool          off = false;     // the player said /tips off
		std::uint16_t seen = 0;        // bit per Tip
		std::uint16_t startLevel = 0;  // the level the tips began at

		// Not saved: when the last tip showed (this run).
		Clock::time_point last{};
		Clock::time_point welcomed{};

		[[nodiscard]] bool Seen(Tip a_tip) const { return (seen >> static_cast<unsigned>(a_tip)) & 1u; }
		void               Mark(Tip a_tip) { seen = static_cast<std::uint16_t>(seen | (1u << static_cast<unsigned>(a_tip))); }
		[[nodiscard]] bool AllSeen() const { return seen == static_cast<std::uint16_t>((1u << COUNT) - 1u); }
	};

	// A new character: tips from the start.
	inline void Begin(Book& a_book, std::uint16_t a_level)
	{
		a_book = {};
		a_book.active = true;
		a_book.startLevel = a_level;
	}

	// "/tips": all of them again, from the welcome.
	inline void Replay(Book& a_book, std::uint16_t a_level)
	{
		Begin(a_book, a_level);
	}

	// "/tips off" (or the welcome box's "No more tips").
	inline void TurnOff(Book& a_book)
	{
		a_book.off = true;
	}

	// The tip to show now, if any. a_now: this frame.
	[[nodiscard]] inline std::optional<Tip> Next(const Book& a_book, const Facts& a_facts, Clock::time_point a_now)
	{
		if (!a_book.active || a_book.off || a_book.AllSeen() || !a_facts.onServer || !a_facts.settled || a_facts.menuOpen || a_facts.starting ||
			a_facts.down) {
			return std::nullopt;
		}
		if (!a_book.Seen(Tip::kWelcome)) {
			return a_facts.inCombat ? std::nullopt : std::optional{ Tip::kWelcome };  // a box in a fight would get the player killed
		}
		const bool never = a_book.last == Clock::time_point{};
		if (a_now - a_book.welcomed < FIRST_WAIT || (!never && a_now - a_book.last < EVENT_GAP)) {
			return std::nullopt;
		}
		// What just happened first: the player is looking at it now.
		if (a_facts.hurt && !a_book.Seen(Tip::kHurt)) {
			return Tip::kHurt;
		}
		if (a_facts.inCombat) {
			return a_book.Seen(Tip::kFight) ? std::nullopt : std::optional{ Tip::kFight };
		}
		const std::pair<bool, Tip> events[] = {
			{ a_facts.playerNear, Tip::kPlayerNear },
			{ a_facts.hasFollower, Tip::kFollower },
			{ !a_facts.atStart, Tip::kLeaveTown },
			{ a_facts.leveledUp, Tip::kLevelUp },
		};
		for (const auto& [happening, tip] : events) {
			if (happening && !a_book.Seen(tip)) {
				return tip;
			}
		}
		// Then the queue, unhurried.
		if (!never && a_now - a_book.last < GAP) {
			return std::nullopt;
		}
		for (const auto tip : QUEUE) {
			if (a_book.Seen(tip)) {
				continue;
			}
			if (tip == Tip::kMarket && !a_facts.atStart) {
				continue;  // "right here" is not true any more; it stays for a visit later
			}
			return tip;
		}
		return std::nullopt;
	}

	// A tip was shown.
	inline void Shown(Book& a_book, Tip a_tip, Clock::time_point a_now)
	{
		a_book.Mark(a_tip);
		if (a_tip == Tip::kWelcome) {
			a_book.welcomed = a_now;
		} else {
			a_book.last = a_now;
		}
	}

	// The co-save record: version byte 1, flags (1 active, 2 off), seen (2 bytes), start level (2 bytes). Empty for a
	// character with no tips (older ones).
	inline constexpr std::uint8_t RECORD_VERSION = 1;

	[[nodiscard]] inline std::vector<std::uint8_t> Encode(const Book& a_book)
	{
		if (!a_book.active) {
			return {};
		}
		return { RECORD_VERSION, static_cast<std::uint8_t>((a_book.active ? 1 : 0) | (a_book.off ? 2 : 0)), static_cast<std::uint8_t>(a_book.seen & 0xFF),
			static_cast<std::uint8_t>(a_book.seen >> 8), static_cast<std::uint8_t>(a_book.startLevel & 0xFF), static_cast<std::uint8_t>(a_book.startLevel >> 8) };
	}

	[[nodiscard]] inline Book Decode(const std::vector<std::uint8_t>& a_bytes)
	{
		Book book;
		if (a_bytes.size() < 6 || a_bytes[0] != RECORD_VERSION) {
			return book;
		}
		book.active = (a_bytes[1] & 1) != 0;
		book.off = (a_bytes[1] & 2) != 0;
		book.seen = static_cast<std::uint16_t>(a_bytes[2] | (a_bytes[3] << 8));
		book.seen = static_cast<std::uint16_t>(book.seen & ((1u << COUNT) - 1u));
		book.startLevel = static_cast<std::uint16_t>(a_bytes[4] | (a_bytes[5] << 8));
		return book;
	}
}

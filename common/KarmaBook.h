#pragma once

// Fallout 4 Online: karma that people only know about if they saw it or were told, and followers who lose patience.
//
// mic's rules (2026-12-10):
// - Nobody knows what they didn't see. Kill a hundred storekeepers with nobody watching and nobody knows.
// - One witness doesn't make the whole world know, and animals never tell anyone. Word moves from person to person.
// - Followers only know what they saw. If you run while they're down, or a good-natured follower watches you do evil,
//   they lose patience and can leave. A follower who leaves is free for anyone else to recruit, goes back to where
//   they met you, and tells people there what they saw.
//
// How it works. The game (src/game/Karma.cpp) reports a deed of its own player (an attack on, or the murder of, someone
// who wasn't hostile) with the people who saw it: alive, able to talk (their race has dialogue, so no animals or
// creatures), close and in line of sight. The deed happened in a "community": the top place under the Commonwealth
// where it happened (Diamond City, Goodneighbor, Sanctuary Hills...).
// - The witnesses don't tell everyone at once. After a while (sooner the more of them there are) their community hears.
//   One witness makes only a rumour ("whispers"). Two or more make it "known". If every witness is dead by then, nobody
//   tells anyone.
// - A follower at the player's side who saw it remembers it. A good-natured one loses loyalty for it.
// - Communities don't share news on their own. News only travels when someone carries it: a follower who quits tells
//   the place where they were recruited what they saw (as known, they were there).
// - Old news fades: after 3 days a story counts half, after 7 it's forgotten.
// - A player's standing in a community (Tier) comes from what it has heard. The game shows it on the way in and makes
//   prices and speech checks worse there (Charisma).
//
// Followers: loyalty 0..100 per player and follower, 50 to start. The game's own affinity changes (likes and dislikes,
// which the game only fires for what the companion sees) feed it. Running away while they are down costs 30. Staying with
// them until they get up earns 5. A good-natured follower who sees an attack loses 10, a murder 25. At 0 they quit: free
// for anyone, and they won't follow that player again for 3 days. A good-natured follower also won't join a player who
// is distrusted or hated where they are.
//
// Pure logic: no network, no clock of its own (unix seconds are passed in), so tests drive it (tests/KarmaTests.cpp).

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Karma
{
	using Unix = std::int64_t;  // seconds

	enum class Act : std::uint8_t
	{
		kAssault = 1,  // attacked someone who wasn't hostile
		kMurder = 2,   // killed someone who wasn't hostile
		kAbandon = 3,  // left a downed follower to die (only a follower tells this one)
	};

	[[nodiscard]] constexpr int Severity(Act a_act)
	{
		switch (a_act) {
		case Act::kMurder:
			return 3;
		case Act::kAssault:
		case Act::kAbandon:
		default:
			return 1;
		}
	}

	[[nodiscard]] constexpr std::string_view ActWord(Act a_act)
	{
		switch (a_act) {
		case Act::kMurder:
			return "murder";
		case Act::kAbandon:
			return "abandoning a friend";
		case Act::kAssault:
		default:
			return "attacking someone";
		}
	}

	[[nodiscard]] inline std::optional<Act> ParseAct(std::string_view a_word)
	{
		if (a_word == "a" || a_word == "assault") {
			return Act::kAssault;
		}
		if (a_word == "m" || a_word == "murder") {
			return Act::kMurder;
		}
		return std::nullopt;  // kAbandon is the server's own finding, never a game's report
	}

	enum class Level : std::uint8_t
	{
		kWhispers = 1,  // one person's word
		kKnown = 2,     // several witnesses, or a follower who was there
	};

	enum class Tier : std::uint8_t
	{
		kNeutral = 0,
		kWary = 1,
		kDistrusted = 2,
		kHated = 3,
	};

	[[nodiscard]] constexpr std::string_view TierWord(Tier a_tier)
	{
		switch (a_tier) {
		case Tier::kWary:
			return "wary";
		case Tier::kDistrusted:
			return "distrusted";
		case Tier::kHated:
			return "hated";
		case Tier::kNeutral:
		default:
			return "neutral";
		}
	}

	// ---- tuning ----
	inline constexpr Unix MINUTE = 60;
	inline constexpr Unix DAY = 24 * 60 * MINUTE;
	// How long witnesses take to spread the word in their community.
	[[nodiscard]] constexpr Unix SpreadDelay(std::size_t a_witnesses) { return a_witnesses >= 3 ? 5 * MINUTE : a_witnesses == 2 ? 15 * MINUTE : 30 * MINUTE; }
	inline constexpr Unix          FADE_HALF = 3 * DAY;   // older than this: counts half
	inline constexpr Unix          FORGET = 7 * DAY;      // older than this: forgotten
	inline constexpr Unix          SPURNED_FOR = 3 * DAY; // a follower who quit won't follow that player again for this long
	inline constexpr int           LOYALTY_START = 50;
	inline constexpr int           LOYALTY_MAX = 100;
	inline constexpr int           ABANDON_COST = 30;
	inline constexpr int           STOOD_BY_GAIN = 5;
	inline constexpr int           SAW_ASSAULT_COST = 10;  // good-natured followers only
	inline constexpr int           SAW_MURDER_COST = 25;   // good-natured followers only
	inline constexpr std::size_t   MAX_WITNESSES = 16;
	inline constexpr std::size_t   MAX_PENDING = 1000;     // deeds waiting to be told, server-wide
	inline constexpr std::size_t   MAX_PENDING_PER_PLAYER = 40;  // of one player's: a game can't crowd out the others' (its oldest goes)
	inline constexpr std::size_t   MAX_NAMES = 500;        // places with a name
	inline constexpr std::size_t   MAX_HOMES = 200;
	inline constexpr std::size_t   MAX_DEAD = 20000;
	inline constexpr std::size_t   MAX_PAIRS = 5000;       // player-follower pairs kept (loyalty, grudges, memories)
	// Loyalty a follower can gain from the game's affinity reports in AFFINITY_WINDOW (losses aren't limited: a game
	// lying about them only hurts its own player).
	inline constexpr int           AFFINITY_GAIN_CAP = 10;
	inline constexpr Unix          AFFINITY_WINDOW = 10 * 60;
	inline constexpr std::size_t   MAX_HEARD_PER_PLAYER = 300;
	inline constexpr std::size_t   MAX_MEMORIES = 50;      // per player and follower
	inline constexpr std::size_t   MAX_NAME = 40;
	// A follower down while their player is farther than this (game units, about 43 m), or in another cell, for
	// ABANDON_AFTER seconds was left behind (unless their player is down too). One who gets up with their player within
	// STOOD_BY_RANGE was stood by.
	inline constexpr float         ABANDON_RANGE = 3000.0f;
	inline constexpr int           ABANDON_AFTER = 10;
	inline constexpr float         STOOD_BY_RANGE = 1500.0f;
	// What starts a server line meant for the game alone (src/game/Karma.cpp reads it and never shows it). Printable: the
	// wire drops control characters.
	inline constexpr std::string_view MARK = "~kr~ ";

	// The base game's followers who won't stand for murder or for attacks on innocents (their references in
	// Fallout4.esm). Everyone else (Cait, Strong, X6-88, Dogmeat, the add-ons' companions) only goes by the game's
	// own likes and dislikes.
	struct Companion
	{
		std::uint32_t    refId;
		std::string_view name;
		bool             goodNatured;
	};
	inline constexpr Companion COMPANIONS[] = {
		{ 0x0001A4D7, "Preston Garvey", true },
		{ 0x00002F1F, "Piper", true },
		{ 0x00002F25, "Nick Valentine", true },
		{ 0x0001CA7D, "Codsworth", true },
		{ 0x00102249, "Curie", true },
		{ 0x00022615, "Hancock", true },
		{ 0x00045AC9, "Deacon", true },
		{ 0x0005DE4D, "Paladin Danse", true },
		{ 0x0002A8A7, "MacCready", true },
		{ 0x00079305, "Cait", false },
		{ 0x0003F2BB, "Strong", false },
		{ 0x0002E210, "X6-88", false },
		{ 0x0001D162, "Dogmeat", false },
	};

	[[nodiscard]] inline const Companion* FindCompanion(std::uint32_t a_refId)
	{
		for (const auto& companion : COMPANIONS) {
			if (companion.refId == a_refId) {
				return &companion;
			}
		}
		return nullptr;
	}

	[[nodiscard]] inline bool GoodNatured(std::uint32_t a_refId)
	{
		const auto companion = FindCompanion(a_refId);
		return companion && companion->goodNatured;
	}

	// Dogmeat can't tell anybody anything.
	[[nodiscard]] inline bool CanTalk(std::uint32_t a_refId) { return a_refId != 0x0001D162; }

	// A follower's name for the player's messages.
	[[nodiscard]] inline std::string CompanionName(std::uint32_t a_refId)
	{
		const auto companion = FindCompanion(a_refId);
		return companion ? std::string{ companion->name } : std::string{ "Your follower" };
	}

	// What happened to a follower's loyalty, for the server to act on.
	struct Quit
	{
		std::uint64_t identity = 0;
		std::uint32_t companion = 0;
		std::uint32_t home = 0;  // where they go back to and talk (0: nowhere known)

		bool operator==(const Quit&) const = default;
	};

	// Why a follower won't join.
	enum class Refusal : std::uint8_t
	{
		kNone,
		kSpurned,  // they quit on this player not long ago
		kHeard,    // good-natured, and the place they're in distrusts or hates this player
	};

	class Book
	{
	public:
		// ---- places ----
		void NameCommunity(std::uint32_t a_community, std::string_view a_name)
		{
			if (a_community == 0) {
				return;
			}
			std::string clean;
			for (const unsigned char c : a_name) {
				if (clean.size() >= MAX_NAME) {
					break;
				}
				if (c >= 0x20 && c != 0x7F && c != '<' && c != '>' && c != '\t') {
					clean.push_back(static_cast<char>(c));
				}
			}
			// Only an unnamed place: a game can't rename one another game named.
			if (!clean.empty() && names.size() < MAX_NAMES && !names.contains(a_community)) {
				names[a_community] = std::move(clean);
				dirty = true;
			}
		}

		[[nodiscard]] bool Named(std::uint32_t a_community) const { return names.contains(a_community); }

		[[nodiscard]] std::string CommunityName(std::uint32_t a_community) const
		{
			const auto it = names.find(a_community);
			return it != names.end() ? it->second : std::string{ "this place" };
		}

		// ---- deeds ----
		// a_identity's player did a_act to a_victim in a_community, seen by a_witnesses (people who can talk; the victim
		// counts if they lived). a_companions: their own followers who saw it. Returns the followers who quit over it.
		std::vector<Quit> Deed(std::uint64_t a_identity, Act a_act, std::uint32_t a_victim, std::uint32_t a_community, std::vector<std::uint32_t> a_witnesses,
			const std::vector<std::uint32_t>& a_companions, Unix a_now)
		{
			std::vector<Quit> quits;
			if (a_identity == 0) {
				return quits;
			}
			for (const auto companion : a_companions) {
				Remember(a_identity, companion, a_act, a_now);
				if (GoodNatured(companion)) {
					Change(a_identity, companion, a_act == Act::kMurder ? -SAW_MURDER_COST : -SAW_ASSAULT_COST, quits);
				}
			}
			std::erase_if(a_witnesses, [&](std::uint32_t a_ref) {
				return a_ref == 0 || std::ranges::find(a_companions, a_ref) != a_companions.end() || (a_act == Act::kMurder && a_ref == a_victim) || dead.contains(a_ref);
			});
			std::ranges::sort(a_witnesses);
			a_witnesses.erase(std::ranges::unique(a_witnesses).begin(), a_witnesses.end());
			if (a_witnesses.size() > MAX_WITNESSES) {
				a_witnesses.resize(MAX_WITNESSES);
			}
			if (a_witnesses.empty() || a_community == 0) {
				return quits;  // nobody saw it (or nobody to tell): nobody will know
			}
			// One player's untold deeds are capped on their own (their oldest goes), so no game fills the book for others.
			const auto mine = std::ranges::count_if(pending, [&](const Pending& a_deed) { return a_deed.identity == a_identity; });
			if (static_cast<std::size_t>(mine) >= MAX_PENDING_PER_PLAYER) {
				pending.erase(std::ranges::find_if(pending, [&](const Pending& a_deed) { return a_deed.identity == a_identity; }));
			} else if (pending.size() >= MAX_PENDING) {
				return quits;
			}
			pending.push_back({ a_identity, a_act, a_community, a_now, std::move(a_witnesses) });
			dirty = true;
			return quits;
		}

		// Someone died: they tell nobody anything any more.
		void Died(std::uint32_t a_refId)
		{
			if (a_refId == 0) {
				return;
			}
			if (dead.insert(a_refId).second && dead.size() > MAX_DEAD) {
				dead.erase(dead.begin());
			}
			for (auto& deed : pending) {
				std::erase(deed.witnesses, a_refId);
			}
			dirty = true;
		}

		// The daily reset brought the dead back. They come back knowing nothing (what they knew died with them).
		void Reset()
		{
			dead.clear();
			dirty = true;
		}

		// Once in a while: the stories whose time has come reach their community. Returns how many did.
		std::size_t Tick(Unix a_now)
		{
			std::size_t told = 0;
			for (auto it = pending.begin(); it != pending.end();) {
				if (it->witnesses.empty()) {
					it = pending.erase(it);  // every witness died before they talked
					dirty = true;
					continue;
				}
				if (a_now - it->at < SpreadDelay(it->witnesses.size())) {
					++it;
					continue;
				}
				Hear(it->identity, it->community, it->act, it->witnesses.size() >= 2 ? Level::kKnown : Level::kWhispers, a_now);
				++told;
				it = pending.erase(it);
			}
			if (a_now - lastForget >= MINUTE * 10) {
				lastForget = a_now;
				for (auto& [identity, list] : heard) {
					if (std::erase_if(list, [&](const Heard& a_heard) { return a_now - a_heard.at >= FORGET; }) != 0) {
						dirty = true;
					}
				}
				std::erase_if(heard, [](const auto& a_entry) { return a_entry.second.empty(); });
				if (std::erase_if(spurned, [&](const auto& a_entry) { return a_now >= a_entry.second; }) != 0) {
					dirty = true;
				}
				std::erase_if(gains, [&](const auto& a_entry) { return a_now - a_entry.second.since >= AFFINITY_WINDOW; });
				// Loyalty back at the start is the same as none kept.
				std::erase_if(loyalty, [](const auto& a_entry) { return a_entry.second == LOYALTY_START; });
			}
			return told;
		}

		// ---- standing ----
		[[nodiscard]] int Score(std::uint64_t a_identity, std::uint32_t a_community, Unix a_now) const
		{
			const auto it = heard.find(a_identity);
			if (it == heard.end()) {
				return 0;
			}
			int score = 0;
			for (const auto& item : it->second) {
				if (item.community != a_community || a_now - item.at >= FORGET) {
					continue;
				}
				int points = Severity(item.act) * (item.level == Level::kKnown ? 2 : 1);
				if (a_now - item.at >= FADE_HALF) {
					points = (points + 1) / 2;
				}
				score += points;
			}
			return score;
		}

		[[nodiscard]] Tier Standing(std::uint64_t a_identity, std::uint32_t a_community, Unix a_now) const
		{
			const auto score = Score(a_identity, a_community, a_now);
			return score >= 10 ? Tier::kHated : score >= 5 ? Tier::kDistrusted : score >= 2 ? Tier::kWary : Tier::kNeutral;
		}

		// Every community where a player is not neutral, worst first.
		[[nodiscard]] std::vector<std::pair<std::uint32_t, Tier>> Standings(std::uint64_t a_identity, Unix a_now) const
		{
			std::set<std::uint32_t> places;
			if (const auto it = heard.find(a_identity); it != heard.end()) {
				for (const auto& item : it->second) {
					places.insert(item.community);
				}
			}
			std::vector<std::pair<std::uint32_t, Tier>> out;
			for (const auto place : places) {
				if (const auto tier = Standing(a_identity, place, a_now); tier != Tier::kNeutral) {
					out.emplace_back(place, tier);
				}
			}
			std::ranges::stable_sort(out, [](const auto& a_l, const auto& a_r) { return a_l.second > a_r.second; });
			return out;
		}

		// ---- followers ----
		[[nodiscard]] int Loyalty(std::uint64_t a_identity, std::uint32_t a_companion) const
		{
			const auto it = loyalty.find({ a_identity, a_companion });
			return it != loyalty.end() ? it->second : LOYALTY_START;
		}

		// The game's own affinity for the follower moved by a_delta (likes and dislikes: only for what they saw).
		std::vector<Quit> Affinity(std::uint64_t a_identity, std::uint32_t a_companion, int a_delta, Unix a_now)
		{
			std::vector<Quit> quits;
			int               change = std::clamp(a_delta / 5, -10, 10);
			if (change > 0) {
				auto& gain = gains[{ a_identity, a_companion }];
				if (a_now - gain.since >= AFFINITY_WINDOW) {
					gain = { a_now, 0 };
				}
				change = (std::min)(change, AFFINITY_GAIN_CAP - gain.gained);
				gain.gained += (std::max)(change, 0);
			}
			Change(a_identity, a_companion, change, quits);
			return quits;
		}

		// The follower was down and their player ran (or hid far away) instead of helping.
		std::vector<Quit> Abandoned(std::uint64_t a_identity, std::uint32_t a_companion, Unix a_now)
		{
			std::vector<Quit> quits;
			Remember(a_identity, a_companion, Act::kAbandon, a_now);
			Change(a_identity, a_companion, -ABANDON_COST, quits);
			return quits;
		}

		// The follower was down and their player stayed with them until they got up.
		void StoodBy(std::uint64_t a_identity, std::uint32_t a_companion)
		{
			std::vector<Quit> none;
			Change(a_identity, a_companion, STOOD_BY_GAIN, none);
		}

		// Where a follower was recruited (the first time we hear of it): where they go back to and talk if they quit.
		void Recruited(std::uint32_t a_companion, std::uint32_t a_community)
		{
			if (a_companion != 0 && a_community != 0 && !homes.contains(a_companion) && homes.size() < MAX_HOMES) {
				homes[a_companion] = a_community;
				dirty = true;
			}
		}

		[[nodiscard]] std::uint32_t HomeOf(std::uint32_t a_companion) const
		{
			const auto it = homes.find(a_companion);
			return it != homes.end() ? it->second : 0;
		}

		// Whether a_companion will join a_identity's player, who is in a_community now.
		[[nodiscard]] Refusal CanRecruit(std::uint64_t a_identity, std::uint32_t a_companion, std::uint32_t a_community, Unix a_now) const
		{
			if (a_identity == 0) {
				return Refusal::kNone;
			}
			if (const auto it = spurned.find({ a_identity, a_companion }); it != spurned.end() && a_now < it->second) {
				return Refusal::kSpurned;
			}
			// Where the player says they are, and where the follower comes from (a game can't dodge it by naming a clean place).
			if (GoodNatured(a_companion) && ((a_community != 0 && Standing(a_identity, a_community, a_now) >= Tier::kDistrusted) ||
												(HomeOf(a_companion) != 0 && Standing(a_identity, HomeOf(a_companion), a_now) >= Tier::kDistrusted))) {
				return Refusal::kHeard;
			}
			return Refusal::kNone;
		}

		// The server let a follower go for quitting: they won't follow that player for a while, start over at 50 when they
		// do, and tell their home what they saw (as known: they were there). Returns the acts they told.
		std::vector<Act> Left(const Quit& a_quit, Unix a_now)
		{
			spurned[{ a_quit.identity, a_quit.companion }] = a_now + SPURNED_FOR;
			loyalty.erase({ a_quit.identity, a_quit.companion });
			std::vector<Act> told;
			const auto       key = std::pair{ a_quit.identity, a_quit.companion };
			if (const auto it = memories.find(key); it != memories.end()) {
				if (a_quit.home != 0 && CanTalk(a_quit.companion)) {
					for (const auto& memory : it->second) {
						Hear(a_quit.identity, a_quit.home, memory.act, Level::kKnown, a_now);
						told.push_back(memory.act);
					}
				}
				memories.erase(it);
			}
			dirty = true;
			return told;
		}

		// The player died: on this server they start over as somebody new (all but their level), so nobody knows them any
		// more: what towns heard, stories still to be told, followers' loyalty and grudges, all of it.
		void Forget(std::uint64_t a_identity)
		{
			if (a_identity == 0) {
				return;
			}
			heard.erase(a_identity);
			std::erase_if(pending, [&](const Pending& a_deed) { return a_deed.identity == a_identity; });
			std::erase_if(loyalty, [&](const auto& a_entry) { return a_entry.first.first == a_identity; });
			std::erase_if(memories, [&](const auto& a_entry) { return a_entry.first.first == a_identity; });
			std::erase_if(spurned, [&](const auto& a_entry) { return a_entry.first.first == a_identity; });
			std::erase_if(gains, [&](const auto& a_entry) { return a_entry.first.first == a_identity; });
			dirty = true;
		}

		// ---- the karma file ----
		[[nodiscard]] bool TakeDirty() { return std::exchange(dirty, false); }

		[[nodiscard]] std::string Save() const
		{
			std::string out = "# Fallout 4 Online karma: n community name | h identity community act level time | d identity act community time witnesses... |\n"
			                  "# l identity follower loyalty | m identity follower act time | s identity follower until | c follower home | x dead\n";
			for (const auto& [community, name] : names) {
				out += std::format("n {:X} {}\n", community, name);
			}
			for (const auto& [identity, list] : heard) {
				for (const auto& item : list) {
					out += std::format("h {:X} {:X} {} {} {}\n", identity, item.community, static_cast<int>(item.act), static_cast<int>(item.level), item.at);
				}
			}
			for (const auto& deed : pending) {
				out += std::format("d {:X} {} {:X} {}", deed.identity, static_cast<int>(deed.act), deed.community, deed.at);
				for (const auto witness : deed.witnesses) {
					out += std::format(" {:X}", witness);
				}
				out += '\n';
			}
			for (const auto& [key, value] : loyalty) {
				out += std::format("l {:X} {:X} {}\n", key.first, key.second, value);
			}
			for (const auto& [key, list] : memories) {
				for (const auto& memory : list) {
					out += std::format("m {:X} {:X} {} {}\n", key.first, key.second, static_cast<int>(memory.act), memory.at);
				}
			}
			for (const auto& [key, until] : spurned) {
				out += std::format("s {:X} {:X} {}\n", key.first, key.second, until);
			}
			for (const auto& [companion, home] : homes) {
				out += std::format("c {:X} {:X}\n", companion, home);
			}
			for (const auto ref : dead) {
				out += std::format("x {:X}\n", ref);
			}
			return out;
		}

		// Reads what Save wrote (lines it can't read are skipped). Replaces what the book held.
		void Load(std::string_view a_text)
		{
			*this = Book{};
			std::istringstream in{ std::string{ a_text } };
			for (std::string line; std::getline(in, line);) {
				if (!line.empty() && line.back() == '\r') {
					line.pop_back();
				}
				if (line.size() < 3 || line[1] != ' ') {
					continue;
				}
				const char         kind = line[0];
				std::istringstream fields{ line.substr(2) };
				if (kind == 'n') {
					std::string hex;
					fields >> hex;
					std::string name;
					std::getline(fields, name);
					if (const auto community = Hex(hex)) {
						NameCommunity(static_cast<std::uint32_t>(*community), name.empty() ? name : name.substr(1));
					}
					continue;
				}
				std::vector<std::string> words;
				for (std::string word; fields >> word;) {
					words.push_back(word);
				}
				const auto hex = [&](std::size_t a_i) { return a_i < words.size() ? Hex(words[a_i]) : std::nullopt; };
				const auto dec = [&](std::size_t a_i) { return a_i < words.size() ? Dec(words[a_i]) : std::nullopt; };
				const auto actAt = [&](std::size_t a_i) -> std::optional<Act> {
					const auto n = dec(a_i);
					return n && *n >= 1 && *n <= 3 ? std::optional{ static_cast<Act>(*n) } : std::nullopt;
				};
				switch (kind) {
				case 'h':
					if (const auto id = hex(0), place = hex(1); id && place && actAt(2) && dec(3) && dec(4) && (*dec(3) == 1 || *dec(3) == 2)) {
						if (auto& list = heard[*id]; list.size() < MAX_HEARD_PER_PLAYER) {
							list.push_back({ static_cast<std::uint32_t>(*place), *actAt(2), static_cast<Level>(*dec(3)), *dec(4) });
						}
					}
					break;
				case 'd':
					if (const auto id = hex(0), place = hex(2); id && actAt(1) && place && dec(3) && pending.size() < MAX_PENDING) {
						Pending deed{ *id, *actAt(1), static_cast<std::uint32_t>(*place), *dec(3), {} };
						for (std::size_t i = 4; i < words.size() && deed.witnesses.size() < MAX_WITNESSES; ++i) {
							if (const auto witness = hex(i); witness && *witness != 0) {
								deed.witnesses.push_back(static_cast<std::uint32_t>(*witness));
							}
						}
						pending.push_back(std::move(deed));
					}
					break;
				case 'l':
					if (const auto id = hex(0), companion = hex(1); id && companion && dec(2)) {
						const auto value = dec(2);
						loyalty[{ *id, static_cast<std::uint32_t>(*companion) }] = static_cast<int>(std::clamp<std::int64_t>(*value, 0, LOYALTY_MAX));
					}
					break;
				case 'm':
					if (const auto id = hex(0), companion = hex(1); id && companion && actAt(2) && dec(3)) {
						memories[{ *id, static_cast<std::uint32_t>(*companion) }].push_back({ *actAt(2), *dec(3) });
					}
					break;
				case 's':
					if (const auto id = hex(0), companion = hex(1); id && companion && dec(2)) {
						const auto until = dec(2);
						spurned[{ *id, static_cast<std::uint32_t>(*companion) }] = *until;
					}
					break;
				case 'c':
					if (const auto companion = hex(0), home = hex(1); companion && home && homes.size() < MAX_HOMES) {
						homes[static_cast<std::uint32_t>(*companion)] = static_cast<std::uint32_t>(*home);
					}
					break;
				case 'x':
					if (const auto ref = hex(0); ref && dead.size() < MAX_DEAD) {
						dead.insert(static_cast<std::uint32_t>(*ref));
					}
					break;
				default:
					break;
				}
			}
			dirty = false;
		}

		[[nodiscard]] std::size_t PendingCount() const { return pending.size(); }

	private:
		struct Heard
		{
			std::uint32_t community = 0;
			Act           act = Act::kAssault;
			Level         level = Level::kWhispers;
			Unix          at = 0;
		};
		struct Pending
		{
			std::uint64_t              identity = 0;
			Act                        act = Act::kAssault;
			std::uint32_t              community = 0;
			Unix                       at = 0;
			std::vector<std::uint32_t> witnesses;
		};
		struct Memory
		{
			Act  act = Act::kAssault;
			Unix at = 0;
		};
		using Key = std::pair<std::uint64_t, std::uint32_t>;  // player identity, follower

		static std::optional<std::uint64_t> Hex(std::string_view a_text)
		{
			std::uint64_t value = 0;
			const auto [ptr, ec] = std::from_chars(a_text.data(), a_text.data() + a_text.size(), value, 16);
			return ec == std::errc{} && ptr == a_text.data() + a_text.size() && value != 0 ? std::optional{ value } : std::nullopt;
		}
		static std::optional<std::int64_t> Dec(std::string_view a_text)
		{
			std::int64_t value = 0;
			const auto [ptr, ec] = std::from_chars(a_text.data(), a_text.data() + a_text.size(), value);
			return ec == std::errc{} && ptr == a_text.data() + a_text.size() ? std::optional{ value } : std::nullopt;
		}

		void Hear(std::uint64_t a_identity, std::uint32_t a_community, Act a_act, Level a_level, Unix a_now)
		{
			auto& list = heard[a_identity];
			if (list.size() >= MAX_HEARD_PER_PLAYER) {
				list.erase(list.begin());  // the oldest story goes
			}
			list.push_back({ a_community, a_act, a_level, a_now });
			dirty = true;
		}

		void Remember(std::uint64_t a_identity, std::uint32_t a_companion, Act a_act, Unix a_now)
		{
			if (!memories.contains({ a_identity, a_companion }) && memories.size() >= MAX_PAIRS) {
				return;
			}
			auto& list = memories[{ a_identity, a_companion }];
			if (list.size() >= MAX_MEMORIES) {
				list.erase(list.begin());
			}
			list.push_back({ a_act, a_now });
			dirty = true;
		}

		void Change(std::uint64_t a_identity, std::uint32_t a_companion, int a_delta, std::vector<Quit>& a_quits)
		{
			if (a_identity == 0 || a_companion == 0 || a_delta == 0) {
				return;
			}
			if (!loyalty.contains({ a_identity, a_companion }) && loyalty.size() >= MAX_PAIRS) {
				return;
			}
			auto [it, added] = loyalty.try_emplace({ a_identity, a_companion }, LOYALTY_START);
			const bool was = it->second > 0;
			it->second = std::clamp(it->second + a_delta, 0, LOYALTY_MAX);
			dirty = true;
			if (was && it->second == 0) {
				a_quits.push_back({ a_identity, a_companion, HomeOf(a_companion) });
			}
		}

		std::map<std::uint32_t, std::string>        names;
		std::map<std::uint64_t, std::vector<Heard>> heard;
		std::vector<Pending>                        pending;
		std::map<Key, int>                          loyalty;
		std::map<Key, std::vector<Memory>>          memories;
		std::map<Key, Unix>                         spurned;
		struct Gain
		{
			Unix since = 0;
			int  gained = 0;
		};
		std::map<Key, Gain>                         gains;  // not saved: a restart starts each window over
		std::map<std::uint32_t, std::uint32_t>      homes;
		std::set<std::uint32_t>                     dead;
		Unix                                        lastForget = 0;
		bool                                        dirty = false;
	};
}

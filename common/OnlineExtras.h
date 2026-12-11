#pragma once

// Fallout 4 Online: the dedicated server's extras for a public server. Pure logic, no network and no clock of its own
// (the server passes the time in), so the tests can drive it.
//
// - Leaderboard: kills, caps, bounties and event wins per player, kept by their game's identity (Hello::identity, the same
//   each time they join) in a small text file beside the server, so it outlives restarts.
// - Events: scheduled group events (a daily world boss hour, a weekly raid), announced in chat 30, 10 and 1 minutes ahead;
//   the kills made while one runs are counted and the winner named at the end.
// - Shield: spawn protection. A player who joins can't be hurt by other players for a while (longer the first time
//   they ever join); attacking another player ends it early.
// - Status: a JSON file with who is online, the leaderboard's top and the next event, for the website's status page.

#include "ChatCommands.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <charconv>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace OnlineExtras
{
	using Steady = std::chrono::steady_clock::time_point;

	// ---- leaderboard ---------------------------------------------------------------------------------------------------

	enum class Stat : std::uint8_t
	{
		kKills,
		kCaps,
		kBounties,
		kEventWins,
	};

	inline constexpr std::array<std::pair<std::string_view, Stat>, 4> STAT_NAMES{ {
		{ "kills", Stat::kKills },
		{ "caps", Stat::kCaps },
		{ "bounties", Stat::kBounties },
		{ "events", Stat::kEventWins },
	} };

	[[nodiscard]] inline std::optional<Stat> ParseStat(std::string_view a_word)
	{
		for (const auto& [name, stat] : STAT_NAMES) {
			if (a_word == name || (a_word.size() > 1 && name.starts_with(a_word))) {
				return stat;
			}
		}
		return std::nullopt;
	}

	[[nodiscard]] inline std::string_view StatName(Stat a_stat)
	{
		for (const auto& [name, stat] : STAT_NAMES) {
			if (stat == a_stat) {
				return name;
			}
		}
		return "kills";
	}

	struct Score
	{
		std::uint64_t identity = 0;
		std::string   name;
		std::uint32_t kills = 0;
		std::uint32_t caps = 0;      // the most caps they were seen holding
		std::uint32_t bounties = 0;  // bounties collected
		std::uint32_t bountyCaps = 0;
		std::uint32_t eventWins = 0;
		std::uint32_t joins = 0;

		[[nodiscard]] std::uint32_t Get(Stat a_stat) const
		{
			switch (a_stat) {
			case Stat::kCaps:
				return caps;
			case Stat::kBounties:
				return bounties;
			case Stat::kEventWins:
				return eventWins;
			default:
				return kills;
			}
		}

		bool operator==(const Score&) const = default;
	};

	// What a player's own chat line says about their score, as the game's /stats and /bounty commands post it
	// (src/game/Extras.cpp): "[Stats] level 12, 340 caps, ..." and "[Bounty] Raider is down: 85 caps paid".
	struct ChatScore
	{
		std::optional<std::uint32_t> capsHeld;
		std::optional<std::uint32_t> bountyPaid;
	};

	[[nodiscard]] inline std::optional<std::uint32_t> NumberBefore(std::string_view a_text, std::string_view a_word)
	{
		const auto at = a_text.find(a_word);
		if (at == std::string_view::npos || at == 0) {
			return std::nullopt;
		}
		auto start = at;
		while (start > 0 && a_text[start - 1] >= '0' && a_text[start - 1] <= '9') {
			--start;
		}
		std::uint32_t value = 0;
		const auto [ptr, ec] = std::from_chars(a_text.data() + start, a_text.data() + at, value);
		if (ec != std::errc{} || ptr != a_text.data() + at) {
			return std::nullopt;
		}
		return value;
	}

	[[nodiscard]] inline ChatScore ReadChatScore(std::string_view a_text)
	{
		ChatScore out;
		if (a_text.starts_with("[Stats] ")) {
			out.capsHeld = NumberBefore(a_text, " caps,");
		} else if (a_text.starts_with("[Bounty] ") && a_text.find(" is down: ") != std::string_view::npos) {
			out.bountyPaid = NumberBefore(a_text, " caps paid");
		}
		// No more than the game could plausibly hold or pay: a typed line can't put anyone at four billion.
		if (out.capsHeld && *out.capsHeld > 10'000'000) {
			out.capsHeld.reset();
		}
		if (out.bountyPaid && *out.bountyPaid > 10'000) {
			out.bountyPaid.reset();
		}
		return out;
	}

	class Leaderboard
	{
	public:
		static constexpr std::size_t MAX_PLAYERS = 5000;

		[[nodiscard]] bool Known(std::uint64_t a_identity) const { return a_identity != 0 && scores.contains(a_identity); }

		// Their score (made on first sight), the name brought up to date. Null for identity 0 or a full board.
		Score* Of(std::uint64_t a_identity, std::string_view a_name)
		{
			if (a_identity == 0) {
				return nullptr;
			}
			auto it = scores.find(a_identity);
			if (it == scores.end()) {
				if (scores.size() >= MAX_PLAYERS) {
					return nullptr;
				}
				it = scores.emplace(a_identity, Score{ a_identity }).first;
			}
			if (!a_name.empty() && it->second.name != a_name) {
				it->second.name = std::string{ a_name };
			}
			dirty = true;
			return &it->second;
		}

		[[nodiscard]] const Score* Find(std::uint64_t a_identity) const
		{
			const auto it = scores.find(a_identity);
			return it != scores.end() ? &it->second : nullptr;
		}

		// Everyone known by this name, letter case aside (a name can be shared).
		[[nodiscard]] std::vector<std::uint64_t> FindByName(std::string_view a_name) const
		{
			std::vector<std::uint64_t> out;
			const auto                 wanted = ChatCommands::Lower(a_name);
			for (const auto& [id, score] : scores) {
				if (!wanted.empty() && ChatCommands::Lower(score.name) == wanted) {
					out.push_back(id);
				}
			}
			return out;
		}

		void Joined(std::uint64_t a_identity, std::string_view a_name)
		{
			if (auto* score = Of(a_identity, a_name)) {
				++score->joins;
			}
		}
		void Kill(std::uint64_t a_identity, std::string_view a_name)
		{
			if (auto* score = Of(a_identity, a_name)) {
				++score->kills;
			}
		}
		void Caps(std::uint64_t a_identity, std::string_view a_name, std::uint32_t a_held)
		{
			if (auto* score = Of(a_identity, a_name)) {
				score->caps = (std::max)(score->caps, a_held);
			}
		}
		void Bounty(std::uint64_t a_identity, std::string_view a_name, std::uint32_t a_caps)
		{
			if (auto* score = Of(a_identity, a_name)) {
				++score->bounties;
				score->bountyCaps += a_caps;
			}
		}
		void EventWin(std::uint64_t a_identity, std::string_view a_name)
		{
			if (auto* score = Of(a_identity, a_name)) {
				++score->eventWins;
			}
		}

		// The best a_count by a_stat (ties: the name), leaving out those at 0.
		[[nodiscard]] std::vector<Score> Top(Stat a_stat, std::size_t a_count) const
		{
			std::vector<Score> out;
			for (const auto& [id, score] : scores) {
				if (score.Get(a_stat) != 0) {
					out.push_back(score);
				}
			}
			std::ranges::sort(out, [&](const Score& a_l, const Score& a_r) {
				return a_l.Get(a_stat) != a_r.Get(a_stat) ? a_l.Get(a_stat) > a_r.Get(a_stat) : a_l.name < a_r.name;
			});
			if (out.size() > a_count) {
				out.resize(a_count);
			}
			return out;
		}

		// Their place by a_stat, from 1 (0: not on the board for it).
		[[nodiscard]] std::size_t Rank(std::uint64_t a_identity, Stat a_stat) const
		{
			const auto* mine = Find(a_identity);
			if (!mine || mine->Get(a_stat) == 0) {
				return 0;
			}
			std::size_t rank = 1;
			for (const auto& [id, score] : scores) {
				if (id != a_identity && score.Get(a_stat) > mine->Get(a_stat)) {
					++rank;
				}
			}
			return rank;
		}

		[[nodiscard]] std::size_t Size() const { return scores.size(); }

		// One line a player: identity, kills, caps, bounties, bounty caps, event wins, joins, name (tabs between; the name last,
		// tabs and line breaks out of it).
		[[nodiscard]] std::string Save() const
		{
			std::string out = "# Fallout 4 Online leaderboard: identity kills caps bounties bountyCaps eventWins joins name\n";
			for (const auto& [id, s] : scores) {
				std::string name;
				for (const char c : s.name) {
					name.push_back(c == '\t' || c == '\n' || c == '\r' ? ' ' : c);
				}
				out += std::format("{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\n", id, s.kills, s.caps, s.bounties, s.bountyCaps, s.eventWins, s.joins, name);
			}
			return out;
		}

		// Reads what Save wrote (lines it can't read are skipped). Replaces what the board held.
		void Load(std::string_view a_text)
		{
			scores.clear();
			std::istringstream in{ std::string{ a_text } };
			for (std::string line; std::getline(in, line);) {
				if (!line.empty() && line.back() == '\r') {
					line.pop_back();
				}
				if (line.empty() || line.front() == '#') {
					continue;
				}
				std::array<std::uint64_t, 7> numbers{};
				std::size_t                   at = 0;
				bool                          ok = true;
				for (auto& number : numbers) {
					const auto tab = line.find('\t', at);
					if (tab == std::string::npos) {
						ok = false;
						break;
					}
					const auto [ptr, ec] = std::from_chars(line.data() + at, line.data() + tab, number);
					if (ec != std::errc{} || ptr != line.data() + tab) {
						ok = false;
						break;
					}
					at = tab + 1;
				}
				if (!ok || numbers[0] == 0 || scores.size() >= MAX_PLAYERS) {
					continue;
				}
				const auto small = [](std::uint64_t a_value) { return static_cast<std::uint32_t>((std::min<std::uint64_t>)(a_value, 0xFFFFFFFF)); };
				scores[numbers[0]] = Score{ numbers[0], line.substr(at), small(numbers[1]), small(numbers[2]), small(numbers[3]), small(numbers[4]), small(numbers[5]),
					small(numbers[6]) };
			}
			dirty = false;
		}

		// Changed since the last TakeDirty (time to write the file).
		[[nodiscard]] bool TakeDirty() { return std::exchange(dirty, false); }

	private:
		std::map<std::uint64_t, Score> scores;
		bool                           dirty = false;
	};

	// ---- scheduled events ----------------------------------------------------------------------------------------------

	// The server machine's local time, as the server passes it in.
	struct Wall
	{
		std::int64_t unix = 0;  // seconds since 1970 (UTC)
		int          weekday = 0;  // 0 Sunday .. 6 Saturday, local
		int          hour = 0;     // local
		int          minute = 0;
		int          second = 0;
	};

	struct EventDef
	{
		std::string name;     // "World boss"
		std::string blurb;    // what to do, said when it starts
		int         weekday = -1;  // -1: every day; else 0 Sunday .. 6 Saturday
		int         hour = 20;
		int         minute = 0;
		int         minutes = 30;  // how long it runs
		// Where to meet, one picked by the week (or the day, for a daily event); empty: anywhere.
		std::vector<std::string> places;
	};

	// The default schedule: a world boss hour every evening at 8 PM and a raid on Saturdays at 9 PM, server time.
	[[nodiscard]] inline std::vector<EventDef> DefaultEvents()
	{
		return {
			{ "World boss", "The strongest enemy you can find is the boss: every kill in the next 30 minutes counts, the most kills wins.", -1, 20, 0, 30,
				{ "Concord", "Lexington", "Diamond City outskirts", "Sanctuary Hills", "Quincy", "Salem", "Covenant" } },
			{ "Weekly raid", "Group up and clear it out together: every kill in the next hour counts, the most kills wins.", 6, 21, 0, 60,
				{ "Corvega Assembly Plant", "Fort Hagen", "Saugus Ironworks", "Quincy Ruins", "Gunners Plaza", "Libertalia", "Fort Strong", "Mass Fusion" } },
		};
	}

	// "sat 21:00", "daily 20:00", "20:00": parsed into a_def's day and time (false: not read, a_def unchanged).
	[[nodiscard]] inline bool ParseWhen(std::string_view a_text, EventDef& a_def)
	{
		static constexpr std::array<std::string_view, 7> DAYS{ "sun", "mon", "tue", "wed", "thu", "fri", "sat" };
		int  weekday = -1;
		auto text = ChatCommands::Trim(a_text);
		if (const auto space = text.find(' '); space != std::string_view::npos) {
			const auto day = ChatCommands::Lower(text.substr(0, space));
			text = ChatCommands::Trim(text.substr(space + 1));
			if (day != "daily" && day != "day") {
				const auto it = std::ranges::find_if(DAYS, [&](std::string_view a_day) { return day.starts_with(a_day); });
				if (it == DAYS.end()) {
					return false;
				}
				weekday = static_cast<int>(it - DAYS.begin());
			}
		}
		const auto colon = text.find(':');
		if (colon == std::string_view::npos) {
			return false;
		}
		int hour = -1, minute = -1;
		const auto h = std::from_chars(text.data(), text.data() + colon, hour);
		const auto m = std::from_chars(text.data() + colon + 1, text.data() + text.size(), minute);
		if (h.ec != std::errc{} || m.ec != std::errc{} || m.ptr != text.data() + text.size() || hour < 0 || hour > 23 || minute < 0 || minute > 59) {
			return false;
		}
		a_def.weekday = weekday;
		a_def.hour = hour;
		a_def.minute = minute;
		return true;
	}

	class Events
	{
	public:
		using Replies = ChatCommands::Replies;

		explicit Events(std::vector<EventDef> a_defs = DefaultEvents()) :
			defs(std::move(a_defs)), states(defs.size())
		{}

		// Seconds from a_now until the next start of a_def (0 while it runs; the next start after this one once it's over).
		[[nodiscard]] static std::int64_t SecondsToStart(const EventDef& a_def, const Wall& a_now)
		{
			const std::int64_t nowInWeek = ((a_now.weekday * 24 + a_now.hour) * 60 + a_now.minute) * 60 + a_now.second;
			const std::int64_t period = a_def.weekday < 0 ? 86400 : 7 * 86400;
			const std::int64_t at = a_def.weekday < 0 ? (a_def.hour * 60 + a_def.minute) * 60 : ((a_def.weekday * 24 + a_def.hour) * 60 + a_def.minute) * 60;
			const std::int64_t now = a_def.weekday < 0 ? nowInWeek % 86400 : nowInWeek;
			return ((at - now) % period + period) % period;
		}

		// The event running now and how many seconds it has left.
		[[nodiscard]] std::optional<std::pair<std::size_t, std::int64_t>> Live() const
		{
			for (std::size_t i = 0; i < states.size(); ++i) {
				if (states[i].live) {
					return std::pair{ i, states[i].endsAt - lastNow };
				}
			}
			return std::nullopt;
		}

		// The next to start (by its unix time), none when there are no events.
		struct Next
		{
			std::size_t  index = 0;
			std::int64_t startsAt = 0;  // unix
			std::string  place;
		};
		[[nodiscard]] std::optional<Next> Upcoming(const Wall& a_now) const
		{
			std::optional<Next> best;
			for (std::size_t i = 0; i < defs.size(); ++i) {
				auto seconds = SecondsToStart(defs[i], a_now);
				if (seconds == 0 || states[i].live) {
					seconds += defs[i].weekday < 0 ? 86400 : 7 * 86400;  // this one runs now: the next is a period on
				}
				const auto at = a_now.unix + seconds;
				if (!best || at < best->startsAt) {
					best = Next{ i, at, PlaceFor(defs[i], at) };
				}
			}
			return best;
		}

		[[nodiscard]] const std::vector<EventDef>& Defs() const { return defs; }

		// Called about once a second: the announcements due (to everyone), and at an event's end its winner (a_winner is
		// called with the winner's identity and name, for the leaderboard).
		template <class WinnerFn>
		Replies Tick(const Wall& a_now, WinnerFn&& a_winner)
		{
			Replies out;
			lastNow = a_now.unix;
			for (std::size_t i = 0; i < defs.size(); ++i) {
				const auto& def = defs[i];
				auto&       state = states[i];
				if (state.live) {
					if (a_now.unix >= state.endsAt) {
						state.live = false;
						out.push_back({ 0, Finish(i, a_winner) });
					}
					continue;
				}
				const auto seconds = SecondsToStart(def, a_now);
				const auto startsAt = a_now.unix + seconds;
				// Warnings: 30, 10 and 1 minutes ahead, once each for this start.
				for (const auto ahead : { 30, 10, 1 }) {
					if (seconds > 0 && seconds <= ahead * 60 && seconds > (ahead == 1 ? 0 : (ahead == 10 ? 60 : 600)) && state.warnedFor[ahead == 30 ? 0 : ahead == 10 ? 1 : 2] != startsAt) {
						state.warnedFor[ahead == 30 ? 0 : ahead == 10 ? 1 : 2] = startsAt;
						const auto place = PlaceFor(def, startsAt);
						out.push_back({ 0, std::format("[Event] {} starts in {} minute{}{}. Type !events for details.", def.name, ahead, ahead == 1 ? "" : "s",
											   place.empty() ? "" : " at " + place) });
					}
				}
				// Starting: at its minute, or within the first minute of it (a tick can be a little late). A server started
				// in the middle of one joins it for the time left.
				const auto into = (def.weekday < 0 ? 86400 : 7 * 86400) - seconds;  // seconds since its last start
				if ((seconds == 0 || into < static_cast<std::int64_t>(def.minutes) * 60) && state.startedAt != a_now.unix - (seconds == 0 ? 0 : into)) {
					state.live = true;
					state.startedAt = a_now.unix - (seconds == 0 ? 0 : into);
					state.endsAt = state.startedAt + static_cast<std::int64_t>(def.minutes) * 60;
					state.kills.clear();
					const auto place = PlaceFor(def, state.startedAt);
					out.push_back({ 0, std::format("[Event] {} has started{}! {}", def.name, place.empty() ? "" : " at " + place, def.blurb) });
				}
			}
			return out;
		}

		// A kill by this player: counted for the event running now, if any.
		void Kill(std::uint64_t a_identity, std::string_view a_name)
		{
			if (a_identity == 0) {
				return;
			}
			for (auto& state : states) {
				if (state.live) {
					auto& entry = state.kills[a_identity];
					entry.first = std::string{ a_name };
					++entry.second;
				}
			}
		}

		// "!events": what runs now and what's next.
		[[nodiscard]] std::vector<std::string> Describe(const Wall& a_now) const
		{
			std::vector<std::string> out;
			if (const auto live = Live()) {
				const auto& def = defs[live->first];
				const auto& state = states[live->first];
				std::string leader;
				if (const auto best = Leader(state)) {
					leader = std::format(" Leading: {} with {} kill{}.", best->first, best->second, best->second == 1 ? "" : "s");
				}
				out.push_back(std::format("[Event] {} is on now{}, {} min left.{}", def.name, PlaceFor(def, state.startedAt).empty() ? "" : " at " + PlaceFor(def, state.startedAt),
					(live->second + 59) / 60, leader));
			}
			for (std::size_t i = 0; i < defs.size(); ++i) {
				const auto& def = defs[i];
				auto        seconds = SecondsToStart(def, a_now);
				if (seconds == 0 || states[i].live) {
					seconds += def.weekday < 0 ? 86400 : 7 * 86400;
				}
				const auto place = PlaceFor(def, a_now.unix + seconds);
				out.push_back(std::format("[Event] {}: {} at {:02}:{:02} server time, in {}{}.", def.name, def.weekday < 0 ? std::string{ "daily" } : DayName(def.weekday), def.hour,
					def.minute, Until(seconds), place.empty() ? "" : ", at " + place));
			}
			if (out.empty()) {
				out.push_back("[Event] No events are scheduled on this server.");
			}
			return out;
		}

		[[nodiscard]] static std::string Until(std::int64_t a_seconds)
		{
			const auto minutes = (a_seconds + 59) / 60;
			if (minutes < 60) {
				return std::format("{} min", minutes);
			}
			if (minutes < 48 * 60) {
				return std::format("{} h {} min", minutes / 60, minutes % 60);
			}
			return std::format("{} days", minutes / (24 * 60));
		}

		[[nodiscard]] static std::string DayName(int a_weekday)
		{
			static constexpr std::array<std::string_view, 7> NAMES{ "Sundays", "Mondays", "Tuesdays", "Wednesdays", "Thursdays", "Fridays", "Saturdays" };
			return std::string{ NAMES[static_cast<std::size_t>(std::clamp(a_weekday, 0, 6))] };
		}

		// Where an event starting at a_startsAt meets: one of its places, turning with each day (daily) or week (weekly).
		[[nodiscard]] static std::string PlaceFor(const EventDef& a_def, std::int64_t a_startsAt)
		{
			if (a_def.places.empty()) {
				return {};
			}
			const auto period = a_def.weekday < 0 ? 86400 : 7 * 86400;
			const auto turn = static_cast<std::size_t>((a_startsAt / period) % static_cast<std::int64_t>(a_def.places.size()));
			return a_def.places[turn];
		}

	private:
		struct State
		{
			bool                                                             live = false;
			std::int64_t                                                     startedAt = -1;
			std::int64_t                                                     endsAt = 0;
			std::array<std::int64_t, 3>                                      warnedFor{ -1, -1, -1 };
			std::unordered_map<std::uint64_t, std::pair<std::string, std::uint32_t>> kills;  // identity: name, kills
		};

		[[nodiscard]] static std::optional<std::pair<std::string, std::uint32_t>> Leader(const State& a_state, std::uint64_t* a_identity = nullptr)
		{
			std::optional<std::pair<std::string, std::uint32_t>> best;
			for (const auto& [identity, entry] : a_state.kills) {
				if (!best || entry.second > best->second || (entry.second == best->second && entry.first < best->first)) {
					best = entry;
					if (a_identity) {
						*a_identity = identity;
					}
				}
			}
			return best;
		}

		template <class WinnerFn>
		std::string Finish(std::size_t a_index, WinnerFn& a_winner)
		{
			const auto&   def = defs[a_index];
			auto&         state = states[a_index];
			std::uint64_t identity = 0;
			const auto    best = Leader(state, &identity);
			std::uint32_t total = 0;
			for (const auto& [id, entry] : state.kills) {
				total += entry.second;
			}
			state.kills.clear();
			if (!best) {
				return std::format("[Event] {} is over. Nobody scored this time; next one: !events.", def.name);
			}
			a_winner(identity, best->first);
			return std::format("[Event] {} is over! Winner: {} with {} kill{}. {} kills in all. GG!", def.name, best->first, best->second, best->second == 1 ? "" : "s", total);
		}

		std::vector<EventDef> defs;
		std::vector<State>    states;
		std::int64_t          lastNow = 0;
	};

	// ---- spawn protection ----------------------------------------------------------------------------------------------

	class Shield
	{
	public:
		// The first time a player ever joins this server, and every later join.
		static constexpr auto FIRST_JOIN = std::chrono::minutes(10);
		static constexpr auto REJOIN = std::chrono::minutes(2);

		void Start(std::uint32_t a_id, Steady a_now, bool a_firstTime) { until[a_id] = a_now + (a_firstTime ? FIRST_JOIN : REJOIN); }
		void End(std::uint32_t a_id) { until.erase(a_id); }

		[[nodiscard]] bool On(std::uint32_t a_id, Steady a_now) const
		{
			const auto it = until.find(a_id);
			return it != until.end() && a_now < it->second;
		}

		// Whole seconds left (0: none).
		[[nodiscard]] std::int64_t Left(std::uint32_t a_id, Steady a_now) const
		{
			const auto it = until.find(a_id);
			if (it == until.end() || a_now >= it->second) {
				return 0;
			}
			return std::chrono::ceil<std::chrono::seconds>(it->second - a_now).count();
		}

		// Shields that ran out since the last call (to tell their players), forgotten.
		[[nodiscard]] std::vector<std::uint32_t> Expired(Steady a_now)
		{
			std::vector<std::uint32_t> out;
			for (auto it = until.begin(); it != until.end();) {
				if (a_now >= it->second) {
					out.push_back(it->first);
					it = until.erase(it);
				} else {
					++it;
				}
			}
			std::ranges::sort(out);
			return out;
		}

		enum class Hit : std::uint8_t
		{
			kAllowed,
			kVictimShielded,   // dropped: the victim is protected
			kAttackerShielded  // passed on, and the attacker's own shield ends (attacking gives it up)
		};

		// A player's hit on another player.
		[[nodiscard]] Hit Judge(std::uint32_t a_attacker, std::uint32_t a_victim, Steady a_now)
		{
			if (On(a_victim, a_now)) {
				return Hit::kVictimShielded;
			}
			if (On(a_attacker, a_now)) {
				End(a_attacker);
				return Hit::kAttackerShielded;
			}
			return Hit::kAllowed;
		}

	private:
		std::unordered_map<std::uint32_t, Steady> until;
	};

	// ---- the status file -----------------------------------------------------------------------------------------------

	[[nodiscard]] inline std::string Json(std::string_view a_text)
	{
		std::string out = "\"";
		for (const char c : a_text) {
			if (c == '"' || c == '\\') {
				out += '\\';
				out += c;
			} else if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7F) {
				out += c;
			}
		}
		return out + "\"";
	}

	struct OnlinePlayer
	{
		std::string   name;
		std::uint16_t level = 0;  // 0: not reported yet
		bool          shielded = false;
	};

	[[nodiscard]] inline std::string StatusJson(std::string_view a_version, std::size_t a_maxPlayers, const std::vector<OnlinePlayer>& a_players, const Leaderboard& a_board,
		const Events& a_events, const Wall& a_now)
	{
		std::string out = "{\n  \"game\": \"Fallout 4 Online\",\n";
		out += std::format("  \"version\": {},\n  \"online\": true,\n  \"updated\": {},\n  \"maxPlayers\": {},\n  \"playerCount\": {},\n  \"players\": [", Json(a_version), a_now.unix,
			a_maxPlayers, a_players.size());
		for (std::size_t i = 0; i < a_players.size(); ++i) {
			out += std::format("{}{{ \"name\": {}, \"level\": {}, \"shielded\": {} }}", i ? ", " : "", Json(a_players[i].name), a_players[i].level,
				a_players[i].shielded ? "true" : "false");
		}
		out += "],\n  \"leaderboard\": {";
		bool firstStat = true;
		for (const auto& [name, stat] : STAT_NAMES) {
			out += std::format("{}\n    {}: [", firstStat ? "" : ",", Json(name));
			firstStat = false;
			const auto top = a_board.Top(stat, 10);
			for (std::size_t i = 0; i < top.size(); ++i) {
				out += std::format("{}{{ \"name\": {}, \"value\": {} }}", i ? ", " : "", Json(top[i].name), top[i].Get(stat));
			}
			out += "]";
		}
		out += "\n  },\n  \"events\": [";
		const auto& defs = a_events.Defs();
		for (std::size_t i = 0; i < defs.size(); ++i) {
			auto seconds = Events::SecondsToStart(defs[i], a_now);
			const auto live = a_events.Live();
			const bool on = live && live->first == i;
			if (seconds == 0 || on) {
				seconds += defs[i].weekday < 0 ? 86400 : 7 * 86400;
			}
			out += std::format("{}\n    {{ \"name\": {}, \"when\": {}, \"nextStart\": {}, \"place\": {}, \"live\": {}, \"secondsLeft\": {} }}", i ? "," : "", Json(defs[i].name),
				Json(defs[i].weekday < 0 ? std::format("daily {:02}:{:02}", defs[i].hour, defs[i].minute) : std::format("{} {:02}:{:02}", Events::DayName(defs[i].weekday), defs[i].hour, defs[i].minute)),
				a_now.unix + seconds, Json(Events::PlaceFor(defs[i], a_now.unix + seconds)), on ? "true" : "false", on ? live->second : 0);
		}
		out += "\n  ]\n}\n";
		return out;
	}
}

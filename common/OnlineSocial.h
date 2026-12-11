#pragma once

// Fallout 4 Online: the dedicated server's social extras. Pure logic, no network and no clock of its own (the server
// passes the day in), so the tests can drive it.
//
// - Emotes: "!wave", "!dance"... said to everyone in chat as "* Name waves."
// - Titles: a rank earned on the leaderboard (kills, event wins, joins: what the server itself counted), shown before a player's chat
//   lines and in !players.
// - Daily login rewards: the first join of each day pays caps, more for each day in a row (a week tops it out), kept
//   by the game's identity in a small text file beside the server.
// - Bounty board: three jobs a day for everyone (kill so many enemies, fight in an event, play so many minutes), each
//   paying caps once to each server character that finishes it. Only what the server itself sees counts (a game's own
//   chat lines, like /bounty's, can say anything). Progress lives for the day, in memory.
// - Seasons: themed weeks on the calendar (Halloween, the holidays...) said on join and in !season, when the daily
//   reward and the bounty board pay more.
// - Clans: "!clan create TAG Name" makes one; its tag goes before its members' chat lines, "!c text" talks to the clan
//   alone. Kept by game identity in a small text file beside the server. (A clan stash needs the game: later.)
// - Patch notes: a news file the server reads afresh each time, its first line said on join and all of it by !news.
// - Mailbox: "!mail Name: text" leaves a note for a player who is offline (or on), read to them when they next join,
//   kept in a small text file beside the server.

#include "OnlineExtras.h"
#include "Protocol.h"

#include <algorithm>
#include <cctype>
#include <array>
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

namespace OnlineSocial
{
	// ---- emotes --------------------------------------------------------------------------------------------------------

	struct Emote
	{
		std::string_view word;  // the command: "!wave"
		std::string_view does;  // what everyone reads after the name: "waves."
		std::string_view at;    // the same, at another player ("waves at {}."); empty: the plain one is said
	};

	inline constexpr std::array EMOTES{
		Emote{ "wave", "waves.", "waves at {}." },
		Emote{ "dance", "dances.", "dances with {}." },
		Emote{ "cheer", "cheers!", "cheers for {}!" },
		Emote{ "salute", "salutes.", "salutes {}." },
		Emote{ "laugh", "laughs.", "laughs at {}." },
		Emote{ "bow", "bows.", "bows to {}." },
		Emote{ "shrug", "shrugs.", "" },
		Emote{ "thumbsup", "gives a thumbs up.", "gives {} a thumbs up." },
		Emote{ "facepalm", "facepalms.", "" },
		Emote{ "sit", "sits down for a rest.", "" },
	};

	[[nodiscard]] inline const Emote* FindEmote(std::string_view a_word)
	{
		const auto it = std::ranges::find(EMOTES, a_word, &Emote::word);
		return it != EMOTES.end() ? &*it : nullptr;
	}

	// The chat line for a_who doing a_emote, at a_target when there is one (and the emote has an "at" form).
	[[nodiscard]] inline std::string EmoteLine(const Emote& a_emote, std::string_view a_who, std::string_view a_target)
	{
		if (!a_target.empty() && !a_emote.at.empty()) {
			return std::format("* {} {}", a_who, std::vformat(a_emote.at, std::make_format_args(a_target)));
		}
		return std::format("* {} {}", a_who, a_emote.does);
	}

	// "!emotes": the list.
	[[nodiscard]] inline std::string EmoteList()
	{
		std::string out = "[Emotes]";
		for (const auto& emote : EMOTES) {
			out += std::format(" !{}", emote.word);
		}
		return out + " (add a player's number to aim it: !wave 2).";
	}

	// ---- titles --------------------------------------------------------------------------------------------------------

	struct Title
	{
		std::string_view name;
		std::string_view how;  // how it is earned, for !titles
		bool (*earned)(const OnlineExtras::Score&);
	};

	// The best first: a player's title is the first they have earned.
	inline constexpr std::array TITLES{
		Title{ "Legend", "win 10 events", [](const OnlineExtras::Score& a_s) { return a_s.eventWins >= 10; } },
		Title{ "Warlord", "1000 kills", [](const OnlineExtras::Score& a_s) { return a_s.kills >= 1000; } },
		Title{ "Champion", "win 3 events", [](const OnlineExtras::Score& a_s) { return a_s.eventWins >= 3; } },
		Title{ "Veteran", "500 kills", [](const OnlineExtras::Score& a_s) { return a_s.kills >= 500; } },
		Title{ "Regular", "join 30 times", [](const OnlineExtras::Score& a_s) { return a_s.joins >= 30; } },
		Title{ "Gunslinger", "100 kills", [](const OnlineExtras::Score& a_s) { return a_s.kills >= 100; } },
		Title{ "Scavenger", "25 kills", [](const OnlineExtras::Score& a_s) { return a_s.kills >= 25; } },
	};

	// Their title, empty while they have none yet.
	[[nodiscard]] inline std::string_view TitleOf(const OnlineExtras::Score* a_score)
	{
		if (!a_score) {
			return {};
		}
		for (const auto& title : TITLES) {
			if (title.earned(*a_score)) {
				return title.name;
			}
		}
		return {};
	}

	// A chat line with the title before it ("[Veteran] hello"), as the others read it.
	[[nodiscard]] inline std::string WithTitle(std::string_view a_title, std::string_view a_text)
	{
		return a_title.empty() ? std::string{ a_text } : std::format("[{}] {}", a_title, a_text);
	}

	// "!titles": every title and how it is earned, theirs named.
	[[nodiscard]] inline std::string TitleList(std::string_view a_theirs)
	{
		std::string out = "[Titles]";
		for (std::size_t i = 0; i < TITLES.size(); ++i) {
			out += std::format(" {} ({}){}", TITLES[i].name, TITLES[i].how, i + 1 < TITLES.size() ? "," : ".");
		}
		out += a_theirs.empty() ? " You have none yet." : std::format(" Yours: {}.", a_theirs);
		return out;
	}

	// ---- daily login rewards -------------------------------------------------------------------------------------------

	inline constexpr std::uint32_t DAILY_BASE = 25;       // caps on day 1
	inline constexpr std::uint32_t DAILY_STEP = 25;       // more each day in a row
	inline constexpr std::uint32_t DAILY_DAYS = 7;        // the streak's pay stops rising here
	inline constexpr std::uint32_t DAILY_WEEK_BONUS = 100;  // on every 7th day in a row
	inline constexpr std::uint32_t DAILY_MAX_CAPS = DAILY_BASE + DAILY_STEP * (DAILY_DAYS - 1) + DAILY_WEEK_BONUS;

	struct Reward
	{
		std::uint32_t streak = 0;  // days in a row, this one too
		std::uint32_t caps = 0;

		bool operator==(const Reward&) const = default;
	};

	[[nodiscard]] constexpr std::uint32_t DailyCaps(std::uint32_t a_streak)
	{
		const auto day = (std::clamp)(a_streak, 1u, DAILY_DAYS);
		return DAILY_BASE + DAILY_STEP * (day - 1) + (a_streak % DAILY_DAYS == 0 ? DAILY_WEEK_BONUS : 0);
	}

	// The chat line for a reward.
	static_assert(DAILY_MAX_CAPS <= Protocol::MAX_DAILY_REWARD / 2, "the daily reward at a season's double pay must fit kDailyReward");

	[[nodiscard]] inline std::string RewardLine(const Reward& a_reward)
	{
		const auto next = DailyCaps(a_reward.streak + 1);
		return std::format("[Daily] Day {} in a row: {} caps for logging in! Come back tomorrow for {}.", a_reward.streak, a_reward.caps, next);
	}

	class Logins
	{
	public:
		static constexpr std::size_t MAX_PLAYERS = 5000;

		// A join on a_day (days since 1970, the server's own calendar): the reward when it is their first today.
		[[nodiscard]] std::optional<Reward> Claim(std::uint64_t a_identity, std::int64_t a_day)
		{
			if (a_identity == 0) {
				return std::nullopt;
			}
			auto it = entries.find(a_identity);
			if (it == entries.end()) {
				if (entries.size() >= MAX_PLAYERS) {
					return std::nullopt;
				}
				it = entries.emplace(a_identity, Entry{}).first;
			}
			auto& entry = it->second;
			if (entry.streak != 0 && a_day <= entry.lastDay) {
				return std::nullopt;  // today's is paid (or the clock went back: nothing until it passes the day paid)
			}
			entry.streak = entry.streak != 0 && a_day == entry.lastDay + 1 ? entry.streak + 1 : 1;
			entry.best = (std::max)(entry.best, entry.streak);
			entry.lastDay = a_day;
			dirty = true;
			return Reward{ entry.streak, DailyCaps(entry.streak) };
		}

		// "!daily": where they stand.
		[[nodiscard]] std::string Status(std::uint64_t a_identity, std::int64_t a_day) const
		{
			const auto it = entries.find(a_identity);
			if (it == entries.end() || it->second.streak == 0) {
				return "[Daily] Log in each day for caps: more for each day in a row.";
			}
			const auto& entry = it->second;
			if (entry.lastDay == a_day) {
				return std::format("[Daily] Today's reward is paid. Streak: {} day{} (best {}). Tomorrow: {} caps.", entry.streak, entry.streak == 1 ? "" : "s", entry.best,
					DailyCaps(entry.streak + 1));
			}
			return std::format("[Daily] Your streak ended at {} day{} (best {}). Rejoin to start a new one.", entry.streak, entry.streak == 1 ? "" : "s", entry.best);
		}

		// One line a player: identity, last day paid, streak, best (tabs between).
		[[nodiscard]] std::string Save() const
		{
			std::string out = "# Fallout 4 Online daily login rewards: identity lastDay streak best\n";
			for (const auto& [id, e] : entries) {
				out += std::format("{}\t{}\t{}\t{}\n", id, e.lastDay, e.streak, e.best);
			}
			return out;
		}

		// Reads what Save wrote (lines it can't read are skipped). Replaces what it held.
		void Load(std::string_view a_text)
		{
			entries.clear();
			std::istringstream in{ std::string{ a_text } };
			for (std::string line; std::getline(in, line);) {
				if (!line.empty() && line.back() == '\r') {
					line.pop_back();
				}
				if (line.empty() || line.front() == '#') {
					continue;
				}
				std::uint64_t               identity = 0;
				std::array<std::int64_t, 3> numbers{};
				const char*                 end = line.data() + line.size();
				auto [at, idError] = std::from_chars(line.data(), end, identity);
				bool ok = idError == std::errc{} && at != end && *at == '\t';
				for (std::size_t i = 0; ok && i < numbers.size(); ++i) {
					++at;  // the tab
					const auto [ptr, ec] = std::from_chars(at, end, numbers[i]);
					ok = ec == std::errc{} && (i + 1 < numbers.size() ? ptr != end && *ptr == '\t' : ptr == end);
					at = ptr;
				}
				if (!ok || identity == 0 || numbers[1] < 0 || numbers[2] < 0 || entries.size() >= MAX_PLAYERS) {
					continue;
				}
				const auto small = [](std::int64_t a_value) { return static_cast<std::uint32_t>((std::min<std::int64_t>)(a_value, 100000)); };
				entries[identity] = Entry{ numbers[0], small(numbers[1]), small(numbers[2]) };
			}
			dirty = false;
		}

		[[nodiscard]] std::size_t Size() const { return entries.size(); }

		// Changed since the last TakeDirty (time to write the file).
		[[nodiscard]] bool TakeDirty() { return std::exchange(dirty, false); }

	private:
		struct Entry
		{
			std::int64_t  lastDay = 0;
			std::uint32_t streak = 0;
			std::uint32_t best = 0;
		};

		std::map<std::uint64_t, Entry> entries;
		bool                           dirty = false;
	};

	// ---- bounty board --------------------------------------------------------------------------------------------------

	enum class Job : std::uint8_t
	{
		kKills,       // enemies killed
		kEventKills,  // kills during a scheduled event
		kMinutes,     // minutes on the server
	};

	struct JobDef
	{
		Job           job = Job::kKills;
		std::uint32_t goal = 0;
		std::uint32_t caps = 0;
		std::string_view text;  // "Kill {} enemies"
	};

	// The jobs the board picks from; each day takes three in a row from a place that turns with the day, so a week shows
	// most of them.
	inline constexpr std::array JOBS{
		JobDef{ Job::kKills, 15, 75, "Kill {} enemies" },
		JobDef{ Job::kMinutes, 30, 50, "Play {} minutes" },
		JobDef{ Job::kEventKills, 3, 100, "Get {} kills during a server event (!events)" },
		JobDef{ Job::kKills, 40, 150, "Kill {} enemies" },
		JobDef{ Job::kEventKills, 5, 150, "Get {} kills during a server event (!events)" },
		JobDef{ Job::kMinutes, 90, 125, "Play {} minutes" },
		JobDef{ Job::kMinutes, 150, 200, "Play {} minutes" },
		JobDef{ Job::kKills, 75, 250, "Kill {} enemies" },
	};
	inline constexpr std::size_t BOARD_JOBS = 3;

	[[nodiscard]] constexpr std::array<std::size_t, BOARD_JOBS> JobsOn(std::int64_t a_day)
	{
		const auto first = static_cast<std::size_t>(((a_day % static_cast<std::int64_t>(JOBS.size())) + static_cast<std::int64_t>(JOBS.size())) % static_cast<std::int64_t>(JOBS.size()));
		return { first, (first + 3) % JOBS.size(), (first + 5) % JOBS.size() };
	}

	[[nodiscard]] inline std::string JobText(const JobDef& a_def)
	{
		return std::vformat(a_def.text, std::make_format_args(a_def.goal));
	}

	struct Paid
	{
		std::size_t   job = 0;  // index in JOBS
		std::uint32_t caps = 0;
		std::string   line;  // for the player's chat

		bool operator==(const Paid&) const = default;
	};

	class BountyBoard
	{
	public:
		static constexpr std::size_t MAX_PLAYERS = 5000;

		// a_count more of a_job for this player today: the jobs it finished, to be paid.
		[[nodiscard]] std::vector<Paid> Add(std::uint64_t a_identity, std::int64_t a_day, Job a_job, std::uint32_t a_count = 1)
		{
			std::vector<Paid> out;
			auto* entry = Of(a_identity, a_day);
			if (!entry) {
				return out;
			}
			const auto jobs = JobsOn(a_day);
			for (std::size_t i = 0; i < BOARD_JOBS; ++i) {
				const auto& def = JOBS[jobs[i]];
				if (def.job != a_job || entry->paid[i]) {
					continue;
				}
				entry->progress[i] = (std::min)(def.goal, entry->progress[i] + a_count);
				if (entry->progress[i] >= def.goal) {
					entry->paid[i] = true;
					out.push_back({ jobs[i], def.caps, std::format("[Board] Job done: {}. {} caps paid!", JobText(def), def.caps) });
				}
			}
			return out;
		}

		// "!board": today's jobs, with this player's progress.
		[[nodiscard]] std::string Show(std::uint64_t a_identity, std::int64_t a_day) const
		{
			const auto  jobs = JobsOn(a_day);
			const auto  it = entries.find(a_identity);
			const bool  today = it != entries.end() && it->second.day == a_day;
			std::string out = "[Board] Today's jobs:";
			for (std::size_t i = 0; i < BOARD_JOBS; ++i) {
				const auto& def = JOBS[jobs[i]];
				const auto  done = today ? it->second.progress[i] : 0;
				out += std::format(" {}. {} ({} caps): {}{}", i + 1, JobText(def), def.caps, today && it->second.paid[i] ? std::string{ "done" } : std::format("{}/{}", done, def.goal),
					i + 1 < BOARD_JOBS ? "," : ".");
			}
			return out + " New jobs every day.";
		}

	private:
		struct Entry
		{
			std::int64_t                            day = 0;
			std::array<std::uint32_t, BOARD_JOBS>   progress{};
			std::array<bool, BOARD_JOBS>            paid{};
		};

		Entry* Of(std::uint64_t a_identity, std::int64_t a_day)
		{
			if (a_identity == 0) {
				return nullptr;
			}
			auto it = entries.find(a_identity);
			if (it == entries.end()) {
				if (entries.size() >= MAX_PLAYERS) {
					std::erase_if(entries, [&](const auto& a_entry) { return a_entry.second.day != a_day; });  // yesterday's go first
					if (entries.size() >= MAX_PLAYERS) {
						return nullptr;
					}
				}
				it = entries.emplace(a_identity, Entry{ a_day }).first;
			}
			if (it->second.day != a_day) {
				it->second = Entry{ a_day };  // a new day: a new board
			}
			return &it->second;
		}

		std::map<std::uint64_t, Entry> entries;
	};

	// ---- mailbox -------------------------------------------------------------------------------------------------------

	inline constexpr std::size_t MAX_MAIL_TEXT = 200;
	inline constexpr std::size_t MAX_MAIL_WAITING = 20;  // notes waiting for one player
	inline constexpr std::size_t MAX_MAIL_SENT = 10;     // notes one sender has waiting, for everyone together

	struct Mail
	{
		std::uint64_t to = 0;
		std::uint64_t from = 0;
		std::string   fromName;
		std::int64_t  sentAt = 0;  // unix
		std::string   text;

		bool operator==(const Mail&) const = default;
	};

	// "2 h ago" and the like.
	[[nodiscard]] inline std::string Ago(std::int64_t a_seconds)
	{
		if (a_seconds < 60) {
			return "just now";
		}
		if (a_seconds < 3600) {
			return std::format("{} min ago", a_seconds / 60);
		}
		if (a_seconds < 86400) {
			return std::format("{} h ago", a_seconds / 3600);
		}
		return std::format("{} day{} ago", a_seconds / 86400, a_seconds / 86400 == 1 ? "" : "s");
	}

	class Mailbox
	{
	public:
		enum class Sent : std::uint8_t
		{
			kDone,
			kEmpty,
			kTheirsFull,
			kYoursFull,
		};

		// Printable text only, tabs and line breaks out of it, cut at MAX_MAIL_TEXT.
		[[nodiscard]] static std::string Clean(std::string_view a_text)
		{
			std::string out;
			for (const unsigned char c : a_text) {
				if (out.size() >= MAX_MAIL_TEXT) {
					break;
				}
				if (c >= 0x20 && c != 0x7F && c != '<' && c != '>') {
					out.push_back(static_cast<char>(c));
				}
			}
			const auto first = out.find_first_not_of(' ');
			return first == std::string::npos ? std::string{} : out.substr(first, out.find_last_not_of(' ') - first + 1);
		}

		Sent Send(std::uint64_t a_from, std::string_view a_fromName, std::uint64_t a_to, std::string_view a_text, std::int64_t a_now)
		{
			auto text = Clean(a_text);
			if (text.empty() || a_to == 0) {
				return Sent::kEmpty;
			}
			if (std::ranges::count(mails, a_to, &Mail::to) >= static_cast<std::ptrdiff_t>(MAX_MAIL_WAITING)) {
				return Sent::kTheirsFull;
			}
			if (std::ranges::count(mails, a_from, &Mail::from) >= static_cast<std::ptrdiff_t>(MAX_MAIL_SENT)) {
				return Sent::kYoursFull;
			}
			mails.push_back({ a_to, a_from, Clean(a_fromName), a_now, std::move(text) });
			dirty = true;
			return Sent::kDone;
		}

		// Their notes, oldest first, as chat lines; taken out of the box.
		[[nodiscard]] std::vector<std::string> Take(std::uint64_t a_to, std::int64_t a_now)
		{
			std::vector<std::string> out;
			for (const auto& mail : mails) {
				if (mail.to == a_to) {
					out.push_back(std::format("[Mail] From {} ({}): {}", mail.fromName, Ago(a_now - mail.sentAt), mail.text));
				}
			}
			if (!out.empty()) {
				std::erase_if(mails, [&](const Mail& a_mail) { return a_mail.to == a_to; });
				dirty = true;
			}
			return out;
		}

		[[nodiscard]] std::size_t Size() const { return mails.size(); }

		// One line a note: to, from, sent at, sender's name, text (tabs between; Clean keeps tabs out of the last two).
		[[nodiscard]] std::string Save() const
		{
			std::string out = "# Fallout 4 Online mailbox: to from sentAt fromName text\n";
			for (const auto& m : mails) {
				out += std::format("{}\t{}\t{}\t{}\t{}\n", m.to, m.from, m.sentAt, m.fromName, m.text);
			}
			return out;
		}

		void Load(std::string_view a_text)
		{
			mails.clear();
			std::istringstream in{ std::string{ a_text } };
			for (std::string line; std::getline(in, line);) {
				if (!line.empty() && line.back() == '\r') {
					line.pop_back();
				}
				if (line.empty() || line.front() == '#') {
					continue;
				}
				std::array<std::string_view, 5> fields{};
				std::string_view                 rest = line;
				bool                             ok = true;
				for (std::size_t i = 0; i < fields.size(); ++i) {
					const auto tab = i + 1 < fields.size() ? rest.find('\t') : rest.size();
					if (tab == std::string_view::npos) {
						ok = false;
						break;
					}
					fields[i] = rest.substr(0, tab);
					rest.remove_prefix((std::min)(rest.size(), tab + 1));
				}
				Mail mail;
				const auto number = [](std::string_view a_field, auto& a_out) {
					const auto [ptr, ec] = std::from_chars(a_field.data(), a_field.data() + a_field.size(), a_out);
					return ec == std::errc{} && ptr == a_field.data() + a_field.size();
				};
				if (!ok || !number(fields[0], mail.to) || !number(fields[1], mail.from) || !number(fields[2], mail.sentAt) || mail.to == 0) {
					continue;
				}
				mail.fromName = Clean(fields[3]);
				mail.text = Clean(fields[4]);
				if (!mail.text.empty() && mails.size() < MAX_LOADED) {
					mails.push_back(std::move(mail));
				}
			}
			dirty = false;
		}

		[[nodiscard]] bool TakeDirty() { return std::exchange(dirty, false); }

	private:
		static constexpr std::size_t MAX_LOADED = 50000;

		std::vector<Mail> mails;
		bool              dirty = false;
	};

	// ---- seasonal events -----------------------------------------------------------------------------------------------

	struct Season
	{
		std::string_view name;
		int              fromMonth = 1, fromDay = 1, toMonth = 1, toDay = 1;  // both days in it; it may run past New Year
		std::string_view line;  // said on join
		std::uint32_t    pay = 2;  // the daily reward and the bounty board pay this many times over
	};

	inline constexpr std::array SEASONS{
		Season{ "Wasteland New Year", 12, 31, 1, 2, "Happy New Year from the Commonwealth! Daily rewards and bounty board jobs pay double.", 2 },
		Season{ "Valentine's Week", 2, 10, 2, 16, "Valentine's Week: bring a friend! Bounty board jobs and daily rewards pay double.", 2 },
		Season{ "Nuka-Cola Summer", 7, 1, 7, 7, "Nuka-Cola Summer is here: double caps from the daily reward and the bounty board.", 2 },
		Season{ "Halloween Week", 10, 25, 10, 31, "Halloween Week: the ghouls are restless. Daily rewards and bounty board jobs pay double.", 2 },
		Season{ "Harvest Festival", 11, 22, 11, 28, "Harvest Festival: thanks for playing! Double caps from the daily reward and the bounty board.", 2 },
		Season{ "Holiday Season", 12, 15, 12, 30, "Happy holidays, wastelanders! Daily rewards and bounty board jobs pay double until Dec 30.", 2 },
	};

	// Every payment the server sends, at any season's pay, fits kDailyReward (its decoder refuses more).
	static_assert([] {
		for (const auto& season : SEASONS) {
			if (season.pay > 2 || DAILY_MAX_CAPS * season.pay > Protocol::MAX_DAILY_REWARD) {
				return false;
			}
			for (const auto& job : JOBS) {
				if (job.caps * season.pay > Protocol::MAX_DAILY_REWARD) {
					return false;
				}
			}
		}
		return true;
	}());

	// The season on this date (month 1-12), if any.
	[[nodiscard]] constexpr const Season* SeasonOn(int a_month, int a_day)
	{
		const auto at = a_month * 100 + a_day;
		for (const auto& season : SEASONS) {
			const auto from = season.fromMonth * 100 + season.fromDay;
			const auto to = season.toMonth * 100 + season.toDay;
			if (from <= to ? (at >= from && at <= to) : (at >= from || at <= to)) {
				return &season;
			}
		}
		return nullptr;
	}

	// "!season": the one on now, or the next.
	[[nodiscard]] inline std::string SeasonStatus(int a_month, int a_day)
	{
		if (const auto* now = SeasonOn(a_month, a_day)) {
			return std::format("[Season] {} is on now. {}", now->name, now->line);
		}
		const auto    at = a_month * 100 + a_day;
		const auto    wait = [&](const Season& a_season) {  // how far ahead it starts, the year's turn counted
			const auto from = a_season.fromMonth * 100 + a_season.fromDay;
			return from > at ? from - at : from + 1300 - at;
		};
		const Season* next = nullptr;
		for (const auto& season : SEASONS) {
			if (!next || wait(season) < wait(*next)) {
				next = &season;
			}
		}
		static constexpr std::array<std::string_view, 12> MONTHS{ "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
		return next ? std::format("[Season] No season event right now. Next: {} from {} {}.", next->name, MONTHS[static_cast<std::size_t>(next->fromMonth - 1)], next->fromDay) :
		              std::string{ "[Season] No season events." };
	}

	// ---- clans ---------------------------------------------------------------------------------------------------------

	inline constexpr std::size_t MAX_CLAN_MEMBERS = 20;
	inline constexpr std::size_t MAX_CLAN_NAME = 24;
	inline constexpr std::size_t MAX_CLANS = 1000;

	struct Clan
	{
		std::string                tag;   // 2-4 letters or digits, upper case
		std::string                name;
		std::uint64_t              leader = 0;
		std::vector<std::uint64_t> members;  // the leader too

		bool operator==(const Clan&) const = default;
	};

	class Clans
	{
	public:
		// A tag as clans keep it (upper case), empty when it isn't 2-4 letters or digits.
		[[nodiscard]] static std::string Tag(std::string_view a_text)
		{
			if (a_text.size() < 2 || a_text.size() > 4) {
				return {};
			}
			std::string out;
			for (const char c : a_text) {
				if (!std::isalnum(static_cast<unsigned char>(c))) {
					return {};
				}
				out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
			}
			return out;
		}

		[[nodiscard]] const Clan* Of(std::uint64_t a_identity) const
		{
			const auto it = std::ranges::find_if(clans, [&](const Clan& a_clan) { return std::ranges::find(a_clan.members, a_identity) != a_clan.members.end(); });
			return it != clans.end() ? &*it : nullptr;
		}

		[[nodiscard]] std::string TagOf(std::uint64_t a_identity) const
		{
			const auto* clan = Of(a_identity);
			return clan ? clan->tag : std::string{};
		}

		// What to say back.
		[[nodiscard]] std::string Create(std::uint64_t a_identity, std::string_view a_tag, std::string_view a_name)
		{
			const auto tag = Tag(a_tag);
			const auto name = Mailbox::Clean(a_name.substr(0, MAX_CLAN_NAME));
			if (a_identity == 0 || tag.empty() || name.empty()) {
				return "[Clan] Type !clan create TAG Name (a tag of 2-4 letters or digits).";
			}
			if (Of(a_identity)) {
				return "[Clan] Leave your clan first (!clan leave).";
			}
			if (std::ranges::any_of(clans, [&](const Clan& a_clan) { return a_clan.tag == tag; })) {
				return std::format("[Clan] The tag {} is taken.", tag);
			}
			if (clans.size() >= MAX_CLANS) {
				return "[Clan] The server has too many clans.";
			}
			clans.push_back({ tag, name, a_identity, { a_identity } });
			dirty = true;
			return std::format("[Clan] [{}] {} is made, and you lead it. Invite players with !clan invite <number>.", tag, name);
		}

		// The leader invites; the invite lasts until the server restarts or it is taken.
		[[nodiscard]] std::string Invite(std::uint64_t a_leader, std::uint64_t a_who, std::string_view a_whoName)
		{
			const auto* clan = Of(a_leader);
			if (!clan || clan->leader != a_leader) {
				return "[Clan] Only a clan's leader can invite.";
			}
			if (a_who == 0 || Of(a_who)) {
				return std::format("[Clan] {} is in a clan already.", a_whoName);
			}
			if (clan->members.size() >= MAX_CLAN_MEMBERS) {
				return "[Clan] Your clan is full.";
			}
			invites[a_who] = clan->tag;
			return std::format("[Clan] {} is invited to [{}].", a_whoName, clan->tag);
		}

		[[nodiscard]] std::string InviteFor(std::uint64_t a_who) const
		{
			const auto it = invites.find(a_who);
			return it != invites.end() ? it->second : std::string{};
		}

		[[nodiscard]] std::string Accept(std::uint64_t a_identity)
		{
			const auto it = invites.find(a_identity);
			if (it == invites.end()) {
				return "[Clan] Nobody has invited you.";
			}
			const auto tag = it->second;
			invites.erase(it);
			const auto clan = std::ranges::find(clans, tag, &Clan::tag);
			if (clan == clans.end() || Of(a_identity) || clan->members.size() >= MAX_CLAN_MEMBERS) {
				return "[Clan] That invite can't be taken now.";
			}
			clan->members.push_back(a_identity);
			dirty = true;
			return std::format("[Clan] You joined [{}] {}. Talk to your clan with !c <text>.", clan->tag, clan->name);
		}

		// Leaving: a leader's clan passes to the member who joined next; the last one out ends it.
		[[nodiscard]] std::string Leave(std::uint64_t a_identity)
		{
			const auto clan = std::ranges::find_if(clans, [&](const Clan& a_clan) { return std::ranges::find(a_clan.members, a_identity) != a_clan.members.end(); });
			if (clan == clans.end()) {
				return "[Clan] You're not in a clan.";
			}
			std::erase(clan->members, a_identity);
			dirty = true;
			if (clan->members.empty()) {
				const auto tag = clan->tag;
				clans.erase(clan);
				return std::format("[Clan] You left, and [{}] is no more.", tag);
			}
			if (clan->leader == a_identity) {
				clan->leader = clan->members.front();
			}
			return std::format("[Clan] You left [{}].", clan->tag);
		}

		// The leader removes a member.
		[[nodiscard]] std::string Kick(std::uint64_t a_leader, std::uint64_t a_who, std::string_view a_whoName)
		{
			const auto clan = std::ranges::find_if(clans, [&](const Clan& a_clan) { return a_clan.leader == a_leader; });
			if (clan == clans.end() || a_who == a_leader) {
				return "[Clan] Only a clan's leader can remove a member (and not themselves: !clan leave).";
			}
			if (std::erase(clan->members, a_who) == 0) {
				return std::format("[Clan] {} isn't in your clan.", a_whoName);
			}
			dirty = true;
			return std::format("[Clan] {} is out of [{}].", a_whoName, clan->tag);
		}

		[[nodiscard]] std::size_t Size() const { return clans.size(); }

		// Per clan one line: tag, leader, members (comma separated), name.
		[[nodiscard]] std::string Save() const
		{
			std::string out = "# Fallout 4 Online clans: tag leader members name\n";
			for (const auto& clan : clans) {
				std::string members;
				for (const auto id : clan.members) {
					members += std::format("{}{}", members.empty() ? "" : ",", id);
				}
				out += std::format("{}\t{}\t{}\t{}\n", clan.tag, clan.leader, members, clan.name);
			}
			return out;
		}

		void Load(std::string_view a_text)
		{
			clans.clear();
			invites.clear();
			std::istringstream in{ std::string{ a_text } };
			for (std::string line; std::getline(in, line);) {
				if (!line.empty() && line.back() == '\r') {
					line.pop_back();
				}
				if (line.empty() || line.front() == '#') {
					continue;
				}
				std::array<std::string_view, 4> fields{};
				std::string_view                 rest = line;
				bool                             ok = true;
				for (std::size_t i = 0; i < fields.size(); ++i) {
					const auto tab = i + 1 < fields.size() ? rest.find('\t') : rest.size();
					if (tab == std::string_view::npos) {
						ok = false;
						break;
					}
					fields[i] = rest.substr(0, tab);
					rest.remove_prefix((std::min)(rest.size(), tab + 1));
				}
				Clan clan;
				clan.tag = ok ? Tag(fields[0]) : std::string{};
				clan.name = ok ? Mailbox::Clean(fields[3].substr(0, MAX_CLAN_NAME)) : std::string{};
				const auto [ptr, ec] = ok ? std::from_chars(fields[1].data(), fields[1].data() + fields[1].size(), clan.leader) : std::from_chars_result{ nullptr, std::errc::invalid_argument };
				for (auto members = ok ? fields[2] : std::string_view{}; !members.empty();) {
					const auto comma = members.find(',');
					const auto word = members.substr(0, comma);
					std::uint64_t id = 0;
					if (const auto [p, e] = std::from_chars(word.data(), word.data() + word.size(), id); e == std::errc{} && id != 0 && !Of(id) &&
						std::ranges::find(clan.members, id) == clan.members.end() && clan.members.size() < MAX_CLAN_MEMBERS) {
						clan.members.push_back(id);
					}
					members.remove_prefix(comma == std::string_view::npos ? members.size() : comma + 1);
				}
				if (clan.tag.empty() || clan.name.empty() || ec != std::errc{} || clan.members.empty() || clans.size() >= MAX_CLANS ||
					std::ranges::any_of(clans, [&](const Clan& a_other) { return a_other.tag == clan.tag; })) {
					continue;
				}
				if (std::ranges::find(clan.members, clan.leader) == clan.members.end()) {
					clan.leader = clan.members.front();
				}
				clans.push_back(std::move(clan));
			}
			dirty = false;
		}

		[[nodiscard]] bool TakeDirty() { return std::exchange(dirty, false); }

	private:
		std::vector<Clan>                            clans;
		std::unordered_map<std::uint64_t, std::string> invites;  // who: the tag of the clan that invited them
		bool                                         dirty = false;
	};

	// ---- patch notes ---------------------------------------------------------------------------------------------------

	inline constexpr std::size_t MAX_NEWS_LINES = 8;

	// The news file's lines: blank ones and "#" comments left out, each cleaned (Mailbox::Clean), at most MAX_NEWS_LINES.
	[[nodiscard]] inline std::vector<std::string> NewsLines(std::string_view a_text)
	{
		std::vector<std::string> out;
		std::istringstream       in{ std::string{ a_text } };
		for (std::string line; out.size() < MAX_NEWS_LINES && std::getline(in, line);) {
			const auto clean = Mailbox::Clean(line);
			if (!clean.empty() && clean.front() != '#') {
				out.push_back(clean);
			}
		}
		return out;
	}
}

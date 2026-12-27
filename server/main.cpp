// Standalone dedicated server: F4MPServer.exe [--port N] [--max-players N] [--password X] [--friendly-fire] [--own-story] [--session-file PATH] [--ban-file PATH]
//                                              [--max-world-entries N] [--max-share N] [--loopback-only] [--allowed-addresses LIST]
// --allowed-addresses: the only addresses that may join, IPv4 addresses and ranges split by commas ("203.0.113.7,198.51.100.0/24";
// quoted if it has spaces; given twice, the lists add up; common/AddressAllowList.h). Without it every address may. This machine
// always may. The console changes it while the server runs (allow, disallow, allowed); the change lasts until it stops.
// --max-world-entries: how much each of the session's tables may hold (at most the default, 60000).
// --max-share: how much one player other than the host may add to each table this run (kills, pickups,
// doors, quest stages, loot and building alike; moved objects' places at most 512 whatever is given; of the building, 2 in 5
// at one settlement, 4000 by default). Both are for trying
// the limits (tools\soak.ps1 -Abuse).
// The session's rules, as the game's ini sets them when it hosts (dist/F4Multiplayer.ini): --no-revive (bRevive = false),
// --bleed-out (iBleedOutSeconds), --revive-seconds (fReviveSeconds), --revive-health (iReviveHealth), --max-revives
// (iMaxRevives), --revive-window (iReviveWindowMinutes), --revive-cooldown (iReviveCooldownSeconds), --revive-out-of-combat
// (bReviveOutOfCombat), --downed-crawl (bDownedCrawl), --no-group-restart (bGroupRestart = false), --slow-vats (bRealTimeVats = false), --group-vats SPEED
// (bGroupVatsSlowdown with fGroupVatsSpeed: while anyone is in VATS, every game runs at SPEED, 0.05 to under 1; off
// unless given), --share-guest-builds
// (bShareGuestBuilds; with no host game, every player is a guest), --no-container-gifts (bContainerGifts = false: a weapon
// or armor put in a container stays in its player's own copy of it; on unless given, and --container-gifts still says
// so), --no-shared-radio (bSharedRadio = false: every game plays its own radio), --save-on-down (bSaveOnDown),
// --npc-level average|highest|host|own (sNpcLevel: the level every game rolls leveled NPCs at, docs/SHARED-ROLLS.md),
// --legendary-difficulty average|host|own (sLegendaryDifficulty: whose difficulty's legendary chance they roll with;
// with no host game, host is the average), --safe-quests (sQuests = safe: with the story shared, more quests are shared,
// src/game/QuestFilter.h SAFE), --catch-up-xp PERCENT (iCatchUpXp: a player below the players' average level earns
// that much more kill XP per level behind, common/CatchUpXp.h; 10 unless given), --group-difficulty PERCENT
// (iGroupDifficulty: enemies that much tougher per player beyond the first, common/GroupDifficulty.h; 0 unless given),
// --per-player-loot (bPerPlayerLoot: every player loots chests, corpses and loose items on their own),
// --no-creature-kill-moves (bCreatureKillMoves off: no creature's kill move plays on a player).
// Fallout 4 Online (common/OnlineExtras.h): --leaderboard-file PATH (kills, caps, bounties and event wins kept between runs),
// --status-file PATH (a JSON file for the website, written every 10 s: who is online, the leaderboard's top, the next
// events), --boss-time WHEN and --raid-time WHEN (the daily world boss hour and the weekly raid, server time: "20:00",
// "daily 20:00", "sat 21:00", or "off"), --no-events (neither), --no-spawn-shield (no spawn protection: on by default here).
// --web-port N (TCP, off unless given; common/WebPort.h): GET /status answers the status file, POST /crash keeps a crash report
// the launcher sends in --reports-dir PATH (default: "crash-reports" beside where the server runs).
// --characters-file PATH (Fallout 4 Online, common/ServerCharacters.h): only characters made for this server join, kept in PATH.
// --ban-file: where the bans are kept, so they outlive the server; without it they last until it stops.
// While it runs, the console takes the host controls (Server::Console): help, players, kick <n>, ban <n>, bans,
// unban <n | ~alias | all>, password <text> (password - removes it), lock, unlock, allowed, allow <address | range | all> and
// disallow <n | address | range>. The answers go to the output, which names no player and masks addresses.

#include "OnlineExtras.h"
#include "OnlineServer.h"
#include "Protocol.h"
#include "Server.h"
#include "SessionLevel.h"
#include "WebPort.h"

#ifdef _WIN32
#	include <Windows.h>
#else
#	include <csignal>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <ctime>
#include <filesystem>
#include <format>
#include <optional>
#include <vector>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>

namespace
{
	std::atomic<bool> quit{ false };
	std::atomic<bool> stopped{ false };

#ifdef _WIN32
	BOOL WINAPI OnConsoleSignal(DWORD)
	{
		quit = true;
		// Closing the window ends the process as soon as this returns, so give main() time to
		// disconnect everyone cleanly (Windows allows about five seconds).
		for (int i = 0; i < 40 && !stopped; ++i) {
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
		}
		return TRUE;
	}
#else
	// Ctrl+C or a kill (SIGINT, SIGTERM): the process goes on until main() returns, so only
	// mark the end here; main() disconnects everyone and returns.
	void OnSignal(int)
	{
		quit = true;
	}
#endif

	// "HH:MM" (24-hour) as minutes after midnight.
	bool ParseClock(std::string_view a_str, std::optional<int>& a_out)
	{
		unsigned hours = 0, minutes = 0;
		const auto colon = a_str.find(':');
		if (colon == std::string_view::npos) {
			return false;
		}
		const auto h = a_str.substr(0, colon), m = a_str.substr(colon + 1);
		if (std::from_chars(h.data(), h.data() + h.size(), hours).ec != std::errc{} || std::from_chars(m.data(), m.data() + m.size(), minutes).ec != std::errc{} ||
			hours > 23 || minutes > 59 || m.size() != 2) {
			return false;
		}
		a_out = static_cast<int>(hours * 60 + minutes);
		return true;
	}

	// The next time the local clock reads a_minutes after midnight (at least a minute from now).
	std::chrono::system_clock::time_point NextLocal(int a_minutes)
	{
		const auto now = std::chrono::system_clock::now();
		const std::time_t t = std::chrono::system_clock::to_time_t(now);
		std::tm local{};
#ifdef _WIN32
		localtime_s(&local, &t);
#else
		localtime_r(&t, &local);
#endif
		local.tm_hour = a_minutes / 60;
		local.tm_min = a_minutes % 60;
		local.tm_sec = 0;
		local.tm_isdst = -1;
		auto at = std::chrono::system_clock::from_time_t(std::mktime(&local));
		if (at <= now + std::chrono::minutes(1)) {
			local.tm_mday += 1;
			local.tm_isdst = -1;
			at = std::chrono::system_clock::from_time_t(std::mktime(&local));
		}
		return at;
	}

	std::string FirstLine(std::string_view a_text)
	{
		auto line = a_text.substr(0, a_text.find('\n'));
		while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
			line.remove_suffix(1);
		}
		if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF && static_cast<unsigned char>(line[1]) == 0xBB && static_cast<unsigned char>(line[2]) == 0xBF) {
			line.remove_prefix(3);  // Notepad's byte order mark
		}
		return std::string{ line };
	}

	// The welcome file's lines, blank and "#" lines left out, at most 8.
	std::vector<std::string> WelcomeLines(std::string_view a_text)
	{
		std::vector<std::string> out;
		while (!a_text.empty() && out.size() < 8) {
			const auto end = a_text.find('\n');
			auto       line = FirstLine(a_text.substr(0, end));
			a_text = end == std::string_view::npos ? std::string_view{} : a_text.substr(end + 1);
			if (!line.empty() && line[0] != '#') {
				out.push_back(line.substr(0, Protocol::MAX_ONLINE_CHAT_LENGTH));
			}
		}
		return out;
	}

	// A copy of a_file in a_dir named by today's local date and time; only the newest a_kept of that file's copies stay.
	void BackUp(const std::string& a_file, const std::string& a_dir, unsigned a_kept)
	{
		namespace fs = std::filesystem;
		std::error_code error;
		const fs::path file{ a_file };
		if (!fs::exists(file, error)) {
			return;
		}
		fs::create_directories(a_dir, error);
		const std::time_t t = std::time(nullptr);
		std::tm           local{};
#ifdef _WIN32
		localtime_s(&local, &t);
#else
		localtime_r(&t, &local);
#endif
		char stamp[32]{};
		std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M", &local);
		const auto copy = fs::path{ a_dir } / (file.stem().string() + "-" + stamp + file.extension().string());
		fs::copy_file(file, copy, fs::copy_options::overwrite_existing, error);
		std::cout << (error ? "server: could not back up " : "server: backed up ") << file.filename().string() << std::endl;
		std::vector<fs::path> copies;
		for (const auto& entry : fs::directory_iterator{ a_dir, error }) {
			const auto name = entry.path().filename().string();
			if (name.starts_with(file.stem().string() + "-") && name.ends_with(file.extension().string())) {
				copies.push_back(entry.path());
			}
		}
		std::ranges::sort(copies);  // the stamp sorts by time
		for (std::size_t i = 0; i + a_kept < copies.size(); ++i) {
			fs::remove(copies[i], error);
		}
	}

	template <class T>
	bool ParseNumber(std::string_view a_str, T& a_out)
	{
		const auto [ptr, ec] = std::from_chars(a_str.data(), a_str.data() + a_str.size(), a_out);
		return ec == std::errc{} && ptr == a_str.data() + a_str.size();
	}
}

int main(int argc, char* argv[])
{
	Server::Options options;
	std::uint16_t   webPort = 0;
	std::string     reportsDir = "crash-reports";
	std::string     welcomeFile, adminPasswordFile, backupDir;
	std::optional<int> restartAt;  // minutes after local midnight
	unsigned        backupsKept = 7;
	options.sharedStory = true;  // as the game's own hosting (sStory = shared); --own-story for each player's own
	options.port = Protocol::DEFAULT_PORT;
	options.events = OnlineExtras::DefaultEvents();  // Fallout 4 Online: a world boss hour every evening, a raid on Saturdays
	options.onlineVersion = "0.4.9";
	options.spawnShield = true;  // and spawn protection (--no-spawn-shield: off)

	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		const bool             hasValue = i + 1 < argc;
		if (arg == "--port" && hasValue && ParseNumber(argv[i + 1], options.port)) {
			++i;
		} else if (arg == "--max-players" && hasValue && ParseNumber(argv[i + 1], options.maxPlayers)) {
			++i;
		} else if (arg == "--password" && hasValue) {
			options.password = argv[++i];
		} else if (arg == "--allowed-addresses" && hasValue) {
			// Given more than once, the lists add up.
			options.allowedAddresses += (options.allowedAddresses.empty() ? "" : ",") + std::string{ argv[++i] };
		} else if (arg == "--friendly-fire") {
			options.friendlyFire = true;
		} else if (arg == "--own-story") {
			options.sharedStory = false;
		} else if (arg == "--shared-story") {  // the default since 0.8.7, still accepted
			options.sharedStory = true;
		} else if (arg == "--no-revive") {
			options.rules.revive = false;
		} else if (arg == "--bleed-out" && hasValue && ParseNumber(argv[i + 1], options.rules.bleedOutSeconds)) {
			++i;
		} else if (float seconds = 0.0f; arg == "--revive-seconds" && hasValue && ParseNumber(argv[i + 1], seconds) && seconds > 0.0f && seconds < 1000.0f) {
			options.rules.helpTenths = static_cast<std::uint16_t>(seconds * 10.0f + 0.5f);
			++i;
		} else if (unsigned health = 0; arg == "--revive-health" && hasValue && ParseNumber(argv[i + 1], health) && health <= 100) {
			options.rules.reviveHealth = static_cast<std::uint8_t>(health);
			++i;
		} else if (unsigned revives = 0; arg == "--max-revives" && hasValue && ParseNumber(argv[i + 1], revives) && revives <= 255) {
			options.rules.maxRevives = static_cast<std::uint8_t>(revives);
			++i;
		} else if (arg == "--revive-window" && hasValue && ParseNumber(argv[i + 1], options.rules.reviveWindowMinutes)) {
			++i;
		} else if (arg == "--revive-cooldown" && hasValue && ParseNumber(argv[i + 1], options.rules.downCooldownSeconds)) {
			++i;
		} else if (arg == "--revive-out-of-combat") {
			options.rules.reviveOutsideCombat = true;
		} else if (arg == "--downed-crawl") {
			options.rules.downedCrawl = true;
		} else if (arg == "--no-group-restart") {
			options.rules.groupRestart = false;
		} else if (arg == "--slow-vats") {
			options.rules.realTimeVats = false;
		} else if (float speed = 0.0f; arg == "--group-vats" && hasValue && ParseNumber(argv[i + 1], speed) && speed >= Protocol::MIN_GROUP_VATS_SPEED && speed < 1.0f) {
			options.groupVatsSpeed = speed;
			++i;
		} else if (arg == "--share-guest-builds") {
			options.rules.shareGuestBuilds = true;
		} else if (arg == "--container-gifts") {
			options.rules.containerGifts = true;  // the default since 0.30.0
		} else if (arg == "--no-container-gifts") {
			options.rules.containerGifts = false;
		} else if (arg == "--no-shared-radio") {
			options.sharedRadio = false;
		} else if (arg == "--save-on-down") {
			options.rules.saveOnDown = true;
		} else if (arg == "--per-player-loot") {
			options.rules.perPlayerLoot = true;
		} else if (arg == "--no-creature-kill-moves") {
			options.rules.creatureKillMoves = false;
		} else if (const auto rule = hasValue ? SessionLevel::Parse(argv[i + 1]) : std::nullopt; arg == "--npc-level" && rule) {
			options.rules.npcLevel = *rule;
			++i;
		} else if (const auto legendary = hasValue ? SessionLevel::ParseLegendary(argv[i + 1]) : std::nullopt; arg == "--legendary-difficulty" && legendary) {
			options.rules.legendary = *legendary;
			++i;
		} else if (arg == "--safe-quests") {
			options.rules.quests = Protocol::QuestRule::kSafe;
		} else if (unsigned percent = 0; arg == "--catch-up-xp" && hasValue && ParseNumber(argv[i + 1], percent) && percent <= Protocol::SessionRules::MAX_CATCH_UP_XP) {
			options.rules.catchUpXp = static_cast<std::uint8_t>(percent);
			++i;
		} else if (unsigned groupPercent = 0; arg == "--group-difficulty" && hasValue && ParseNumber(argv[i + 1], groupPercent) && groupPercent <= Protocol::SessionRules::MAX_GROUP_DIFFICULTY) {
			options.rules.groupDifficulty = static_cast<std::uint8_t>(groupPercent);
			++i;
		} else if (arg == "--leaderboard-file" && hasValue) {
			options.leaderboardFile = argv[++i];
		} else if (arg == "--news-file" && hasValue) {
			options.newsFile = argv[++i];  // Fallout 4 Online: patch notes
		} else if (arg == "--clans-file" && hasValue) {
			options.clansFile = argv[++i];  // Fallout 4 Online: clans
		} else if (arg == "--mail-file" && hasValue) {
			options.mailFile = argv[++i];  // Fallout 4 Online: notes left for players
		} else if (arg == "--daily-file" && hasValue) {
			options.dailyFile = argv[++i];  // Fallout 4 Online: daily login rewards
		} else if (arg == "--status-file" && hasValue) {
			options.statusFile = argv[++i];
		} else if (arg == "--web-port" && hasValue && ParseNumber(argv[i + 1], webPort)) {
			++i;
		} else if (arg == "--reports-dir" && hasValue) {
			reportsDir = argv[++i];
		} else if (arg == "--no-spawn-shield") {
			options.spawnShield = false;
		} else if (arg == "--no-events") {
			options.events.clear();
		} else if ((arg == "--boss-time" || arg == "--raid-time") && hasValue) {
			const std::string_view name = arg == "--boss-time" ? "World boss" : "Weekly raid";
			const auto it = std::ranges::find_if(options.events, [&](const OnlineExtras::EventDef& a_def) { return a_def.name == name; });
			if (std::string_view{ argv[i + 1] } == "off") {
				if (it != options.events.end()) {
					options.events.erase(it);
				}
			} else if (it == options.events.end() || !OnlineExtras::ParseWhen(argv[i + 1], *it)) {
				std::cerr << "F4MPServer: " << arg << " takes a time like 20:00, daily 20:00, sat 21:00 or off\n";
				return 2;
			}
		} else if (arg == "--welcome-file" && hasValue) {
			// Fallout 4 Online: a public 24/7 server (common/OnlineServer.h). Each line of the file is said to a joiner.
			welcomeFile = argv[++i];
		} else if (arg == "--server-clock") {
			options.serverClock = true;
		} else if (arg == "--time-scale" && hasValue && ParseNumber(argv[i + 1], options.timeScale)) {
			++i;
		} else if (arg == "--pvp") {
			options.pvp = true;
		} else if (arg == "--loot-turns") {
			options.lootTurns = true;
		} else if (arg == "--reset-dead") {
			options.resetDeadOnStart = true;
		} else if (arg == "--mod-rules" && hasValue) {
			const std::string path = argv[++i];
			options.modRules = ModRules::Parse(OnlineServer::ReadFile(path).value_or(""));
			if (options.modRules.Empty()) {
				std::cerr << "--mod-rules: no rules read from " << path << "\n";
				return 1;
			}
		} else if (arg == "--companions-file" && hasValue) {
			options.companionsFile = argv[++i];
		} else if (arg == "--characters-file" && hasValue) {
			// Fallout 4 Online: only characters made for this server join (common/ServerCharacters.h).
			options.charactersFile = argv[++i];
		} else if (std::uint32_t fallSeconds = 0; arg == "--companion-fall" && hasValue && ParseNumber(argv[i + 1], fallSeconds)) {
			options.companionFallAfter = std::chrono::seconds(fallSeconds);  // Fallout 4 Online: a follower down this long is lost
			++i;
		} else if (arg == "--karma-file" && hasValue) {
			options.karmaFile = argv[++i];  // Fallout 4 Online: witnesses, word of mouth and followers' loyalty
		} else if (arg == "--events-file" && hasValue) {
			options.eventsFile = argv[++i];
		} else if (arg == "--admin-password-file" && hasValue) {
			adminPasswordFile = argv[++i];
		} else if (arg == "--admins-file" && hasValue) {
			options.adminsFile = argv[++i];
		} else if (arg == "--bots-file" && hasValue) {
			options.botsFile = argv[++i];
		} else if (arg == "--looks-file" && hasValue) {
			options.looksFile = argv[++i];
		} else if (arg == "--restart-at" && hasValue && ParseClock(argv[i + 1], restartAt)) {
			++i;
		} else if (arg == "--backup-dir" && hasValue) {
			backupDir = argv[++i];
		} else if (arg == "--backups" && hasValue && ParseNumber(argv[i + 1], backupsKept) && backupsKept > 0) {
			++i;
		} else if (arg == "--ban-file" && hasValue) {
			options.banFile = argv[++i];
		} else if (arg == "--session-file" && hasValue) {
			options.sessionFile = argv[++i];
		} else if (arg == "--loopback-only") {
			// This machine only (tests and soaks): nothing from outside can reach it, and Windows asks nothing.
			options.udpLoopbackOnly = true;
		} else if (arg == "--max-world-entries" && hasValue && ParseNumber(argv[i + 1], options.maxWorldEntries)) {
			++i;
		} else if (std::size_t share = 0; arg == "--max-share" && hasValue && ParseNumber(argv[i + 1], share)) {
			options.maxWorldEntriesPerPlayer = options.maxContainerChangesPerPlayer = options.maxWorkshopItemsPerPlayer = options.maxObjectPlacesPerPlayer = share;
			options.maxWorkshopItemsPerSettlement = Server::Options::SettlementShareOf(share);
			++i;
		} else {
			std::cerr << "usage: F4MPServer [--port N] [--max-players N] [--password X] [--friendly-fire] [--own-story] [--session-file PATH] [--ban-file PATH] [--loopback-only] [--max-world-entries N] [--max-share N]\n"
						 "                  [--no-revive] [--bleed-out SECONDS] [--revive-seconds SECONDS] [--revive-health PERCENT] [--max-revives N]\n"
						 "                  [--revive-window MINUTES] [--revive-cooldown SECONDS] [--revive-out-of-combat] [--downed-crawl] [--no-group-restart] [--slow-vats] [--group-vats SPEED]\n"
						 "                  [--share-guest-builds] [--container-gifts] [--no-shared-radio] [--save-on-down] [--npc-level RULE] [--legendary-difficulty RULE] [--safe-quests]\n"
						 "                  [--catch-up-xp PERCENT] [--group-difficulty PERCENT] [--per-player-loot] [--no-creature-kill-moves] [--allowed-addresses LIST]\n"
						 "                  [--leaderboard-file PATH] [--status-file PATH] [--boss-time WHEN] [--raid-time WHEN] [--no-events] [--no-spawn-shield] [--web-port N] [--reports-dir PATH]\n"
						 "                  [--welcome-file PATH] [--server-clock] [--time-scale N] [--reset-dead] [--loot-turns] [--pvp] [--companions-file PATH] [--companion-fall SECONDS] [--karma-file PATH] [--daily-file PATH] [--mail-file PATH] [--clans-file PATH] [--news-file PATH] [--mod-rules PATH] [--events-file PATH]\n"
						 "                  [--characters-file PATH]\n"
						 "                  [--admin-password-file PATH] [--admins-file PATH] [--bots-file PATH] [--looks-file PATH] [--restart-at HH:MM] [--backup-dir DIR] [--backups N]\n";
			return 2;
		}
	}

	// Fallout 4 Online: the welcome's lines and the admin password, read once; the session backed up before it is loaded.
	if (!welcomeFile.empty()) {
		if (const auto text = OnlineServer::ReadFile(welcomeFile)) {
			options.welcomeLines = WelcomeLines(*text);
		} else {
			std::cout << "server: no welcome file to read; nobody is welcomed in chat" << std::endl;
		}
	}
	if (!adminPasswordFile.empty()) {
		if (const auto text = OnlineServer::ReadFile(adminPasswordFile)) {
			options.adminPassword = FirstLine(*text);
		}
		if (options.adminPassword.size() < 6) {
			options.adminPassword.clear();
			std::cout << "server: the admin password file has no password of 6 or more characters; nobody can log in as an admin" << std::endl;
		}
	}
	if (!backupDir.empty() && !options.sessionFile.empty()) {
		BackUp(options.sessionFile, backupDir, backupsKept);
		if (!options.banFile.empty()) {
			BackUp(options.banFile, backupDir, backupsKept);
		}
		if (!options.charactersFile.empty()) {
			BackUp(options.charactersFile, backupDir, backupsKept);
		}
		if (!options.companionsFile.empty()) {
			BackUp(options.companionsFile, backupDir, backupsKept);
		}
		if (!options.karmaFile.empty()) {
			BackUp(options.karmaFile, backupDir, backupsKept);  // Fallout 4 Online: who saw what, followers' loyalty
		}
		if (!options.dailyFile.empty()) {
			BackUp(options.dailyFile, backupDir, backupsKept);  // Fallout 4 Online: login streaks
		}
		if (!options.mailFile.empty()) {
			BackUp(options.mailFile, backupDir, backupsKept);  // Fallout 4 Online: notes waiting
		}
		if (!options.clansFile.empty()) {
			BackUp(options.clansFile, backupDir, backupsKept);  // Fallout 4 Online: clans
		}
	}

	Server server{ [](std::string_view a_line) {
		std::cout << a_line << std::endl;
	} };

	if (!server.Start(options)) {
		return 1;
	}

	// Fallout 4 Online: the status file and crash reports over TCP, when asked for. The game server runs without it.
	WebPort::Server web{ [](std::string_view a_line) { std::cout << a_line << std::endl; }, options.statusFile, reportsDir };
	if (webPort != 0) {
		web.Start(webPort);
	}

#ifdef _WIN32
	SetConsoleCtrlHandler(OnConsoleSignal, TRUE);
#else
	std::signal(SIGINT, OnSignal);
	std::signal(SIGTERM, OnSignal);
#endif
	std::cout << "Press Ctrl+C to stop. Type help for the host controls (kick, ban, unban, password, lock)." << std::endl;

	// The console's lines go to the server thread. Detached: getline blocks until a line or the end of the input (none
	// when started without a console), and the process ends without waiting for it.
	std::thread{ [&server] {
		for (std::string line; !quit && std::getline(std::cin, line) && !quit;) {
			server.Console(line);
		}
	} }.detach();

	// Fallout 4 Online (--restart-at): once a day at that local time the server warns everyone in chat, then stops; the script
	// that runs it starts it again (and with --reset-dead, the dead are back).
	std::optional<std::chrono::system_clock::time_point> restartTime;
	if (restartAt) {
		restartTime = NextLocal(*restartAt);
		std::cout << "server: a daily restart is set" << std::endl;
	}
	int warned = 0;  // the warnings said so far (10, 5 and 1 minutes)
	while (!quit) {
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
		if (!restartTime) {
			continue;
		}
		const auto left = *restartTime - std::chrono::system_clock::now();
		constexpr std::array WARN_AT{ 10, 5, 1 };
		while (warned < static_cast<int>(WARN_AT.size()) && left <= std::chrono::minutes(WARN_AT[warned])) {
			const int minutes = WARN_AT[warned++];
			if (left > std::chrono::minutes(minutes) - std::chrono::seconds(30)) {
				server.Console(std::format("say The server restarts in {} minute{} (the daily reset: dead enemies come back). You'll be reconnected.", minutes, minutes == 1 ? "" : "s"));
			}
		}
		if (left <= std::chrono::seconds(0)) {
			server.Console("say The server is restarting now. Back in a moment.");
			std::this_thread::sleep_for(std::chrono::seconds(2));
			std::cout << "server: the daily restart" << std::endl;
			break;
		}
	}

	web.Stop();
	server.Stop();
	stopped = true;
	return 0;
}

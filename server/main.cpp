// Standalone dedicated server: F4MPServer.exe [--port N] [--max-players N] [--password X] [--friendly-fire] [--own-story] [--session-file PATH] [--ban-file PATH]
//                                              [--max-world-entries N] [--max-share N] [--loopback-only] [--allowed-addresses LIST]
// --allowed-addresses: the only addresses that may join, IPv4 addresses and ranges split by commas ("203.0.113.7,198.51.100.0/24";
// quoted if it has spaces; given twice, the lists add up; common/AddressAllowList.h). Without it every address may. This machine
// always may. The console changes it while the server runs (allow, disallow, allowed); the change lasts until it stops.
// --max-world-entries: how much each of the session's tables may hold (at most the default, 60000).
// --max-share: how much one player other than the host may add to each table this run (kills, pickups,
// doors, quest stages, loot and building alike; moved objects' places at most 512 whatever is given). Both are for trying
// the limits (tools\soak.ps1 -Abuse).
// The session's rules, as the game's ini sets them when it hosts (dist/F4Multiplayer.ini): --no-revive (bRevive = false),
// --bleed-out (iBleedOutSeconds), --revive-seconds (fReviveSeconds), --revive-health (iReviveHealth), --max-revives
// (iMaxRevives), --revive-window (iReviveWindowMinutes), --revive-cooldown (iReviveCooldownSeconds), --revive-out-of-combat
// (bReviveOutOfCombat), --downed-crawl (bDownedCrawl), --slow-vats (bRealTimeVats = false), --group-vats SPEED
// (bGroupVatsSlowdown with fGroupVatsSpeed: while anyone is in VATS, every game runs at SPEED, 0.05 to under 1; off
// unless given), --share-guest-builds
// (bShareGuestBuilds; with no host game, every player is a guest), --container-gifts
// (bContainerGifts: a weapon or armor put in a container is given to whoever takes it first), --save-on-down (bSaveOnDown),
// --npc-level average|highest|host|own (sNpcLevel: the level every game rolls leveled NPCs at, docs/SHARED-ROLLS.md),
// --legendary-difficulty average|host|own (sLegendaryDifficulty: whose difficulty's legendary chance they roll with;
// with no host game, host is the average), --safe-quests (sQuests = safe: with the story shared, more quests are shared,
// src/game/QuestFilter.h SAFE), --catch-up-xp PERCENT (iCatchUpXp: a player below the players' average level earns
// that much more kill XP per level behind, common/CatchUpXp.h; 10 unless given), --group-difficulty PERCENT
// (iGroupDifficulty: enemies that much tougher per player beyond the first, common/GroupDifficulty.h; 0 unless given),
// --per-player-loot (bPerPlayerLoot: every player loots chests, corpses and loose items on their own).
// Fallout 4 Online (common/OnlineExtras.h): --leaderboard-file PATH (kills, caps, bounties and event wins kept between runs),
// --status-file PATH (a JSON file for the website, written every 10 s: who is online, the leaderboard's top, the next
// events), --boss-time WHEN and --raid-time WHEN (the daily world boss hour and the weekly raid, server time: "20:00",
// "daily 20:00", "sat 21:00", or "off"), --no-events (neither), --no-spawn-shield (no spawn protection: on by default here).
// --web-port N (TCP, off unless given; common/WebPort.h): GET /status answers the status file, POST /crash keeps a crash report
// the launcher sends in --reports-dir PATH (default: "crash-reports" beside where the server runs).
// --ban-file: where the bans are kept, so they outlive the server; without it they last until it stops.
// While it runs, the console takes the host controls (Server::Console): help, players, kick <n>, ban <n>, bans,
// unban <n | ~alias | all>, password <text> (password - removes it), lock, unlock, allowed, allow <address | range | all> and
// disallow <n | address | range>. The answers go to the output, which names no player and masks addresses.

#include "OnlineExtras.h"
#include "Protocol.h"
#include "Server.h"
#include "SessionLevel.h"
#include "WebPort.h"

#ifdef _WIN32
#	include <Windows.h>
#else
#	include <csignal>
#endif

#include <atomic>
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
	options.sharedStory = true;  // as the game's own hosting (sStory = shared); --own-story for each player's own
	options.port = Protocol::DEFAULT_PORT;
	options.events = OnlineExtras::DefaultEvents();  // Fallout 4 Online: a world boss hour every evening, a raid on Saturdays
	options.onlineVersion = "0.4.7";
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
		} else if (arg == "--slow-vats") {
			options.rules.realTimeVats = false;
		} else if (float speed = 0.0f; arg == "--group-vats" && hasValue && ParseNumber(argv[i + 1], speed) && speed >= Protocol::MIN_GROUP_VATS_SPEED && speed < 1.0f) {
			options.groupVatsSpeed = speed;
			++i;
		} else if (arg == "--share-guest-builds") {
			options.rules.shareGuestBuilds = true;
		} else if (arg == "--container-gifts") {
			options.rules.containerGifts = true;
		} else if (arg == "--save-on-down") {
			options.rules.saveOnDown = true;
		} else if (arg == "--per-player-loot") {
			options.rules.perPlayerLoot = true;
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
		} else if (unsigned percent = 0; arg == "--group-difficulty" && hasValue && ParseNumber(argv[i + 1], percent) && percent <= Protocol::SessionRules::MAX_GROUP_DIFFICULTY) {
			options.rules.groupDifficulty = static_cast<std::uint8_t>(percent);
			++i;
		} else if (arg == "--leaderboard-file" && hasValue) {
			options.leaderboardFile = argv[++i];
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
			++i;
		} else {
			std::cerr << "usage: F4MPServer [--port N] [--max-players N] [--password X] [--friendly-fire] [--own-story] [--session-file PATH] [--ban-file PATH] [--loopback-only] [--max-world-entries N] [--max-share N]\n"
						 "                  [--no-revive] [--bleed-out SECONDS] [--revive-seconds SECONDS] [--revive-health PERCENT] [--max-revives N]\n"
						 "                  [--revive-window MINUTES] [--revive-cooldown SECONDS] [--revive-out-of-combat] [--downed-crawl] [--slow-vats] [--group-vats SPEED]\n"
						 "                  [--share-guest-builds] [--container-gifts] [--save-on-down] [--npc-level RULE] [--legendary-difficulty RULE] [--safe-quests]\n"
						 "                  [--catch-up-xp PERCENT] [--group-difficulty PERCENT] [--per-player-loot] [--allowed-addresses LIST]\n"
						 "                  [--leaderboard-file PATH] [--status-file PATH] [--boss-time WHEN] [--raid-time WHEN] [--no-events] [--no-spawn-shield] [--web-port N] [--reports-dir PATH]\n";
			return 2;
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

	while (!quit) {
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
	}

	web.Stop();
	server.Stop();
	stopped = true;
	return 0;
}

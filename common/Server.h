#pragma once

#include "ModRules.h"
#include "OnlineExtras.h"
#include "Protocol.h"
#include "SessionBack.h"
#include "Transport.h"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

// The session server: relays player state and keeps the shared world state (kills, loot, doors,
// quests, NPC ownership). Runs on its own thread; used by the standalone F4MPServer.exe and by
// the game plugin when a player hosts.
class Server
{
public:
	struct Options
	{
		std::uint16_t port = 7779;
		std::size_t   maxPlayers = 4;
		std::size_t   seats = 0;  // connections are made for this many at least, so the host can raise maxPlayers as the session runs
		[[nodiscard]] std::size_t Seats() const { return maxPlayers < seats ? seats : maxPlayers; }
		std::string   password;  // empty = no password

		// The only source addresses that may connect over UDP, as the setting is written (common/AddressAllowList.h: IPv4
		// addresses and CIDR ranges, split by commas or spaces). Empty = every address. This machine is always let in,
		// and Steam connections don't come through it. Start refuses a list that names entries but none it can read.
		std::string allowedAddresses;

		// A joiner who comes by address (over a UDP connection from another machine: ServerTransport::Source) waits
		// until the host's own game lets them in (HostAction::kAdmit), is turned away (kRefuse) or it takes too long.
		// Steam friends, the host's own game and anyone returning to the session are never asked about. Off on a
		// dedicated server, which has no host.
		bool approveJoins = false;

		// Accept UDP connections only from this machine (the host's own game), e.g. when friends
		// connect through Steam instead.
		bool udpLoopbackOnly = false;

		// The Hello::identity of the game this server runs in (0: none, a dedicated server). That game, connecting from
		// this machine and showing this run's host token (HostToken), is the host: its clock is the session's, and an NPC
		// it finds already dead in its save is dead for everyone. Any other connection from this machine (a bot, a tunnel
		// to another PC) is an ordinary player, and any other hello with this identity, from anywhere, is refused.
		std::uint64_t hostIdentity = 0;

		// Players can hurt each other (their hits on each other's stand-ins are passed on).
		bool friendlyFire = false;

		// Main story and faction quest progress is shared too, not just side quests (each
		// player's game decides what to apply; this only tells them the host's choice).
		bool sharedStory = false;

		// The host's rules for everyone (revive, real-time VATS and menus), sent with each welcome.
		Protocol::SessionRules rules;

		// The host's group VATS speed (bGroupVatsSlowdown, fGroupVatsSpeed; common/TimeScaleBook.h GroupSpeed): while anyone
		// is in VATS, every game runs at this time multiplier. 0: off (the default), each game keeps its own time. Sent in
		// kTimeScales, not the welcome, so the welcome's bytes stay as they are.
		float groupVatsSpeed = 0.0f;

		// The players on the same radio station hear the same (common/RadioBook.h). Off: nobody leads a station, so every game plays
		// its own, as without the mod.
		bool sharedRadio = true;

		// Container changes one player may author in a session: one client cannot fill the shared table
		// (60,000) on its own. Held per player ID and, for the server's run, per budget (a reconnect with a
		// made-up identity doesn't renew it). Tests lower it.
		std::size_t maxContainerChangesPerPlayer = 30000;

		// The size of each of the session's shared tables (deaths, container changes, pickups, door
		// states, quest stages); at most, and by default, Protocol::MAX_WORLD_STATE_ACTORS. Tests lower it.
		std::size_t maxWorldEntries = 60000;

		// What one player's game may add to each of those tables (container changes: the setting above)
		// and to the settlements' built objects in one server run (until the host quits). The host's own
		// game has no limit. Generous: a player picks up and kills a few hundred things an hour.
		std::size_t maxWorldEntriesPerPlayer = 15000;
		std::size_t maxWorkshopItemsPerPlayer = 10000;
		// Of those, what one player's game may keep at one settlement (its workbench): every other game places a copy of each
		// piece there, in one place. Room for a very big settlement (a few thousand pieces); the host's own game has no limit.
		// --max-share scales it with the share (SettlementShareOf).
		std::size_t maxWorkshopItemsPerSettlement = 4000;
		// What a player's share of built objects gives them at one settlement: the same part of it as the defaults (4000 of
		// 10000), and room for one piece at least.
		[[nodiscard]] static constexpr std::size_t SettlementShareOf(std::size_t a_share)
		{
			const std::size_t part = a_share / 5 * 2 + a_share % 5 * 2 / 5;
			return part > 0 ? part : 1;
		}
		// Objects one player's game may give a kept place to (ObjectMovers::Places) in one server run. Well under its
		// 2048 (MAX_PLACES): a full Places forgets the place kept longest, so a joiner's made-up objects can't push out
		// the host's places. Held to at most a quarter of maxObjectPlaces (512) whatever is set (--max-share sets it with
		// the other shares).
		std::size_t maxObjectPlacesPerPlayer = 512;
		// How many objects' places the session keeps; at most, and by default, ObjectMovers::MAX_PLACES. Tests lower it.
		std::size_t maxObjectPlaces = 2048;

		// A player asking for the world state again (a reload, a rejoin) has a bucket of three, refilled
		// one per this. Past it, theirs is sent when the bucket refills. Tests shorten it.
		std::chrono::milliseconds worldStateRefill{ 10000 };

		// The others are told a player loaded a save (kPlayerReloaded) at most this often: each time, every game sends its
		// radiant runs going again. One asked for sooner goes when the time is up. Tests shorten it.
		std::chrono::milliseconds reloadToldEvery{ 2000 };

		// A player's face goes to the others at most this often (each change makes a new base form in
		// every game); the latest one follows when the time is up. Tests shorten it.
		std::chrono::milliseconds faceInterval{ 5000 };

		// A player who hurt an NPC, or tried to take it over, within this long is believed about killing it while
		// another player's game runs it (the takeover is refused for 5 s after one, and a kill in that time used to
		// be lost). Tests shorten it.
		std::chrono::milliseconds deathGrace{ 10000 };

		// A player who hits or talks to an NPC another player's game runs takes it over, unless it changed hands, or
		// its runner claimed it again (their game does with each hit of theirs on it, and every 2 s while they talk to
		// it), within this long: two players shooting one raider leave it with whoever hit it first, as long as they
		// keep hitting it, instead of trading it every few seconds and restarting its AI each time. Tests shorten it.
		std::chrono::milliseconds takeoverCooldown{ 5000 };

		// The host's game offering to run an NPC the session has dead brings it back for everyone (its cell reset:
		// the raiders of a camp cleared days ago). Believed only once this long has passed since the host's game
		// last asked for the session's world, and since the death: before that, its game may still have it alive
		// from a save older than the kill, or not have heard of the kill yet. Tests shorten it.
		std::chrono::milliseconds aliveAgainGrace{ 10000 };

		// A joiner's game that has an NPC alive which the session has dead (it offered to run it, hit it, or the NPC hit a
		// stand-in there: its cell reset in that game alone) is told the death again, so it kills its copy: first once
		// it has reported about the NPC for aliveAgainGrace (the host's game, walking in beside it, is given that long to
		// bring the NPC back for everyone instead), then at most this often for each NPC. Tests shorten it.
		std::chrono::milliseconds remindDeadEvery{ 5000 };

		// Plugins that may differ between players (texture, sound or UI mods): left out of what a joiner is
		// told differs. (Since protocol 36 any load order is let in and translated; a hello without a plugin
		// list still needs the session's, once these are left out.)
		std::vector<std::string> ignoredPlugins;

		// Where the session's world is saved (and loaded from at start), so it survives the host
		// quitting. Empty = not saved.
		std::string sessionFile;
		// Off: sessionFile is neither read nor written, until the host turns it on as the session runs (Protocol::LiveRules).
		// Turned on, what the server holds is saved at once, and a session kept there from before is set aside first
		// (SessionFile::SetEarlierAside). Turned off, the file stays as it was last saved.
		bool saveSession = true;

		// The session just went back with the host's save (common/SessionBack.h): the quest stages (quest, stage) it had and has no
		// more. A friend whose game stayed up sends the stages of its last minute again as it is let back in; one of these from
		// them in the first moments (UNDONE_FOR) is no news and must not push the quest forward again.
		std::set<std::pair<std::uint32_t, std::uint32_t>> undoneStages;

		// How often the session file is checked for changes to write. Tests shorten it.
		std::chrono::milliseconds saveInterval{ 15000 };

		// Where the host's bans are kept (common/BanList.h), read at start and written at each change, so a ban outlives
		// the server. Empty = bans last until the server stops.
		std::string banFile;

		// Fallout 4 Online (common/OnlineExtras.h). The leaderboard's file (kills, caps, bounties, event wins by player;
		// empty: kept for this run only), the status file for the website (written every 10 s; empty: none), the scheduled
		// events (none unless given: the dedicated server gives OnlineExtras::DefaultEvents), and the version the status
		// file names.
		std::string                         leaderboardFile;
		// Daily login rewards (common/OnlineSocial.h): who logged in on which day, for their streaks. Empty: no rewards.
		std::string                         dailyFile;
		// The mailbox (common/OnlineSocial.h): notes left for players, read to them when they next join. Empty: none.
		std::string                         mailFile;
		// Clans (common/OnlineSocial.h): tags, leaders and members by game identity. Empty: no clans.
		std::string                         clansFile;
		// Patch notes (common/OnlineSocial.h): read afresh at each join and !news. Empty: none.
		std::string                         newsFile;
		std::string                         statusFile;
		std::vector<OnlineExtras::EventDef> events;
		std::string                         onlineVersion;
		// Spawn protection (OnlineExtras::Shield): a player who joins can't be hurt by other players for a while. Off unless
		// given (the dedicated server turns it on).
		bool spawnShield = false;
		// ---- Fallout 4 Online: a public 24/7 server (common/OnlineServer.h) ----
		// Lines said in chat (as "Server") to each player as they join: the rules, the keys, the Discord. Empty = none.
		std::vector<std::string> welcomeLines;
		// The server keeps the session's time of day itself, moving at the game's own speed (timeScale game seconds a real
		// second), whoever is in, instead of following the player here longest. Weather still follows that player.
		bool  serverClock = false;
		float timeScale = 20.0f;
		// At start, every NPC the saved session has dead is alive again (their areas fill again as each game resets them),
		// and a companion held for someone whose companion died is free again.
		bool resetDeadOnStart = false;
		// Companions (and Dogmeat) stay with the first player to recruit them, even while that player is away and across
		// restarts, until they let them go (or the companion died and a reset came). Kept in this file. Empty = upstream's
		// rule (held 5 minutes for a player who left).
		std::string companionsFile;
		// Mods a joiner must have and may have (common/ModRules.h; --mod-rules FILE). Empty = any, as upstream.
		ModRules::Rules modRules;
		// A companion that dies, or lies down this long (not helped up), while someone's is lost to them for good: they can
		// never recruit them again, and nobody can until the daily reset. 0 = off (a death alone does nothing special).
		// Needs companionsFile.
		std::chrono::seconds companionFallAfter{ 0 };
		// Fallout 4 Online karma (common/KarmaBook.h): what people saw players do and told others, and followers' loyalty
		// (they quit on a player who runs from them or, if good-natured, who does evil), kept in this file. Empty = off.
		std::string karmaFile;
		// Players joining and leaving, one line each ("<time> join|leave <name> <online>/<max>"), for the Discord bridge
		// (tools/home-server/discord-bridge.ps1). Empty = none.
		std::string eventsFile;
		// Admins: "/login <password>" in chat with this password makes that game an admin for good (kept in adminsFile by its
		// hello identity). Admins use /kick, /ban, /mute, /unmute, /say and /players in chat. Empty password = no admins.
		std::string adminPassword;
		std::string adminsFile;
		// Bot players (bot/main.cpp --follow): the identities, one a line in hex, of the programs the server's keeper runs as
		// players. A bot is in the session as anyone is, but it is no one's measure: its level and its game's difficulty stay
		// out of the session's NPC level and legendary chance (a level 1 bot beside a level 20 player halved the level
		// their enemies were built at), and it is not on the leaderboard or in an event's score. Read once, at the start.
		std::string botsFile;
		// The looks this server's keeper approves for stand-ins beside the two settlers (common/ApprovedLooks.h): a file
		// of "Plugin.esp|00ABCD" lines, each an NPC of a mod every player here has. Each game that joins is told those
		// the session's plugins can name, and places a friend (a bot player) who asks for one as it. Read once, at the start.
		std::string looksFile;
		// Players near a body take turns looting it, one stack each (common/LootTurns.h). Needs games that know the refusal's
		// kTurn reason (Fallout 4 Online 0.4.8 and later).
		bool lootTurns = false;
		// Fair PvP (common/PvpRules.h): players hurt each other only when both turned it on (!pvp on), with chip damage until
		// the other fights back, and a knock-down of someone who never did makes the attacker wanted. Games are told friendly
		// fire is on (so they report hits on players); the server judges each one.
		bool pvp = false;
		// Characters made for this server (common/ServerCharacters.h): every player plays a character that was new when it
		// first came here, and one played somewhere else since is refused. Kept in this file. Empty = any character joins.
		std::string charactersFile;
	};

	// The refusal of a hello with Options::hostIdentity that isn't the host's own game (no host token, or not from this
	// machine): another game sharing that player.id file, which makes a new one once the file is gone.
	static constexpr std::string_view HOST_IDENTITY_REFUSAL = "This game has the host's identity: on this PC, delete F4Multiplayer_player.id and join again";
	// The refusal of a hello over Steam whose identity the session keeps for another Steam account (common/IdentityBinding.h):
	// a player.id file copied from another player's PC, or one that two accounts on one PC shared up to 0.35 (each has its own
	// since: src/net/IdentityFile.h). Their game makes a new one once it is gone.
	static constexpr std::string_view ACCOUNT_IDENTITY_REFUSAL =
		"This game's player identity belongs to another Steam account in this session: on this PC, delete F4Multiplayer_player.id and join again";

	using LogFn = std::function<void(std::string_view)>;

	explicit Server(LogFn a_log);
	~Server();

	Server(const Server&) = delete;
	Server& operator=(const Server&) = delete;

	// Binds the UDP port and starts the server thread. Players can also arrive through any extra
	// transports (e.g. Steam). Returns false if the port can't be bound.
	bool Start(const Options& a_options, std::vector<std::unique_ptr<ServerTransport>> a_extraTransports = {});
	// Stops the server thread; the session file is written first.
	void Stop();

	// The host's token for this run (Options::hostIdentity set): Protocol::PROOF_SIZE random bytes made by Start, which the
	// host's own game, in this process, puts in its hello's proof to its own server over this machine's loopback. Empty on
	// a dedicated server or before Start. Set before the server thread starts, read-only while it runs. Never logged.
	[[nodiscard]] std::span<const std::uint8_t> HostToken() const;

	// Writes the session file on the server thread's next tick, changed or not (the host's game is saving:
	// the file is then never older than the host's save). Any thread.
	void RequestSave() { saveRequested = true; }

	// The host's game is saving: a copy of the session as it stands goes beside its file under the save's own key
	// (common/SessionBack.h), written on the server thread once it has read the host's game's a_after-th kRequestHostInfo of its
	// connection. Their game sends that one behind its last moves, so they are in the copy. Any thread.
	struct CopyRequest
	{
		std::filesystem::path folder;
		std::filesystem::path saves;  // the game's saves, whose copies stay
		bool                  dev = false;
		SessionBack::Info     info;   // its time is set as it is written
		std::uint32_t         after = 0;
	};
	void KeepCopy(CopyRequest a_request)
	{
		std::lock_guard lock{ consoleMutex };
		if (copyRequests.size() < 16) {
			copyRequests.push_back(std::move(a_request));
		}
	}

	// A line typed at the dedicated server's console (help, players, kick <n>, ban <n>, bans, unban <n|alias|all>,
	// password [<text> | -], lock, unlock, allow <address | range | all>, disallow <n | address | range>, allowed): carried out
	// on the server thread's next tick, the answer in the log. The console is the server's owner, as the host's own game is
	// in a hosted one. Any thread.
	void Console(std::string a_line)
	{
		std::lock_guard lock{ consoleMutex };
		if (consoleLines.size() < 64) {
			consoleLines.push_back(std::move(a_line));
		}
	}

	// The host's own game changed the allowed addresses (its menu, Host controls): a_text, as Options::allowedAddresses is
	// written, holds for every new UDP connection from the server thread's next tick on; players already in stay. A list
	// that names entries but none that can be read is refused (logged) and the old one kept. In-process only, never from a
	// packet. Any thread.
	void SetAllowedAddresses(std::string a_text)
	{
		std::lock_guard lock{ consoleMutex };
		allowChange = std::move(a_text);
	}

	// The dev channel's `rules set` on the host (the rig: a rule tried both ways in one session): a_rule ("perPlayerLoot" or
	// "sharedStorage") set to a_on for the session as it runs, on the server thread's next tick, and every game told
	// (kSessionRules). Shared storage turned on: each game is given the owner table and settles its moves, as a welcome
	// does; turned off: views of others' storage close. The book of who keeps what is kept either way, as a run with the rule
	// off keeps it. The answer is in the log. Never from the console or a player's packet. Any thread.
	void DevRule(std::string a_rule, bool a_on)
	{
		std::lock_guard lock{ consoleMutex };
		if (devRules.size() < 16) {
			devRules.emplace_back(std::move(a_rule), a_on);
		}
	}

	// The server's clock, which a test can move on (AdvanceClock) or stop (HoldClock). Nanoseconds.
	struct ClockControl
	{
		std::atomic<std::int64_t> skew{ 0 };  // added to the machine's steady clock
		std::atomic<std::int64_t> held{ 0 };  // the steady clock's reading the clock was stopped at; 0 while it runs
	};

	// For tests: moves the server's clock on by a_by, as if that long had passed (a cooldown, a refill, a grace period),
	// without waiting. Unless it is held, time still passes on its own as well. Any thread.
	void AdvanceClock(std::chrono::milliseconds a_by)
	{
		testClock.skew += std::chrono::duration_cast<std::chrono::nanoseconds>(a_by).count();
	}

	// For tests: stops the server's clock where it is, so it moves only by AdvanceClock. A test of what happens inside a
	// window (a rate limit's second) then can't be made late by a busy PC, and lets the window out by advancing, not by
	// sleeping. What the server does by time alone (dropping a connection that never said hello, rolling a second's
	// budgets) waits for the advance, so a test that holds the clock sends few heartbeats (ten a second are answered).
	void HoldClock()
	{
		const auto now = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		testClock.held = now != 0 ? now : 1;
	}

	[[nodiscard]] bool Running() const { return running; }

	// Opens the UDP port on each of a_ips (addresses of this machine) beside the running transports, or closes those
	// listeners again, without touching anyone else's connection (a Steam friend stays). Closing drops only the players who
	// came in over them. Done on the server thread; waits for it (a few seconds at most). Returns "" or why it failed (then
	// none is left open). Any thread but the server's.
	std::string SetDirect(bool a_open, std::vector<std::string> a_ips);

	// The port is open on this machine's addresses (SetDirect).
	[[nodiscard]] bool DirectOpen() const { return directOpen; }

private:
	void Run();

	struct DirectRequest
	{
		bool                     open = false;
		std::vector<std::string> ips;
		std::string              error;
		bool                     done = false;
	};
	std::mutex                     directMutex;
	std::condition_variable        directDone;
	std::shared_ptr<DirectRequest> directRequest;
	std::atomic<bool>              directOpen{ false };

	std::vector<std::string> TakeConsole()
	{
		std::lock_guard lock{ consoleMutex };
		return std::exchange(consoleLines, {});
	}
	std::vector<CopyRequest> TakeCopyRequests()
	{
		std::lock_guard lock{ consoleMutex };
		return std::exchange(copyRequests, {});
	}
	std::vector<std::pair<std::string, bool>> TakeDevRules()
	{
		std::lock_guard lock{ consoleMutex };
		return std::exchange(devRules, {});
	}
	std::optional<std::string> TakeAllowChange()
	{
		std::lock_guard lock{ consoleMutex };
		return std::exchange(allowChange, std::nullopt);
	}

	LogFn                                         log;
	Options                                       options;
	std::size_t                                   botPlaces = 0;  // the bots in Options::botsFile: each has a place beside maxPlayers
	std::array<std::uint8_t, Protocol::PROOF_SIZE> hostToken{};  // HostToken, while hasHostToken
	bool                                          hasHostToken = false;
	std::vector<std::unique_ptr<ServerTransport>> transports;
	std::thread                                   thread;
	std::atomic<bool>                             running{ false };
	std::atomic<bool>                             stopRequested{ false };
	std::atomic<bool>                             saveRequested{ false };
	ClockControl                                  testClock;
	std::mutex                                    consoleMutex;
	std::vector<std::string>                      consoleLines;
	std::vector<std::pair<std::string, bool>>     devRules;
	std::vector<CopyRequest>                      copyRequests;
	std::optional<std::string>                    allowChange;
};

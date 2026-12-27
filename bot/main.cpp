// Test client that pretends to be a player: connects to a server and walks in a circle.
//
//   F4MPBot --server 127.0.0.1:7779 --name Bot --cell 0 --worldspace 0000003C
//           --x -80352 --y 89600 --z 7790 [--radius 300] [--speed 150] [--content-hash HEX] [--seconds N]
//           [--pitch DEGREES]  (aims up (+) or down (-))
//           [--shoot WEAPONHEX]  (holds the weapon out and reports shots; with --own, the NPC's)
//           [--shoot-rate N]  (shots a second, at most 30, the sends a second; default 2)
//           [--shoot-mods HEX,HEX]  (the mods on that gun, a legendary one among them)
//           [--shoot-in 1]  (it faces the middle of its circle, where the lane has the player stand, and shoots at them)
//           [--hit-spawn SHARE:N]  (each of its next N shots reports that share of its health off the first NPC another game
//           made at runtime and shares, as a game whose player hit it does)
//           [--status-health PERCENT] [--ping 1] [--xp N]  [--time HOUR --weather HEX [--time-step HOURS]]  (health in the status sent after joining, an "over here", a kill XP report)
//           [--quest QUESTHEX:STAGE [--quest QUESTHEX:STAGE ...] [--quest-gap SECONDS]]  (reports these quest stages once
//                               welcomed, in this order, 5 seconds or the gap apart; QuestArgs.h)
//           [--quest-done QUESTHEX]  (reports completing this quest once welcomed)
//           [--downed 1] [--revive PLAYERID]  (status says the bot is down; helps that player up once welcomed)
//           [--voice-echo 1]  (sends every piece of voice it hears back as its own)
//           [--voice-silence 1]  (talks: Steam voice packets holding 100 ms of silence, 10 a second)
//           [--marker REFHEX]  (reports discovering this map marker once welcomed)
//           [--quest QUESTHEX:STAGE] [--story-move QUESTHEX:SOURCEHEX]  (reports a stage once welcomed; says a scene or a line of that quest took the bot to where it stands)
//           [--run-stage QUESTHEX:STAGE]  (reports that stage of the first run of that repeatable quest it is told of, 2 s after)
//           [--run-give QUESTHEX:ALIAS=LFORMHEX,ALIAS=RFORMHEX,...]  (once it has the plan, gives that repeatable job itself, with these picks: L a
//                location, R a reference, form 0 an alias left empty. All a real run has, or a game rightly stops it: aliases may fill each other)
//           [--story-picks QUESTHEX:ALIAS=LFORMHEX,...]  (once it has the plan, says it started that story quest with these picks, written as for --run-give)
//           [--talk REFHEX]  (claims this NPC as if talking to it, every 2 s)
//           [--say REFHEX]  (reports a line said by this NPC every 3 s; 0 = the bot itself)
//           [--social 1] [--opinions-file FILE] [--friends NAME,NAME]  (a bot player among the others, common/BotSocial.h:
//                                 greets and answers in text chat, takes party invitations unless FILE says it dislikes
//                                 who asks, asks the bots named as friends into a party, and says a recorded line
//                                 aloud only to someone near enough to hear: to anyone else it types it)
//           [--start diamond-city]  (instead of --x --y --z: starts where every player starts, in Diamond City's market,
//                                 and strolls there: stands, looks about, walks to a place nearby, never leaves:
//                                 common/MarketWalk.h. With --follow it only starts there.)
//           [--look "Plugin.esp|00ABCD"]  (or Plugin.esp:00ABCD. Asks to be shown as that NPC of a mod, numbered by the load order the bot sends
//                                 (--load-order-of, --plugins-file); a game shows it so only where the server's keeper
//                                 approved the look: common/ApprovedLooks.h, the server's --looks-file)
//           [--chat-answers 0]  (with --social: no greetings or answers of its own in the text chat; whoever writes
//                                 --lines-file speaks for it. Party invitations are still answered.)
//           [--answer-if-silent SECONDS]  (with --chat-answers 0 and --lines-file: a greeting or a line that names the bot
//                                 is still answered by the bot itself when nothing was added to the lines file this
//                                 long after it (default 8; 0: never). A player who says hi always gets an answer.)
//           [--events-file FILE]  (what the bot hears, a JSON object a line added to FILE: welcome, join, leave, chat, line,
//                                 and every five seconds near: who is within earshot. For whoever writes --lines-file.)
//           [--lines-file FILE]  (a bot player's own lines: each line added to FILE while the bot runs is said, a recorded
//                                 line named by plugin or plain words to type: common/BotLines.h)
//           [--opening 1]  (status says the bot is still in the game's opening, before leaving Vault 111)
//           [--game-version 1.11.191]  (sent in Hello; empty, the default, is 1.11.240)
//           [--identity HEX]  (sent in Hello; the server gives the same identity the same player ID again)
//           [--npc-slow 1]  (with --own: the NPC sends 10 states a second, like one far from every player, instead of 20)
//           [--hit-player ID:DAMAGE:ATTACKERHEX|p]  (reports hitting that player once they are in the game)
//           [--found-dead REFHEX]  (reports this NPC found already dead in the bot's save, as the host's game does; only the host's game is believed over the NPC's runner)
//           [--flood kills|loot|pickups|claims:COUNT[:FROMHEX]]  (abuse: once welcomed, reports COUNT made-up references (from FROMHEX on, default
//                                                       00A00000; give each flooding bot its own) killed, looted
//                                                       (one taken from each), picked up or claimed, 10 a send (300 a second;
//                                                       claims 32 a packet), to show the server's per-player shares hold)
//           [--replay FILE [--replay-loop 1] [--replay-offset 1]]  (sends a recorded path instead of the circle,
//                               Replay.h; with offset, moved so it starts at --x --y --z)
//           [--take-back ITEMHEX:COUNT:SECONDS]  (that long after hearing of COUNT of the item put in a container a player
//           built, asks to take them all out again, as a friend whose copy still showed them would)
//           [--frame BASEHEX[:SPAWNHEX] [--frame-kit ITEM,...] [--frame-kit-later SECONDS:ITEM,...]]  (shares a power
//                               armor frame made during play 150 units off --x, then its pieces, as a game does; an
//                               ITEM is a base in hex or core:HEX; FrameArgs.h)
//           [--climb IN:STAY [--climb-gun HEX [--climb-drawn 1]] [--climb-grenade HEX]]  (with --frame and --frame-kit: gets into that frame
//                               IN seconds after the welcome and out STAY seconds later, telling what a game tells;
//                               ClimbArgs.h)
//           [--press-built BASEHEX:open|closed|press:SECONDS[,...]]  (presses a piece another player built, that long after
//                               hearing of it, as a friend's game does for a press on its copy; BuiltPress.h)
//           [--own-piece BASEHEX:BENCHHEX:X:Y:Z[:MOVE_SECONDS:MOVE_X:SCRAP_SECONDS]]  (a powered piece this bot built at that offset from its place, moved and
//                               scrapped that long after the welcome; prints the presses on it it hears; OwnPiece.h)
//           [--chat TEXT]  (Fallout 4 Online: says TEXT in text chat once welcomed; every chat line heard is printed "chat: player N: text")
//           [--trader CAPS]  (Fallout 4 Online: says yes to any trade asked of it, offers CAPS caps, confirms once the other did,
//                             and answers the server's take as done; prints "trade: ..." for each step)
//           [--recruit REFHEX]  (reports that its followers now hold this NPC, as recruiting a companion does, once welcomed)
//           [--hit-delay SECONDS]  (with --hit-player: the hit goes that long after the player is in, not at once)
//           [--trade-with PLAYERID]  (with --trader: asks that player to trade once they are in)
//           [--rejoin-loop N]  (abuse: leaves and joins again N times, each as soon as it is welcomed; with --identity, to
//                               show the server keeps its world-state budget across rejoins)
//           [--follow NAME|any]  (a bot player: stays with that player (any = the first one heard) instead of walking the
//                                 circle: walks when near, runs when far, stands within BotFollow::STAND_WITHIN of them, and goes
//                                 through a load door after them. Straight lines only: it knows no walls or ground.
//                                 Without --x and --y it is nowhere (it sends no state) until it hears them, and starts
//                                 beside them.)
//           [--level N] [--character HEX]  (the level and the character key in the status sent after joining: a server
//                                           that keeps its own characters refuses a status without a key)
//           [--plugins-file FILE]  (the load order sent in the hello, one plugin file name a line, as a game sends its
//                                   own. With --content-hash, a bot's hello is then a player's: a hello without a list
//                                   whose hash is not the saved session's starts the session over on an empty server.)
//           [--load-order-of SESSIONFILE]  (both of those read from the server's saved session, for a bot run beside its
//                                           server: the hash and the list the session was saved with)
//
// Exit codes: 0 ok, 2 bad arguments, 3 rejected, 4 disconnected by the server, 5 never welcomed
// before --seconds ran out.

#include "BuiltPress.h"
#include "ClimbArgs.h"
#include "OwnPiece.h"
#include "FrameArgs.h"
#include "RideArgs.h"
#include "JoinProof.h"
#include "Net.h"
#include "Protocol.h"
#include "QuestArgs.h"
#include "Replay.h"
#include "StoryWire.h"
#include "ApprovedLooks.h"
#include "BotFollow.h"
#include "MarketWalk.h"
#include "MarketWalkTable.h"
#include "BotLines.h"
#include "BotSocial.h"
#include "SessionFile.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <format>
#include <fstream>
#include <set>
#include <deque>
#include <cctype>
#include <iterator>
#include <iostream>
#include <map>
#include <numbers>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace
{
	std::uint32_t Crc32(std::span<const std::uint8_t> a_data)
	{
		std::uint32_t crc = 0xFFFFFFFF;
		for (const auto byte : a_data) {
			crc ^= byte;
			for (int i = 0; i < 8; ++i) {
				crc = (crc >> 1) ^ (0xEDB88320 & (0u - (crc & 1)));
			}
		}
		return ~crc;
	}

	// A Steam voice packet: the speaker's Steam ID, a sample rate (type 11) and a run of silent
	// samples (type 0), then a CRC32 of all that.
	std::vector<std::uint8_t> SilencePacket(std::uint16_t a_samples)
	{
		std::vector<std::uint8_t> packet;
		const auto put = [&](const auto a_value) {
			const auto bytes = reinterpret_cast<const std::uint8_t*>(&a_value);
			packet.insert(packet.end(), bytes, bytes + sizeof(a_value));
		};
		put(std::uint64_t{ 0x0110000100000001 });
		put(std::uint8_t{ 11 });
		put(std::uint16_t{ 24000 });
		put(std::uint8_t{ 0 });
		put(a_samples);
		put(Crc32(packet));
		return packet;
	}

	template <class T>
	bool ParseNumber(std::string_view a_str, T& a_out, int a_base = 10)
	{
		if constexpr (std::is_floating_point_v<T>) {
			const auto [ptr, ec] = std::from_chars(a_str.data(), a_str.data() + a_str.size(), a_out);
			return ec == std::errc{} && ptr == a_str.data() + a_str.size();
		} else {
			if (a_base == 16 && (a_str.starts_with("0x") || a_str.starts_with("0X"))) {
				a_str.remove_prefix(2);
			}
			const auto [ptr, ec] = std::from_chars(a_str.data(), a_str.data() + a_str.size(), a_out, a_base);
			return ec == std::errc{} && ptr == a_str.data() + a_str.size();
		}
	}
}

int main(int argc, char* argv[])
{
	std::string   server = "127.0.0.1";
	std::string   name = "Bot";
	std::string   password;
	std::uint32_t cell = 0;
	std::uint32_t worldspace = 0x3C;  // Commonwealth
	std::uint32_t contentHash = 0;
	std::uint32_t appearance = 0;
	std::string   look;  // --look: the NPC of a mod it asks to be shown as, "Plugin.esp|00ABCD"
	float         cx = 0, cy = 0, cz = 0, radius = 300, walkSpeed = 150, pitch = 0;
	int           seconds = 0;  // 0 = run until killed
	bool          jump = false;  // jump once during each standing phase
	// --replay: a recorded path sent in place of the circle (Replay.h)
	std::vector<Replay::Sample> replay;
	bool                        replayLoop = false;
	bool                        replayOffset = false;
	bool                        replayToldDone = false;
	// --frame, --frame-kit, --frame-kit-later: a power armor frame made during play, shared with its pieces (FrameArgs.h)
	std::optional<RideArgs::Ride>  ride;       // --ride
	std::optional<RideArgs::Alias> rideAlias;  // --ride-alias
	RideArgs::Flight               flight;     // --ride-loops, --ride-height
	std::optional<std::chrono::steady_clock::time_point> rideFrom;
	bool rideAboard = false, rideFlying = false;
	std::optional<FrameArgs::Frame>                frame;
	std::optional<std::vector<Protocol::LentItem>> frameKit;
	std::optional<FrameArgs::LaterKit>             frameKitLater;
	std::optional<OwnPiece::Piece>                       ownPiece;  // --own-piece: a piece this bot built
	std::optional<std::chrono::steady_clock::time_point> ownPieceAt;   // when it was reported
	bool                                                 ownPieceMoved = false, ownPieceScrapped = false;
	// --press-built: presses on pieces others built, and when each is due once its piece is heard of (BuiltPress.h)
	struct DuePress
	{
		BuiltPress::Press                                    press;
		Protocol::Activation                                 say;
		std::optional<std::chrono::steady_clock::time_point> at;
		bool                                                 done = false;
	};
	std::vector<DuePress> builtPresses;
	std::optional<std::chrono::steady_clock::time_point> frameSharedAt;  // when the frame went, for the later kit
	// --climb: into that frame and out of it (ClimbArgs.h)
	std::optional<ClimbArgs::Plan>                       climb;
	ClimbArgs::Gear                                      climbGear;
	std::vector<ClimbArgs::Step>                         climbSteps;  // still to tell
	std::chrono::steady_clock::time_point                climbFrom{};   // the welcome
	std::chrono::steady_clock::time_point                climbStatusAt{};
	std::chrono::steady_clock::time_point                climbFrameAt{};
	Protocol::PlayerStatus                               climbStatus;
	std::uint32_t shootWeapon = 0;  // hold this weapon drawn and fire it while standing
	double        shootRate = 2.0;  // ... this many times a second
	std::vector<Protocol::ItemMod> shootMods;  // ... with these mods on it
	bool          shootIn = false;  // ... facing the middle of its circle
	float         hitShare = 0.0f;  // --hit-spawn: this share of its health off the first NPC the session shares as made at runtime, ...
	std::uint32_t hitsLeft = 0;     // ... with each of the next so many shots
	std::uint32_t hitSeq = 0;
	std::uint32_t hitRef = 0;       // that NPC
	int           statusHealth = 100;
	bool          statusDowned = false;
	bool          statusOpening = false;  // status says the bot hasn't left Vault 111 yet
	std::string   gameVersion;            // Hello::gameVersion: empty is 1.11.240
	std::uint64_t identity = 0;           // Hello::identity: the same value comes back as the same player
	bool          voiceEcho = false;
	bool          voiceSilence = false;
	Protocol::StoryMove storyMove;  // report that a scene or a line takes the bot away (source 0 = none): begun once welcomed, landed 5 s later
	std::optional<std::chrono::steady_clock::time_point> storyLands;
	std::uint32_t markerRef = 0;
	std::uint64_t voiceBytes = 0;
	std::uint32_t reviveTarget = 0;
	bool          reviveSent = false;
	constexpr std::uint32_t REVIVE_AFTER = 30;  // states sent first (1 s): the server refuses a help-up from a player it has no place for
	bool          sendPing = false;
	float         xpGain = 0.0f;
	std::uint32_t questDone = 0;
	float         timeHour = -1.0f;  // report this time of day (and timeWeather) every 5 s
	float         timeStep = 0.0f;   // ... moving it this many hours forward each time
	double        timeDays = 0.0;
	std::uint32_t timeWeather = 0;
	std::uint32_t killRef = 0;   // report this actor as killed once welcomed
	std::uint32_t foundDeadRef = 0;  // report this actor as found dead in our save once welcomed (as the host's game does)
	std::uint32_t healthRef = 0;  // report this actor's health as healthValue once welcomed
	std::uint32_t pickupRef = 0;      // report picking up this world item once welcomed
	Protocol::RefState doorState;     // report this door state once welcomed (refId 0 = none)
	QuestArgs::Schedule questStages;  // --quest: the stages to report once welcomed, a gap apart (QuestArgs.h)
	Protocol::QuestStage runStage;    // report this stage of the first run told of that repeatable quest (quest 0 = none)
	std::vector<Protocol::RadiantStart>                  runs;        // the runs told of, each once
	std::optional<std::chrono::steady_clock::time_point> runStageAt;
	Protocol::RadiantStart     runGive;       // the job to give, with its picks (quest 0 = none)
	Protocol::StoryPicks   storyPicks;    // what this game picked for a story quest it started (quest 0 = none)
	std::uint32_t                         me = 0;    // our player number, from the welcome
	std::optional<Protocol::RadiantStart> runGiven;  // the job given, with the stages done since: sent again when somebody joins, as a game does
	std::optional<std::chrono::steady_clock::time_point> runGiveAt;
	std::uint32_t ownRef = 0;         // take over this NPC and walk it around the circle instead of ourselves
	bool          npcSlow = false;    // --own NPC sends 10 states a second (far from everyone) instead of 20
	std::uint32_t talkRef = 0;        // keeps trying to take this NPC over as if talking to it (every 2 s)
	std::optional<std::uint32_t> sayRef;  // reports a line said by this NPC (0 = the bot) every 3 s
	int           linesSaid = 0;
	std::string   linesFile;           // --lines-file: what is added to it is said (common/BotLines.h)
	bool          social = false;      // --social (common/BotSocial.h)
	std::string   eventsFile;          // --events-file: what the bot hears
	bool          chatAnswers = true;  // --chat-answers 0: --social says nothing of its own in the text chat
	int           answerIfSilent = 8;  // --answer-if-silent: seconds; with --chat-answers 0, the bot's own answer when nobody spoke for it
	BotSocial::Silence silence;
	BotSocial::ChatWriters chatWriters;  // who wrote in the text chat lately (not us, not the server)
	std::string   opinionsFile;        // --opinions-file: who the bot dislikes
	std::vector<std::string> friends;  // --friends: the other bots, asked into a party
	Protocol::PlayerHit hitPlayer;    // tell this player an NPC hit them (playerId 0 = none)
	bool          hitSent = false;    // ... once they are in the game
	std::uint32_t actorStatesSeen = 0;
	// For the rates printed at the end: other players' states, and states per NPC.
	std::uint32_t                                    playerStatesHeard = 0;
	std::map<std::uint32_t, std::uint32_t>           npcStatesHeard;
	std::optional<std::chrono::steady_clock::time_point> firstHeard;
	std::uint32_t lootContainer = 0;  // take lootCount of lootItem from this container once welcomed
	std::uint32_t lootItem = 0;
	std::int32_t  lootCount = 0;
	// --take-back: the item, how many and how long after the put; the container it went in and when, once heard.
	std::uint32_t takeBackItem = 0;
	std::int32_t  takeBackCount = 0;
	int           takeBackAfter = 0;
	std::optional<Protocol::ContainerChange>             takeBackFrom;
	std::optional<std::chrono::steady_clock::time_point> takeBackHeard;
	float         healthValue = 0;
	Protocol::WorldRequest world;  // what our "world" already has (--session, --from)
	// --flood: made-up references reported, one after another, from floodFrom on.
	enum class Flood
	{
		kNone,
		kKills,
		kLoot,
		kPickups,
		kClaims
	};
	std::uint32_t           floodFrom = 0x00A00000;
	constexpr std::uint32_t FLOOD_PER_SEND = 10;
	constexpr std::uint32_t FLOOD_CLAIMS_PER_PACKET = 32;
	Flood         flood = Flood::kNone;
	std::uint32_t floodCount = 0;
	std::uint32_t floodSent = 0;
	int           rejoins = 0;  // --rejoin-loop: joins still to make after this one
	std::string   chatText;     // --chat
	std::int64_t  traderCaps = -1;  // --trader: caps offered (-1: trades are not answered)
	int           traderConfirms = 0;   // confirmations sent in this trade (an offer resets both sides')
	std::uint32_t tradeWith = 0;        // --trade-with
	int           hitDelay = 0;         // --hit-delay
	std::uint32_t recruitRef = 0;       // --recruit
	std::optional<std::chrono::steady_clock::time_point> hitAt;  // when the delayed hit goes
	std::optional<std::chrono::steady_clock::time_point> markerAt;  // --marker: when the found marker is reported
	std::optional<std::chrono::steady_clock::time_point> reviveAt;  // --revive: the next help-up ask (again every 2 s until helped)
	int  reviveAsks = 0;
	bool reviveDone = false;
	bool          tradeAsked = false;
	bool          tradeOffered = false;
	int           worldStates = 0;
	std::string   followName;          // --follow: the player to stay with ("any": the first one heard)
	bool          placed = false;      // --x or --y given: with --follow, the bot starts there and not beside them
	bool          stroll = false;      // --start diamond-city: strolls in the market (common/MarketWalk.h)
	FormIds::Table  sessionTable;      // the session's plugin table (kPluginTable): --lines-file numbers its forms by it
	bool            linesStarted = false;
	std::streamoff  linesRead = 0;     // how much of --lines-file has been read
	std::deque<BotLines::Entry> linesWaiting;  // read and not yet said
	std::uint32_t   ourId = 0;         // from the welcome
	std::chrono::steady_clock::time_point welcomedAt{};
	BotSocial::Chat chat;
	std::deque<std::string> chatWaiting;  // --social: lines of text chat to type, one at a time
	std::set<std::uint32_t> askedIn;      // friends already asked into a party
	std::uint16_t statusLevel = 7;
	std::uint64_t character = 0;       // PlayerStatus::character
	std::vector<std::string> plugins;  // Hello::plugins (--plugins-file)

	if (argc % 2 == 0) {
		std::cerr << "missing value for " << argv[argc - 1] << '\n';
		return 2;
	}
	for (int i = 1; i + 1 < argc; i += 2) {
		const std::string_view key = argv[i];
		const std::string_view value = argv[i + 1];
		bool                   ok = true;
		if (key == "--server") {
			server = value;
		} else if (key == "--name") {
			name = value;
		} else if (key == "--game-version") {
			gameVersion = value;
		} else if (key == "--password") {
			password = value;
		} else if (key == "--cell") {
			ok = ParseNumber(value, cell, 16);
		} else if (key == "--worldspace") {
			ok = ParseNumber(value, worldspace, 16);
		} else if (key == "--appearance") {
			ok = ParseNumber(value, appearance, 16);
		} else if (key == "--look") {
			look = std::string(value);
			// "Plugin.esp:00ABCD" too: a bar in a word is a pipe to the shell that starts us (start-ai-player.cmd).
			if (const auto colon = look.rfind(':'); colon != std::string::npos && look.find('|') == std::string::npos) {
				look[colon] = '|';
			}
			ok = ApprovedLooks::Parse(look).size() == 1;
		} else if (key == "--content-hash") {
			ok = ParseNumber(value, contentHash, 16);
		} else if (key == "--x") {
			ok = ParseNumber(value, cx);
			placed = true;
		} else if (key == "--y") {
			ok = ParseNumber(value, cy);
			placed = true;
		} else if (key == "--z") {
			ok = ParseNumber(value, cz);
		} else if (key == "--radius") {
			ok = ParseNumber(value, radius);
		} else if (key == "--speed") {
			ok = ParseNumber(value, walkSpeed);
		} else if (key == "--pitch") {
			ok = ParseNumber(value, pitch);
		} else if (key == "--quest") {
			// quest:stage, hex:decimal; each one given is reported after the one before it
			const auto stage = QuestArgs::ParseStage(value);
			ok = stage.has_value();
			if (stage) {
				questStages.Add(*stage);
			}
		} else if (key == "--quest-gap") {
			const auto gap = QuestArgs::ParseGap(value);
			ok = gap.has_value();
			if (gap) {
				questStages.SetGap(*gap);
			}
		} else if (key == "--run-stage") {
			// quest:stage, hex:decimal
			const auto colon = value.find(':');
			ok = colon != std::string_view::npos && ParseNumber(value.substr(0, colon), runStage.quest, 16) && ParseNumber(value.substr(colon + 1), runStage.stage);
		} else if (key == "--run-give" || key == "--story-picks") {
			// quest:alias=Lform,..., the quest and forms hex, the aliases decimal
			auto&      given = key == "--run-give" ? runGive.quest : storyPicks.quest;
			auto&      fills = key == "--run-give" ? runGive.fills : storyPicks.fills;
			const auto colon = value.find(':');
			ok = colon != std::string_view::npos && ParseNumber(value.substr(0, colon), given, 16);
			for (auto rest = ok ? value.substr(colon + 1) : std::string_view{}; ok && !rest.empty();) {
				const auto comma = rest.find(',');
				const auto pick = rest.substr(0, comma);
				const auto equals = pick.find('=');
				Protocol::RadiantFill fill;
				ok = equals != std::string_view::npos && equals + 2 < pick.size() && (pick[equals + 1] == 'L' || pick[equals + 1] == 'R') && ParseNumber(pick.substr(0, equals), fill.alias) &&
				     ParseNumber(pick.substr(equals + 2), fill.form, 16);
				fill.kind = ok && pick[equals + 1] == 'L' ? 1 : 0;
				fills.push_back(fill);
				rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
			}
			ok = ok && !fills.empty();
		} else if (key == "--story-move") {
			// quest:source, both hex: that quest's scene or line takes the bot to where it stands
			const auto colon = value.find(':');
			ok = colon != std::string_view::npos && ParseNumber(value.substr(0, colon), storyMove.quest, 16) && ParseNumber(value.substr(colon + 1), storyMove.source, 16);
		} else if (key == "--talk") {
			ok = ParseNumber(value, talkRef, 16);
		} else if (key == "--say") {
			std::uint32_t ref = 0;
			ok = ParseNumber(value, ref, 16);
			sayRef = ref;
		} else if (key == "--npc-slow") {
			npcSlow = value == "1";
		} else if (key == "--own") {
			ok = ParseNumber(value, ownRef, 16);
		} else if (key == "--hit-player") {
			// id:damage:ATTACKERHEX (an NPC hit them), or id:damage:p for a hit by the bot itself
			// (friendly fire)
			const auto colon = value.find(':');
			const auto second = colon != std::string_view::npos ? value.find(':', colon + 1) : std::string_view::npos;
			ok = second != std::string_view::npos && ParseNumber(value.substr(0, colon), hitPlayer.playerId) &&
			     ParseNumber(value.substr(colon + 1, second - colon - 1), hitPlayer.damage);
			const auto who = second != std::string_view::npos ? value.substr(second + 1) : std::string_view{};
			if (who == "p") {
				hitPlayer.byPlayer = true;
			} else {
				ok = ok && ParseNumber(who, hitPlayer.attacker, 16);
			}
		} else if (key == "--door") {
			// ref:open:locked, hex:0|1|2:0|1|2 (2 = leave alone)
			const auto first = value.find(':');
			const auto second = value.find(':', first + 1);
			ok = first != std::string_view::npos && second != std::string_view::npos &&
			     ParseNumber(value.substr(0, first), doorState.refId, 16) &&
			     ParseNumber(value.substr(first + 1, second - first - 1), doorState.open) &&
			     ParseNumber(value.substr(second + 1), doorState.locked);
		} else if (key == "--pickup") {
			ok = ParseNumber(value, pickupRef, 16);
		} else if (key == "--loot") {
			// container:item:count, hex:hex:decimal (negative count = take)
			const auto first = value.find(':');
			const auto second = value.find(':', first + 1);
			ok = first != std::string_view::npos && second != std::string_view::npos &&
			     ParseNumber(value.substr(0, first), lootContainer, 16) &&
			     ParseNumber(value.substr(first + 1, second - first - 1), lootItem, 16) &&
			     ParseNumber(value.substr(second + 1), lootCount);
		} else if (key == "--take-back") {
			// item:count:seconds, hex:decimal:decimal
			const auto first = value.find(':');
			const auto second = value.find(':', first + 1);
			ok = first != std::string_view::npos && second != std::string_view::npos && ParseNumber(value.substr(0, first), takeBackItem, 16) &&
			     ParseNumber(value.substr(first + 1, second - first - 1), takeBackCount) && ParseNumber(value.substr(second + 1), takeBackAfter) && takeBackItem != 0 &&
			     takeBackCount > 0 && takeBackAfter >= 0;
		} else if (key == "--health-ref") {
			ok = ParseNumber(value, healthRef, 16);
		} else if (key == "--health") {
			ok = ParseNumber(value, healthValue);
		} else if (key == "--session") {
			ok = ParseNumber(value, world.sessionId, 16);
		} else if (key == "--from") {
			ok = ParseNumber(value, world.containerFrom);
		} else if (key == "--kill") {
			ok = ParseNumber(value, killRef, 16);
		} else if (key == "--found-dead") {
			ok = ParseNumber(value, foundDeadRef, 16);
		} else if (key == "--jump") {
			jump = value == "1";
		} else if (key == "--shoot") {
			ok = ParseNumber(value, shootWeapon, 16);
		} else if (key == "--shoot-mods") {
			for (std::size_t at = 0; ok && at <= value.size();) {
				const auto end = (std::min)(value.find(',', at), value.size());
				std::uint32_t mod = 0;
				ok = ParseNumber(value.substr(at, end - at), mod, 16);
				shootMods.push_back({ .mod = mod, .index = 0, .rank = 1 });
				at = end + 1;
			}
		} else if (key == "--hit-spawn") {
			const auto colon = value.find(':');
			ok = colon != std::string_view::npos && ParseNumber(value.substr(0, colon), hitShare) && hitShare > 0.0f && hitShare <= 1.0f && ParseNumber(value.substr(colon + 1), hitsLeft);
		} else if (key == "--shoot-in") {
			shootIn = value == "1";
		} else if (key == "--shoot-rate") {
			ok = ParseNumber(value, shootRate) && shootRate > 0.0 && shootRate <= 30.0;
		} else if (key == "--status-health") {
			ok = ParseNumber(value, statusHealth) && statusHealth >= 0 && statusHealth <= 100;
		} else if (key == "--voice-echo") {
			voiceEcho = value == "1";
		} else if (key == "--voice-silence") {
			voiceSilence = value == "1";
		} else if (key == "--marker") {
			ok = ParseNumber(value, markerRef, 16);
		} else if (key == "--downed") {
			statusDowned = value == "1";
		} else if (key == "--opening") {
			statusOpening = value == "1";
		} else if (key == "--identity") {
			ok = ParseNumber(value, identity, 16);
		} else if (key == "--revive") {
			ok = ParseNumber(value, reviveTarget);
		} else if (key == "--ping") {
			sendPing = value == "1";
		} else if (key == "--xp") {
			ok = ParseNumber(value, xpGain);
		} else if (key == "--quest-done") {
			ok = ParseNumber(value, questDone, 16);
		} else if (key == "--time") {
			ok = ParseNumber(value, timeHour) && timeHour >= 0.0f && timeHour < 24.0f;
			timeDays = 10.0 + timeHour / 24.0;
		} else if (key == "--time-step") {
			ok = ParseNumber(value, timeStep) && timeStep >= 0.0f && timeStep <= 48.0f;
		} else if (key == "--weather") {
			ok = ParseNumber(value, timeWeather, 16);
		} else if (key == "--seconds") {
			ok = ParseNumber(value, seconds);
		} else if (key == "--flood") {
			// kind:count[:fromhex]
			const auto colon = value.find(':');
			const auto kind = value.substr(0, colon);
			flood = kind == "kills" ? Flood::kKills : kind == "loot" ? Flood::kLoot : kind == "pickups" ? Flood::kPickups : kind == "claims" ? Flood::kClaims : Flood::kNone;
			const auto from = colon != std::string_view::npos ? value.find(':', colon + 1) : std::string_view::npos;
			ok = colon != std::string_view::npos && flood != Flood::kNone && ParseNumber(value.substr(colon + 1, from == std::string_view::npos ? std::string_view::npos : from - colon - 1), floodCount) &&
			     (from == std::string_view::npos || ParseNumber(value.substr(from + 1), floodFrom, 16));
		} else if (key == "--chat") {
			chatText = value;
		} else if (key == "--recruit") {
			ok = ParseNumber(value, recruitRef, 16) && recruitRef != 0;
		} else if (key == "--hit-delay") {
			ok = ParseNumber(value, hitDelay) && hitDelay >= 0 && hitDelay <= 3600;
		} else if (key == "--trade-with") {
			ok = ParseNumber(value, tradeWith) && tradeWith > 0;
		} else if (key == "--trader") {
			ok = ParseNumber(value, traderCaps) && traderCaps >= 0 && traderCaps <= Protocol::MAX_TRADE_CAPS;
		} else if (key == "--chat-answers") {
			chatAnswers = value != "0";
			ok = value == "1" || value == "0";
		} else if (key == "--answer-if-silent") {
			ok = ParseNumber(value, answerIfSilent) && answerIfSilent >= 0;
		} else if (key == "--events-file") {
			eventsFile = std::string(value);
			ok = !eventsFile.empty();
		} else if (key == "--social") {
			social = value == "1";
			ok = value == "1" || value == "0";
		} else if (key == "--opinions-file") {
			opinionsFile = std::string(value);
			ok = !opinionsFile.empty();
		} else if (key == "--friends") {
			for (std::string_view rest = value; !rest.empty();) {
				const auto comma = rest.find(',');
				if (const auto one = rest.substr(0, comma); !one.empty()) {
					friends.emplace_back(one);
				}
				rest.remove_prefix(comma == std::string_view::npos ? rest.size() : comma + 1);
			}
			ok = !friends.empty();
		} else if (key == "--start") {
			// Where every player starts: inside Diamond City's walls, at the market (common/MarketWalkTable.h).
			ok = value == "diamond-city";
			if (ok) {
				const auto& market = MarketWalk::DiamondCity();
				cell = 0;
				worldspace = market.worldspace;
				cx = market.places[0].x;
				cy = market.places[0].y;
				cz = market.places[0].z;
				stroll = true;
				placed = true;
			}
		} else if (key == "--lines-file") {
			linesFile = std::string(value);
			ok = !linesFile.empty();
		} else if (key == "--follow") {
			followName = value;
			ok = !followName.empty();
		} else if (key == "--level") {
			ok = ParseNumber(value, statusLevel) && statusLevel > 0;
		} else if (key == "--character") {
			ok = ParseNumber(value, character, 16);
		} else if (key == "--plugins-file") {
			std::ifstream file{ std::string(value) };
			ok = file.is_open();
			for (std::string line; ok && std::getline(file, line);) {
				if (line.starts_with("\xEF\xBB\xBF")) {
					line.erase(0, 3);
				}
				while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
					line.pop_back();
				}
				if (!line.empty()) {
					plugins.push_back(line);
				}
			}
			ok = ok && !plugins.empty() && plugins.size() <= Protocol::MAX_PLUGINS;
		} else if (key == "--load-order-of") {
			// The server writes the file whole now and then: a read that lands in the middle of one is tried again.
			ok = false;
			for (int attempt = 0; attempt < 5 && !ok; ++attempt) {
				std::ifstream file{ std::string(value), std::ios::binary };
				const std::vector<std::uint8_t> bytes{ std::istreambuf_iterator<char>(file), {} };
				if (const auto saved = SessionFile::Decode(bytes); saved && !saved->plugins.empty()) {
					contentHash = saved->contentHash;
					plugins = saved->plugins;
					ok = true;
				} else {
					std::this_thread::sleep_for(std::chrono::milliseconds(200));
				}
			}
		} else if (key == "--rejoin-loop") {
			ok = ParseNumber(value, rejoins) && rejoins >= 0;
		} else if (key == "--replay") {
			std::ifstream file{ std::string(value), std::ios::binary };
			std::stringstream text;
			text << file.rdbuf();
			auto parsed = Replay::Parse(text.str());
			if (!file || !parsed.error.empty()) {
				std::cerr << "replay " << value << ": " << (file ? parsed.error : "can't be read") << '\n';
				return 2;
			}
			replay = std::move(parsed.samples);
		} else if (key == "--frame") {
			frame = FrameArgs::ParseFrame(value);
			ok = frame.has_value();
		} else if (key == "--frame-kit") {
			frameKit = FrameArgs::ParseKit(value);
			ok = frameKit.has_value();
		} else if (key == "--frame-kit-later") {
			frameKitLater = FrameArgs::ParseLaterKit(value);
			ok = frameKitLater.has_value();
		} else if (key == "--ride") {
			ride = RideArgs::ParseRide(value);
			ok = ride.has_value();
		} else if (key == "--ride-alias") {
			rideAlias = RideArgs::ParseAlias(value);
			ok = rideAlias.has_value();
		} else if (key == "--ride-loops") {
			ok = ParseNumber(value, flight.loops) && flight.loops > 0;
		} else if (key == "--ride-away") {
			ok = ParseNumber(value, flight.away);
		} else if (key == "--ride-height") {
			ok = ParseNumber(value, flight.height);
		} else if (key == "--climb") {
			climb = ClimbArgs::ParseClimb(value);
			ok = climb.has_value();
		} else if (key == "--climb-gun" || key == "--climb-grenade") {
			const auto item = ClimbArgs::ParseItem(value);
			ok = item.has_value();
			(key == "--climb-gun" ? climbGear.gun : climbGear.grenade) = item.value_or(0);
		} else if (key == "--climb-drawn") {
			climbGear.drawn = value == "1";
		} else if (key == "--own-piece") {
			ownPiece = OwnPiece::Parse(value);
			ok = ownPiece.has_value();
		} else if (key == "--press-built") {
			if (const auto presses = BuiltPress::Parse(value)) {
				for (const auto& press : *presses) {
					builtPresses.push_back({ .press = press });
				}
			} else {
				ok = false;
			}
		} else if (key == "--replay-loop") {
			replayLoop = value == "1";
		} else if (key == "--replay-offset") {
			replayOffset = value == "1";
		} else {
			ok = false;
		}
		if (!ok) {
			std::cerr << "bad argument: " << key << ' ' << value << '\n';
			return 2;
		}
	}

	if ((climb && (!frame || !frameKit || frameKitLater || !replay.empty() || ownRef || shootWeapon)) || (!climb && (climbGear.gun || climbGear.grenade || climbGear.drawn))) {
		std::cerr << "--climb wants --frame and --frame-kit, and none of --frame-kit-later, --replay, --own and --shoot; the other --climb- flags want --climb\n";
		return 2;
	}

	if (!Net::Initialize()) {
		std::cerr << "enet init failed\n";
		return 1;
	}

	ENetAddress address{};
	if (!Net::ResolveAddress(server, Protocol::DEFAULT_PORT, address)) {
		std::cerr << "cannot resolve " << server << '\n';
		return 1;
	}

	const auto host = enet_host_create(nullptr, 1, Protocol::CHANNEL_COUNT, 0, 0);
	auto       peer = enet_host_connect(host, &address, Protocol::CHANNEL_COUNT, 0);
	if (!host || !peer) {
		std::cerr << "enet connect failed\n";
		return 1;
	}

	using Clock = std::chrono::steady_clock;
	// A built piece heard of: the first of a --press-built's base is the one it presses, that many seconds from now.
	const auto hearBuilt = [&](const Protocol::WorkshopItem& a_item) {
		if (a_item.op != Protocol::WorkshopOp::kPlaced) {
			return;
		}
		for (auto& due : builtPresses) {
			if (!due.at && due.press.base == a_item.base) {
				due.say = { .playerId = 0, .refId = a_item.refId, .builder = a_item.playerId, .want = due.press.want };
				due.at = Clock::now() + std::chrono::seconds(due.press.seconds);
				std::cout << std::format("built piece heard: player {} ref {:08X} base {:08X}", a_item.playerId, a_item.refId, a_item.base) << std::endl;
			}
		}
	};
	// The connection's encryption (common/SecureLink.h): the hello goes once the server's handshake came. A new one for
	// each connection (--rejoin-loop).
	SecureLink::ClientLink link;
	// The quest stage due now, if any (--quest)
	const auto reportQuestStage = [&](Clock::time_point a_now) {
		if (const auto stage = questStages.Take(a_now)) {
			std::cout << std::format("reporting quest stage {:08X} {}", stage->quest, stage->stage) << std::endl;
			Net::Send(peer, link, Protocol::Encode(*stage, Protocol::MessageType::kReportQuestStage), true);
		}
	};
	const auto start = Clock::now();
	auto       nextSend = start;
	auto       nextVoice = start;
	auto       lastStep = start;
	float      angle = 0.0f;  // position on the circle, radians
	bool       welcomed = false;
	bool       everWelcomed = false;  // (--rejoin-loop can end waiting for a welcome)
	std::uint32_t sequence = 0;
	Protocol::Hello sentHello;  // kept to say again with the answer to a password challenge
	JoinProof::Joiner      joiner;  // the password's answer, and the server's proof of it

	// --follow (common/BotFollow.h): who is here, where each was last heard, and where the bot stands (it starts at --x --y --z).
	std::map<std::uint32_t, std::string>           names;
	std::map<std::uint32_t, Protocol::PlayerState> heard;
	std::uint32_t                                  followId = 0;
	BotFollow::Mover                               mover{ cell, cell ? 0 : worldspace, cx, cy, cz };
	// --start diamond-city without --follow: each bot player strolls its own way (its identity, else its name, is the seed).
	stroll = stroll && followName.empty();
	MarketWalk::Stroller stroller{ MarketWalk::DiamondCity(), identity ? identity : std::hash<std::string>{}(name) };
	if (stroll) {
		mover.heading = stroller.Where().heading;
	}
	const auto heardEvent = [&](std::string_view a_type, std::uint32_t a_id, std::string_view a_who = {}, std::string_view a_text = {}) {
		if (!eventsFile.empty()) {
			if (std::ofstream out{ eventsFile, std::ios::binary | std::ios::app }) {
				out << BotLines::Event(a_type, a_id, a_who, a_text) << '\n';
			}
		}
	};
	const auto sameName = [](std::string_view a_one, std::string_view a_other) {
		return std::ranges::equal(a_one, a_other, [](const unsigned char a, const unsigned char b) { return std::tolower(a) == std::tolower(b); });
	};

	for (;;) {
		ENetEvent event;
		while (enet_host_service(host, &event, 5) > 0) {
			switch (event.type) {
			case ENET_EVENT_TYPE_CONNECT:
				link = SecureLink::ClientLink{};
				joiner.Reset();
				for (const auto& packet : link.Start()) {
					Net::SendRaw(peer, Protocol::CHANNEL_RELIABLE, packet, true);
				}
				break;
			case ENET_EVENT_TYPE_RECEIVE:
				{
					auto step = link.Receive(event.channelID, { event.packet->data, event.packet->dataLength });
					enet_packet_destroy(event.packet);
					if (step.opened) {
						std::cout << "connected, sending hello\n";
						if (!look.empty()) {
							// The look by the load order we send: the server passes it on as the session numbers it.
							const auto named = ApprovedLooks::InSession(ApprovedLooks::Parse(look), FormIds::Table::Of(plugins));
							if (named.empty()) {
								std::cout << "the load order we send has not the plugin of --look " << look << ": joining with no look of our own" << std::endl;
							} else {
								appearance = named.front();
							}
						}
						sentHello = Protocol::Hello{ .contentHash = contentHash, .name = name, .password = password, .appearance = appearance, .world = world, .identity = identity, .plugins = plugins, .gameVersion = gameVersion };
						Net::Send(peer, link, Protocol::Encode(sentHello), true);
					}
					if (!step.packet) {
						break;
					}
					const std::span<const std::uint8_t> data{ *step.packet };
					switch (Protocol::PeekType(data).value_or(Protocol::MessageType{})) {
					case Protocol::MessageType::kChallenge:
						// A server holding a password wants it proved: the hello again, with the answer in place of the password.
						if (const auto msg = Protocol::DecodeChallenge(data)) {
							if (const auto answer = joiner.Answer(password, msg->salt, msg->nonce, link.Binding())) {
								auto hello = sentHello;
								hello.password.clear();
								hello.proof.assign(answer->begin(), answer->end());
								Net::Send(peer, link, Protocol::Encode(hello), true);
							}
						}
						break;
					case Protocol::MessageType::kPasswordProof:
						if (const auto msg = Protocol::DecodePasswordProof(data)) {
							std::cout << (joiner.OnServerProof(msg->proof) ? "the server proved the password\n" : "the server's password proof is wrong\n");
						}
						break;
					case Protocol::MessageType::kActivation:
						if (const auto msg = Protocol::DecodeActivation(data); msg && ownPiece && msg->refId == OwnPiece::REF) {
							std::cout << std::format("own piece pressed: by player {} want {} part {:08X}", msg->playerId, static_cast<int>(msg->want), msg->part) << std::endl;
						}
						break;
					case Protocol::MessageType::kWelcome:
						if (!joiner.MayEnter(!password.empty())) {
							std::cout << "the server did not prove the password; leaving\n";
							return 6;
						}
						if (const auto msg = Protocol::DecodeWelcome(data)) {
							std::cout << "welcomed as player " << msg->playerId << " in session " << std::hex << msg->sessionId << std::dec << (msg->friendlyFire ? " (friendly fire)" : "") << (msg->sharedStory ? " (shared story)" : "") << std::endl;
							welcomed = true;
							me = msg->playerId;
							everWelcomed = true;
							ourId = msg->playerId;
							chat.ourName = name;
							heardEvent("welcome", ourId, name);
							welcomedAt = std::chrono::steady_clock::now();
							if (shootWeapon) {
								Net::Send(peer, link, Protocol::Encode(Protocol::Equipment{ 0, { shootWeapon }, shootMods.empty() ? std::vector<Protocol::ItemMods>{} : std::vector<Protocol::ItemMods>{ { shootWeapon, 0, shootMods } } }, Protocol::MessageType::kEquipment), true);
							}
							{
								Protocol::PlayerStatus status{ 0, 0x0001F228, 0, static_cast<std::uint8_t>(statusDowned ? 0 : statusHealth), statusLevel, statusDowned, statusOpening };
								status.character = character;
								Net::Send(peer, link, Protocol::Encode(status, Protocol::MessageType::kReportStatus), true);
							}
							if (climb) {
								climbStatus = { 0, 0x0001F228, cell, static_cast<std::uint8_t>(statusHealth), 7 };
								climbSteps = ClimbArgs::Script(*climb);
								climbFrom = climbStatusAt = climbFrameAt = Clock::now();
							}
							if (recruitRef) {
								Net::Send(peer, link, Protocol::Encode(Protocol::CompanionReport{ recruitRef, true }), true);
							}
							if (!chatText.empty()) {
								Net::Send(peer, link, Protocol::Encode(Protocol::ChatLine{ 0, chatText }, Protocol::MessageType::kOnlineChat), true);
							}
							if (reviveTarget && !reviveDone) {
								// The server takes a help-up only from beside the downed player as it last saw us: let our walk
								// report a position first.
								reviveAt = std::chrono::steady_clock::now() + std::chrono::seconds(2);
							}
							if (sendPing) {
								Net::Send(peer, link, Protocol::Encode(Protocol::Ping{ 0, cell, cell ? 0 : worldspace, cx + 2000.0f, cy, cz }, Protocol::MessageType::kPing), true);
							}
							// A frame made during play, as a game shares one (src/game/Spawns.cpp): its spawn, then its kit, both
							// reliable on one channel, so the server holds the spawn before the kit naming it comes.
							if (frame) {
								Net::Send(peer, link, Protocol::Encode(Protocol::Spawn{ 0, frame->spawnId, frame->base, cell, cell ? 0 : worldspace, cx + 150.0f, cy, cz, 0.0f }, Protocol::MessageType::kReportSpawn), true);
								std::cout << std::format("frame shared: spawn {:08X} base {:08X}", frame->spawnId, frame->base) << std::endl;
								frameSharedAt = Clock::now();
								if (frameKit) {
									Net::Send(peer, link, Protocol::Encode(Protocol::FrameKit{ 0, frame->spawnId, *frameKit }, Protocol::MessageType::kReportFrameKit), true);
									std::cout << "frame kit sent: " << frameKit->size() << " items" << std::endl;
								}
							}
							if (xpGain > 0.0f) {
								Net::Send(peer, link, Protocol::Encode(Protocol::XpGain{ 0, xpGain }, Protocol::MessageType::kReportXp), true);
							}
							if (markerRef) {
								// A server takes map markers only once our game has said where we are: after our first state.
								markerAt = std::chrono::steady_clock::now() + std::chrono::seconds(2);
							}
							if (questDone) {
								Net::Send(peer, link, Protocol::Encode(Protocol::QuestDone{ 0, questDone }, Protocol::MessageType::kReportQuestDone), true);
							}
							if (storyMove.source) {
								storyMove.serial = 1;
								storyMove.step = Protocol::StoryStep::kBegun;
								Net::Send(peer, link, Protocol::Encode(storyMove, Protocol::MessageType::kReportStoryMove), true);
								storyLands = Clock::now() + std::chrono::seconds(5);
								std::cout << "story move begun" << std::endl;
							}
							questStages.Begin(Clock::now());
							reportQuestStage(Clock::now());
							if (ownRef) {
								std::cout << "claiming npc\n";
								Net::Send(peer, link, Protocol::Encode(std::vector<Protocol::ActorClaim>{ { ownRef, Protocol::ClaimReason::kCompanion } }), true);
							}
							if (doorState.refId) {
								std::cout << "reporting door state\n";
								Net::Send(peer, link, Protocol::Encode(doorState, Protocol::MessageType::kReportRefState), true);
							}
							if (pickupRef) {
								std::cout << "reporting pickup\n";
								Net::Send(peer, link, Protocol::Encode(Protocol::RefPickedUp{ pickupRef }, Protocol::MessageType::kReportPickup), true);
							}
							if (lootContainer) {
								std::cout << "reporting container change\n";
								Net::Send(peer, link, Protocol::Encode(Protocol::ContainerChange{ lootContainer, lootItem, lootCount }, Protocol::MessageType::kReportContainer), true);
							}
							if (healthRef) {
								std::cout << "reporting health of " << std::hex << healthRef << std::dec << " = " << healthValue << '\n';
								Net::Send(peer, link, Protocol::Encode(Protocol::ActorHealth{ healthRef, healthValue }, Protocol::MessageType::kReportHealth), true);
							}
							if (killRef) {
								std::cout << "reporting kill of " << std::hex << killRef << std::dec << '\n';
								Net::Send(peer, link, Protocol::Encode(Protocol::ActorDeath{ killRef, 0, true }, Protocol::MessageType::kReportDeath), true);
							}
							if (foundDeadRef) {
								std::cout << "reporting " << std::hex << foundDeadRef << std::dec << " found dead\n";
								Net::Send(peer, link, Protocol::Encode(Protocol::ActorDeath{ .refId = foundDeadRef, .foundDead = true }, Protocol::MessageType::kReportDeath), true);
							}
						}
						break;
					case Protocol::MessageType::kChatRelay:
						if (const auto msg = Protocol::DecodeChatLine(data)) {
							const auto from = names.find(msg->playerId);
							const std::string fromName = from != names.end() ? from->second : std::string{};
							std::cout << "chat: " << (msg->playerId ? fromName : std::string("server")) << ": " << msg->text << std::endl;
							if (msg->playerId != ourId) {
								heardEvent("chat", msg->playerId, msg->playerId ? fromName : std::string("server"), msg->text);
							}
							if (social) {
								if (msg->playerId == 0) {
									if (const auto inviter = BotSocial::InviterIn(msg->text)) {
										std::map<std::string, int> opinions;
										if (std::ifstream file{ opinionsFile, std::ios::binary }; !opinionsFile.empty() && file) {
											opinions = BotSocial::ParseOpinions(std::string{ std::istreambuf_iterator<char>(file), {} });
										}
										chatWaiting.push_back(BotSocial::AnswerToInvite(opinions, *inviter));
									}
								} else if (msg->playerId != ourId) {
									chatWriters.Wrote(msg->playerId, std::chrono::steady_clock::now());
									silence.Heard(msg->playerId);
									const auto heardAt = std::chrono::steady_clock::now();
									auto answer = !chatAnswers && (answerIfSilent == 0 || linesFile.empty()) ? std::nullopt : chat.Answer(msg->playerId, fromName, msg->text, ourId, heardAt, [&] {
										std::vector<std::string> others;
										for (const auto& [id, other] : names) {
											if (id != ourId) {
												others.push_back(other);
											}
										}
										return others;
									}());
									if (answer && chatAnswers) {
										chatWaiting.push_back(std::move(*answer));
									} else if (answer) {
										// Someone else speaks for it: the answer is the bot's own only if they say nothing in time.
										silence.Hold(std::move(*answer), msg->playerId, BotSocial::Mentions(msg->text, name), heardAt + std::chrono::seconds(answerIfSilent) + BotSocial::Turn(ourId));
									}
								}
							}
						}
						break;
					case Protocol::MessageType::kPluginTable:
						// The session's numbering of every form: --lines-file names its lines' forms by it.
						if (const auto msg = Protocol::DecodePluginTable(data)) {
							sessionTable = FormIds::Table::Of(msg->plugins);
							std::cout << "plugin table: " << sessionTable.Size() << " plugins" << std::endl;
						}
						break;
					case Protocol::MessageType::kTradeUpdate:
						if (const auto msg = Protocol::DecodeTradeMsg(data)) {
							using Op = Protocol::TradeOp;
							const auto send = [&](Protocol::TradeMsg a_msg) { Net::Send(peer, link, Protocol::Encode(a_msg, Protocol::MessageType::kOnlineTrade), true); };
							switch (msg->op) {
							case Op::kAsked:
								std::cout << "trade: asked by player " << msg->otherId << std::endl;
								if (traderCaps >= 0) {
									traderConfirms = 0;
									tradeOffered = true;
									send({ .op = Op::kAccept, .tradeId = msg->tradeId });
									send({ .op = Op::kOffer, .tradeId = msg->tradeId, .caps = static_cast<std::uint32_t>(traderCaps) });
								}
								break;
							case Op::kState:
								std::cout << "trade: state caps " << msg->caps << " their caps " << msg->theirCaps << " their items " << msg->theirs.size()
										  << ((msg->flags & Protocol::TradeMsg::kTheirsConfirmed) ? " (they confirmed)" : "") << std::endl;
								if (traderCaps >= 0 && !tradeOffered) {
									tradeOffered = true;
									send({ .op = Op::kOffer, .tradeId = msg->tradeId, .caps = static_cast<std::uint32_t>(traderCaps) });
								}
								// The one who asked confirms first; the one asked, once the other has. Again after an offer reset both.
								if (traderCaps >= 0 && tradeOffered && !(msg->flags & Protocol::TradeMsg::kMineConfirmed) && traderConfirms < 6 &&
									(tradeAsked || (msg->flags & Protocol::TradeMsg::kTheirsConfirmed))) {
									++traderConfirms;
									send({ .op = Op::kConfirm, .tradeId = msg->tradeId });
								}
								break;
							case Op::kTake:
								std::cout << "trade: take caps " << msg->caps << " items " << msg->mine.size() << std::endl;
								send({ .op = Op::kTaken, .tradeId = msg->tradeId, .flags = Protocol::TradeMsg::kOk });
								break;
							case Op::kGive:
								std::cout << "trade: given caps " << msg->caps << " items " << msg->mine.size() << std::endl;
								break;
							case Op::kDone:
								std::cout << "trade: done with player " << msg->otherId << std::endl;
								tradeOffered = false;
								break;
							case Op::kCancelled:
								std::cout << "trade: cancelled, reason " << static_cast<int>(msg->reason) << std::endl;
								tradeOffered = false;
								break;
							default:
								break;
							}
						}
						break;
					case Protocol::MessageType::kReject:
						if (const auto msg = Protocol::DecodeReject(data)) {
							std::cout << "rejected: " << msg->reason << '\n';
						}
						return 3;
					case Protocol::MessageType::kPlayerJoined:
						if (const auto msg = Protocol::DecodePlayerJoined(data)) {
							std::cout << "player joined: " << msg->playerId << " " << msg->name << std::endl;
							names[msg->playerId] = msg->name;
							heardEvent("join", msg->playerId, msg->name);
							if (social && msg->playerId != ourId) {
								// Whoever comes in after us is greeted (those here already were announced with our welcome).
								if (chatAnswers && welcomed && std::chrono::steady_clock::now() - welcomedAt > std::chrono::seconds(3)) {
									chatWaiting.push_back(std::format("hi {}", msg->name));
								}
								const bool isFriend = std::ranges::any_of(friends, [&](const std::string& a_friend) { return sameName(a_friend, msg->name); });
								if (isFriend && ourId != 0 && BotSocial::AsksFirst(ourId, msg->playerId) && askedIn.insert(msg->playerId).second) {
									chatWaiting.push_back(std::format("!party invite {}", msg->playerId));
								}
							}
							if (runGiven) {
								Net::Send(peer, link, Protocol::Encode(*runGiven, Protocol::MessageType::kReportRadiantStart), true);
								std::cout << std::format("job {:08X}: given again, with {} stage(s)", runGiven->quest, runGiven->stages.size()) << std::endl;
							}
							// Players already here are announced right after our Welcome, so this
							// covers a target who joined before us as well as one who joins later.
							if (tradeWith == msg->playerId && traderCaps >= 0 && !tradeAsked) {
								tradeAsked = true;
								traderConfirms = 0;
								std::cout << "trade: asking player " << tradeWith << std::endl;
								Net::Send(peer, link, Protocol::Encode(Protocol::TradeMsg{ .op = Protocol::TradeOp::kRequest, .otherId = tradeWith }, Protocol::MessageType::kOnlineTrade), true);
							}
							if (hitPlayer.playerId == msg->playerId && !hitSent && hitDelay > 0) {
								hitSent = true;
								hitAt = std::chrono::steady_clock::now() + std::chrono::seconds(hitDelay);
								std::cout << "player hit in " << hitDelay << " s" << std::endl;
							}
							if (hitPlayer.playerId == msg->playerId && !hitSent) {
								hitSent = true;
								std::cout << "reporting player hit" << std::endl;
								Net::Send(peer, link, Protocol::Encode(hitPlayer, Protocol::MessageType::kPlayerHit), true);
							}
						}
						break;
					case Protocol::MessageType::kPlayerRide:
						if (const auto msg = Protocol::DecodeRide(data)) {
							std::cout << std::format("rides: player {} seat {} vehicle {:08X} quest {:08X} alias {}", msg->playerId, static_cast<int>(msg->seat), msg->vehicle, msg->quest, msg->alias) << std::endl;
						}
						break;
					case Protocol::MessageType::kActorDied:
						if (const auto msg = Protocol::DecodeActorDeath(data)) {
							std::cout << "actor died: " << std::hex << msg->refId << std::dec << " reported by " << msg->playerId << (msg->killed ? " (killed it)" : "") << (msg->foundDead ? " (found dead)" : "");
							if (msg->killerId != 0) {
								std::cout << " (player " << msg->killerId << " killed it)";
							}
							std::cout << std::endl;
						}
						break;
					case Protocol::MessageType::kActorHealth:
						if (const auto msg = Protocol::DecodeActorHealth(data)) {
							std::cout << "actor health: " << std::hex << msg->refId << std::dec << " = " << msg->health << std::endl;
						}
						break;
					case Protocol::MessageType::kContainerChanged:
						if (const auto msg = Protocol::DecodeIndexedContainerChange(data)) {
							std::cout << "container changed #" << msg->index << " by player " << msg->playerId << ": " << std::hex << msg->change.container << " item "
									  << msg->change.item << std::dec << " count " << msg->change.count << std::endl;
							if (takeBackItem != 0 && !takeBackHeard && msg->change.item == takeBackItem && msg->change.count >= takeBackCount && Protocol::IsBuiltHolder(msg->change)) {
								takeBackFrom = msg->change;
								takeBackHeard = std::chrono::steady_clock::now();
							}
						}
						break;
					case Protocol::MessageType::kBuiltContents:
						if (const auto msg = Protocol::DecodeBuiltContents(data)) {
							for (const auto& stack : msg->items) {
								std::cout << "built contents " << std::hex << msg->refId << ": item " << stack.item << std::dec << " now " << stack.count << std::endl;
							}
						}
						break;
					case Protocol::MessageType::kStorageRefused:
						if (const auto msg = Protocol::DecodeStorageRefusal(data)) {
							std::cout << "container change refused: " << std::hex << msg->container << " item " << msg->item << std::dec << " count " << msg->count << std::endl;
						}
						break;
					case Protocol::MessageType::kRefPickedUp:
						if (const auto msg = Protocol::DecodeRefPickedUp(data)) {
							std::cout << "picked up: " << std::hex << msg->refId << std::dec << std::endl;
						}
						break;
					case Protocol::MessageType::kQuestStage:
						if (const auto msg = Protocol::DecodeQuestStage(data)) {
							std::cout << "quest stage: " << std::hex << msg->quest << std::dec << " " << msg->stage << std::endl;
						}
						break;
					case Protocol::MessageType::kStoryPlan:
						if (const auto msg = Protocol::DecodeStoryQuest(data)) {
							std::cout << (msg->IsEnd() ? std::format("story plan {}: {} quests in all", msg->plan, msg->count) :
							                             std::format("story plan {}: {:x} with {} stages and {} scenes and lines", msg->plan, msg->quest, msg->stages.size(), msg->talks.size()))
									  << std::endl;
							if (msg->IsEnd() && runGive.quest != 0) {
								runGiveAt = Clock::now() + std::chrono::seconds(3);
							}
							if (msg->IsEnd() && storyPicks.quest != 0) {
								Net::Send(peer, link, Protocol::Encode(std::exchange(storyPicks, {}), Protocol::MessageType::kReportStoryPicks), true);
							}
						}
						break;
					case Protocol::MessageType::kStoryPicks:
						if (const auto msg = Protocol::DecodeStoryPicks(data)) {
							std::string picks;
							for (const auto& fill : msg->fills) {
								picks += std::format(" {}={:08X}", fill.alias, fill.form);
							}
							std::cout << std::format("story picks {:08X} of player {}:{}", msg->quest, msg->playerId, picks) << std::endl;
						}
						break;
					case Protocol::MessageType::kRadiantStarted:
						if (const auto msg = Protocol::DecodeRadiantStart(data)) {
							std::string fills;
							for (const auto& fill : msg->fills) {
								fills += std::format(" {}={:08X}", fill.alias, fill.form);
							}
							std::string stages;
							for (const auto stage : msg->stages) {
								stages += std::format(" {}", stage);
							}
							const bool known = std::ranges::any_of(runs, [&](const auto& run) { return run.quest == msg->quest && run.playerId == msg->playerId && run.serial == msg->serial; });
							std::cout << std::format("job {:08X} run {}/{}{}: picks{}; stages{}", msg->quest, msg->playerId, msg->serial, known ? " again" : "", fills, stages) << std::endl;
							if (!known) {
								runs.push_back(*msg);
								if (msg->quest == runStage.quest && !runStageAt) {
									runStageAt = Clock::now() + std::chrono::seconds(2);
								}
							}
						}
						break;
					case Protocol::MessageType::kRadiantStage:
						if (const auto msg = Protocol::DecodeRadiantStage(data)) {
							if (runGiven && msg->quest == runGiven->quest && msg->origin == me && msg->serial == runGiven->serial && !std::ranges::contains(runGiven->stages, msg->stage)) {
								// By number, as a game sends the stages done in it (QuestStageLayout::Done), not in the order they were done.
								runGiven->stages.insert(std::ranges::upper_bound(runGiven->stages, msg->stage), msg->stage);
							}
							std::cout << std::format("job {:08X} run {}/{} stage {} by player {}", msg->quest, msg->origin, msg->serial, msg->stage, msg->playerId) << std::endl;
						}
						break;
					case Protocol::MessageType::kStoryMove:
						if (const auto msg = Protocol::DecodeStoryMove(data)) {
							std::cout << std::format("story move: player {} source {:x} step {}", msg->playerId, msg->source, static_cast<int>(msg->step)) << std::endl;
						}
						break;
					case Protocol::MessageType::kPlayerStatus:
						if (const auto msg = Protocol::DecodePlayerStatus(data)) {
							std::cout << "status: player " << msg->playerId << " hp " << int(msg->health) << " level " << msg->level << std::hex << " location " << msg->location << " cell " << msg->cell << std::dec << (msg->downed ? " downed" : "") << std::endl;
							if (msg->playerId == reviveTarget && !msg->downed && reviveAsks > 0) {
								reviveDone = true;  // up again: no more asks
							}
						}
						break;
					case Protocol::MessageType::kRevived:
						if (const auto msg = Protocol::DecodeRevive(data)) {
							std::cout << "revived by player " << msg->playerId << std::endl;
						}
						break;
					case Protocol::MessageType::kWorldTime:
						if (const auto msg = Protocol::DecodeWorldTime(data)) {
							std::cout << "time: player " << msg->playerId << " hour " << msg->gameHour << " days " << msg->daysPassed << std::hex << " ws " << msg->worldspace << " weather " << msg->weather << std::dec << std::endl;
						}
						break;
					case Protocol::MessageType::kLineSpoken:
						if (const auto msg = Protocol::DecodeLine(data)) {
							std::cout << "line: player " << msg->playerId << " speaker " << std::hex << msg->speaker << std::dec << " '" << msg->text << "'" << std::endl;
							if (msg->speaker == 0 && msg->playerId != ourId) {
								heardEvent("line", msg->playerId, names.contains(msg->playerId) ? names[msg->playerId] : std::string{}, msg->text);
							}
						}
						break;
					case Protocol::MessageType::kPinged:
						if (const auto msg = Protocol::DecodePing(data)) {
							std::cout << "ping: player " << msg->playerId << " at " << msg->x << "," << msg->y << std::endl;
						}
						break;
					case Protocol::MessageType::kMarkersFound:
						if (const auto msg = Protocol::DecodeMarkers(data)) {
							std::cout << "markers: player " << msg->playerId << " " << msg->markers.size();
							for (std::size_t i = 0; i < msg->markers.size() && i < 5; ++i) {
								std::cout << " " << std::hex << msg->markers[i].refId << ":" << int(msg->markers[i].flags) << std::dec;
							}
							std::cout << std::endl;
						}
						break;
					case Protocol::MessageType::kVoiceRelay:
						if (auto msg = Protocol::DecodeVoice(data)) {
							if (voiceBytes == 0) {
								std::cout << "voice: first piece from player " << msg->playerId << ", " << msg->data.size() << " bytes" << std::endl;
							}
							voiceBytes += msg->data.size();
							if (voiceEcho) {
								msg->playerId = 0;
								Net::Send(peer, link, Protocol::Encode(*msg, Protocol::MessageType::kVoice), false);
							}
						}
						break;
					case Protocol::MessageType::kQuestDone:
						if (const auto msg = Protocol::DecodeQuestDone(data)) {
							std::cout << "quest done: player " << msg->playerId << " " << std::hex << msg->quest << std::dec << std::endl;
						}
						break;
					case Protocol::MessageType::kPartyXp:
						if (const auto msg = Protocol::DecodeXpGain(data)) {
							std::cout << "xp: player " << msg->playerId << " " << msg->xp << std::endl;
						}
						break;
					case Protocol::MessageType::kShotFired:
						if (const auto msg = Protocol::DecodeShot(data)) {
							std::cout << "shot: player " << msg->playerId << " ref " << std::hex << msg->refId << " sound " << msg->sound << std::dec << std::endl;
						}
						break;
					case Protocol::MessageType::kActorOwners:
						if (const auto msg = Protocol::DecodeOwners(data)) {
							std::cout << "owners:";
							for (const auto& o : *msg) {
								std::cout << ' ' << std::hex << o.refId << std::dec << '=' << o.playerId;
							}
							std::cout << std::endl;
						}
						break;
					case Protocol::MessageType::kPlayerStates:
						if (const auto msg = Protocol::DecodePlayerStates(data)) {
							if (!firstHeard) {
								firstHeard = std::chrono::steady_clock::now();
							}
							playerStatesHeard += static_cast<std::uint32_t>(msg->players.size());
							for (const auto& remote : msg->players) {
								if ((!followName.empty() || social || !eventsFile.empty()) && remote.state.IsFinite()) {
									heard[remote.playerId] = remote.state;
								}
							}
						}
						break;
					case Protocol::MessageType::kActorStatesRelay:
						if (const auto msg = Protocol::DecodeActorStates(data)) {
							for (const auto& s : *msg) {
								++npcStatesHeard[s.refId];
							}
							// Print every 20th batch so the output stays readable.
							if (actorStatesSeen++ % 20 == 0) {
								std::cout << "npc states:";
								for (const auto& s : *msg) {
									std::cout << ' ' << std::hex << s.refId << std::dec << '@' << int(s.x) << ',' << int(s.y) << ' ' << int(s.speed);
								}
								std::cout << std::endl;
							}
						}
						break;
					case Protocol::MessageType::kPlayerDamaged:
						if (const auto msg = Protocol::DecodePlayerHit(data)) {
							std::cout << "damaged by player " << msg->playerId << (msg->byPlayer ? " themselves: " : "'s npc: ") << msg->damage << " (attacker " << std::hex << msg->attacker << std::dec << ")" << std::endl;
						}
						break;
					case Protocol::MessageType::kRefStateChanged:
						if (const auto msg = Protocol::DecodeRefState(data)) {
							std::cout << "ref state: " << std::hex << msg->refId << std::dec << " open=" << int(msg->open) << " locked=" << int(msg->locked) << std::endl;
						}
						break;
					case Protocol::MessageType::kWorldState:
						if (const auto msg = Protocol::DecodeWorldState(data)) {
							++worldStates;
							std::cout << "world state: " << msg->containerChanges.size() << " container changes from #" << msg->containerFirstIndex << ", " << msg->pickedUp.size() << " pickups, " << msg->refStates.size() << " ref states, " << msg->questStages.size() << " quest stages, " << msg->deadActors.size() << " dead actors:";
							for (const auto id : msg->deadActors) {
								std::cout << ' ' << std::hex << id << std::dec;
							}
							std::cout << std::endl;
						}
						break;
					case Protocol::MessageType::kSpawned:
						if (const auto msg = Protocol::DecodeSpawn(data)) {
							std::cout << std::format("spawned: player {} ref {:08X} base {:08X}", msg->playerId, msg->refId, msg->base) << std::endl;
							if (!hitRef) {
								hitRef = msg->refId;
							}
						}
						break;
					case Protocol::MessageType::kFrameKit:
						if (const auto msg = Protocol::DecodeFrameKit(data)) {
							// pieces: the kit without its core, as a game counts them (FrameKit::PiecesOf)
							std::string items;
							std::size_t pieces = 0;
							for (const auto& item : msg->kit) {
								items += std::format(" {:08X}{}", item.base, item.core ? "(core)" : "");
								pieces += item.core ? 0 : 1;
							}
							std::cout << std::format("frame kit: player {} frame {:08X} pieces {}:{}", msg->playerId, msg->spawnId, pieces, items) << std::endl;
						}
						break;
					case Protocol::MessageType::kWorkshopItem:
						if (const auto msg = Protocol::DecodeWorkshopItem(data)) {
							hearBuilt(*msg);
						}
						break;
					case Protocol::MessageType::kWorkshopItems:
						if (const auto items = Protocol::DecodeWorkshopItems(data)) {
							for (const auto& item : *items) {
								hearBuilt(item);
							}
						}
						break;
					case Protocol::MessageType::kBuiltStates:
						if (const auto msg = Protocol::DecodeBuiltStates(data)) {
							for (const auto& entry : msg->entries) {
								std::cout << std::format("built state: player {} ref {:08X} {}", msg->playerId, entry.refId, entry.open ? "open" : "closed") << std::endl;
							}
						}
						break;
					case Protocol::MessageType::kPlayerLeft:
						if (const auto msg = Protocol::DecodePlayerLeft(data)) {
							std::cout << "player left: " << msg->playerId << std::endl;
							heardEvent("leave", msg->playerId, names.contains(msg->playerId) ? names[msg->playerId] : std::string{});
							names.erase(msg->playerId);
							heard.erase(msg->playerId);
							chatWriters.Left(msg->playerId);
							if (followId == msg->playerId) {
								followId = 0;
								std::cout << "follow: they left; waiting here" << std::endl;
							}
						}
						break;
					default:
						break;
					}
				}
				break;
			case ENET_EVENT_TYPE_DISCONNECT:
				std::cout << "disconnected\n";
				return 4;
			default:
				break;
			}
		}

		const auto now = Clock::now();
		if (seconds > 0 && now - start > std::chrono::seconds(seconds)) {
			break;
		}

		if (markerAt && std::chrono::steady_clock::now() >= *markerAt && welcomed) {
			markerAt.reset();
			Net::Send(peer, link, Protocol::Encode(Protocol::MarkersFound{ 0, { { markerRef, 3 } } }, Protocol::MessageType::kReportMarkers), true);
		}

		if (reviveAt && std::chrono::steady_clock::now() >= *reviveAt && welcomed) {
			reviveAt.reset();
			if (!reviveDone && reviveAsks < 15) {
				++reviveAsks;
				std::cout << "asking to help player " << reviveTarget << " up (" << reviveAsks << ")" << std::endl;
				Net::Send(peer, link, Protocol::Encode(Protocol::Revive{ reviveTarget }, Protocol::MessageType::kRevive), true);
				reviveAt = std::chrono::steady_clock::now() + std::chrono::seconds(2);
			}
		}

		if (hitAt && std::chrono::steady_clock::now() >= *hitAt && welcomed) {
			hitAt.reset();
			std::cout << "reporting player hit" << std::endl;
			Net::Send(peer, link, Protocol::Encode(hitPlayer, Protocol::MessageType::kPlayerHit), true);
		}

		// --rejoin-loop: gone as soon as welcomed, and back (the hello is sent again on connecting).
		if (welcomed && rejoins > 0) {
			--rejoins;
			std::cout << "leaving to join again (" << rejoins << " more after this)" << std::endl;
			enet_peer_disconnect_now(peer, 0);
			welcomed = false;
			peer = enet_host_connect(host, &address, Protocol::CHANNEL_COUNT, 0);
			if (!peer) {
				std::cerr << "enet connect failed\n";
				return 1;
			}
			continue;
		}

		if (welcomed && takeBackFrom && takeBackHeard && now - *takeBackHeard >= std::chrono::seconds(takeBackAfter)) {
			const Protocol::ContainerChange take{ takeBackFrom->container, takeBackItem, -takeBackCount, takeBackFrom->builder };
			std::cout << "asking for the " << takeBackCount << " of " << std::hex << takeBackItem << " put in " << take.container << std::dec << " back" << std::endl;
			Net::Send(peer, link, Protocol::Encode(take, Protocol::MessageType::kReportContainer), true);
			takeBackFrom.reset();
		}
		if (welcomed && ownPiece && !ownPieceAt) {
			ownPieceAt = now;
			ownPiece->x += cx;
			ownPiece->y += cy;
			ownPiece->z += cz;
			Net::Send(peer, link, Protocol::Encode(ownPiece->Placed(), Protocol::MessageType::kReportWorkshopItem), true);
			Net::Send(peer, link, Protocol::Encode(ownPiece->Powered(), Protocol::MessageType::kReportWorkshopPower), true);
			std::cout << std::format("own piece built: ref {:08X} base {:08X}", OwnPiece::REF, ownPiece->base) << std::endl;
		}
		if (welcomed && ownPieceAt && ownPiece->scrapSeconds > 0) {
			if (!ownPieceMoved && now - *ownPieceAt >= std::chrono::seconds(ownPiece->moveSeconds)) {
				ownPieceMoved = true;
				Net::Send(peer, link, Protocol::Encode(ownPiece->Moved(), Protocol::MessageType::kReportWorkshopItem), true);
				std::cout << "own piece moved" << std::endl;
			}
			if (!ownPieceScrapped && now - *ownPieceAt >= std::chrono::seconds(ownPiece->scrapSeconds)) {
				ownPieceScrapped = true;
				Net::Send(peer, link, Protocol::Encode(ownPiece->Scrapped(), Protocol::MessageType::kReportWorkshopItem), true);
				std::cout << "own piece scrapped" << std::endl;
			}
		}
		for (auto& due : builtPresses) {
			if (welcomed && !due.done && due.at && now >= *due.at) {
				due.done = true;
				Net::Send(peer, link, Protocol::Encode(due.say, Protocol::MessageType::kReportActivation), true);
				std::cout << std::format("pressed built: player {} ref {:08X} want {}", due.say.builder, due.say.refId, static_cast<int>(due.say.want)) << std::endl;
			}
		}
		if (welcomed && storyLands && now >= *storyLands) {
			storyLands.reset();
			storyMove.step = Protocol::StoryStep::kLanded;
			storyMove.cell = cell;
			storyMove.worldspace = cell ? 0 : worldspace;
			storyMove.x = cx;
			storyMove.y = cy;
			storyMove.z = cz;
			Net::Send(peer, link, Protocol::Encode(storyMove, Protocol::MessageType::kReportStoryMove), true);
			std::cout << "story move landed" << std::endl;
		}

		if (welcomed && runStageAt && now >= *runStageAt) {
			runStageAt.reset();
			const auto run = std::ranges::find(runs, runStage.quest, &Protocol::RadiantStart::quest);
			Net::Send(peer, link, Protocol::Encode(Protocol::RadiantStage{ 0, run->quest, run->playerId, run->serial, runStage.stage }, Protocol::MessageType::kReportRadiantStage), true);
			std::cout << std::format("job {:08X} run {}/{}: stage {} reported", run->quest, run->playerId, run->serial, runStage.stage) << std::endl;
			runStage.quest = 0;
		}
		if (welcomed && runGiveAt && now >= *runGiveAt) {
			runGiveAt.reset();
			runGive.serial = 1;
			Net::Send(peer, link, Protocol::Encode(runGive, Protocol::MessageType::kReportRadiantStart), true);
			std::cout << std::format("job {:08X}: given by the bot", runGive.quest) << std::endl;
			runGiven = std::exchange(runGive, {});
		}

		// --quest: the stages after the first, each a gap after the one before it
		if (welcomed) {
			reportQuestStage(now);
		}

		// --frame-kit-later: the frame's pieces after a change, as a game sends them again when its frame's change
		if (welcomed && frame && frameKitLater && frameSharedAt && now - *frameSharedAt >= std::chrono::seconds(frameKitLater->seconds)) {
			Net::Send(peer, link, Protocol::Encode(Protocol::FrameKit{ 0, frame->spawnId, frameKitLater->kit }, Protocol::MessageType::kReportFrameKit), true);
			std::cout << "frame kit sent: " << frameKitLater->kit.size() << " items (later)" << std::endl;
			frameKitLater.reset();
		}

		// --climb: what is due of it, then the status every 2 s and the frame's state every second while it stands shared
		if (welcomed && climb) {
			const auto at = std::chrono::duration_cast<ClimbArgs::Ms>(now - climbFrom);
			while (!climbSteps.empty() && climbSteps.front().at <= at) {
				using ClimbArgs::Tell;
				const auto tell = climbSteps.front().tell;
				climbSteps.erase(climbSteps.begin());
				const auto sendStatus = [&](std::string_view a_said) {
					Net::Send(peer, link, Protocol::Encode(climbStatus, Protocol::MessageType::kReportStatus), true);
					climbStatusAt = now;
					std::cout << "climb: " << a_said << std::endl;
				};
				const auto sendKit = [&](std::vector<Protocol::LentItem> a_kit) {
					std::cout << "frame kit sent: " << a_kit.size() << " items (climb)" << std::endl;
					Net::Send(peer, link, Protocol::Encode(Protocol::FrameKit{ 0, frame->spawnId, std::move(a_kit) }, Protocol::MessageType::kReportFrameKit), true);
				};
				switch (tell) {
				case Tell::kGear:
				case Tell::kGearEntering:
				case Tell::kGearIn:
				case Tell::kGearOut:
					{
						const auto items = ClimbArgs::Items(climbGear, *frameKit, tell);
						Net::Send(peer, link, Protocol::Encode(Protocol::Equipment{ 0, items }, Protocol::MessageType::kEquipment), true);
						std::cout << "climb: gear told, " << items.size() << " items" << std::endl;
					}
					break;
				case Tell::kIn:
					climbStatus.powerArmor = true;
					climbStatus.powerArmorFrame = frame->base;
					sendStatus("getting in");
					break;
				case Tell::kKitEmpty:
					sendKit(ClimbArgs::CoreOnly(*frameKit));
					break;
				case Tell::kFrameGone:
					Net::Send(peer, link, Protocol::EncodeRelease({ frame->spawnId }), true);
					std::cout << "climb: in, the frame let go of" << std::endl;
					break;
				case Tell::kLeaving:
					climbStatus.leavingArmor = true;
					sendStatus("getting out");
					break;
				case Tell::kOut:
					climbStatus.powerArmor = climbStatus.leavingArmor = false;
					climbStatus.powerArmorFrame = 0;
					climbStatus.parked = Protocol::ParkedFrame{ frame->base, 0, cell, cell ? 0 : worldspace, cx + 150.0f, cy, cz, 0.0f };
					sendStatus("out");
					break;
				case Tell::kFrameAgain:
					Net::Send(peer, link, Protocol::Encode(Protocol::Spawn{ 0, frame->spawnId, frame->base, cell, cell ? 0 : worldspace, cx + 150.0f, cy, cz, 0.0f }, Protocol::MessageType::kReportSpawn), true);
					std::cout << std::format("frame shared: spawn {:08X} base {:08X} (climb)", frame->spawnId, frame->base) << std::endl;
					break;
				case Tell::kKitAgain:
					sendKit(*frameKit);
					break;
				}
			}
			if (now - climbStatusAt >= std::chrono::seconds(2)) {
				climbStatusAt = now;
				Net::Send(peer, link, Protocol::Encode(climbStatus, Protocol::MessageType::kReportStatus), true);
			}
			if (ClimbArgs::Shared(*climb, at) && now - climbFrameAt >= std::chrono::seconds(1)) {
				climbFrameAt = now;
				Protocol::ActorState stands;
				stands.refId = frame->spawnId;
				stands.cell = cell;
				stands.worldspace = cell ? 0 : worldspace;
				stands.x = cx + 150.0f;
				stands.y = cy;
				stands.z = cz;
				Net::Send(peer, link, Protocol::Encode(std::vector<Protocol::ActorState>{ stands }, Protocol::MessageType::kActorStates), false);
			}
		}

		if (welcomed && voiceSilence && now >= nextVoice) {
			nextVoice = now + std::chrono::milliseconds(100);
			Net::Send(peer, link, Protocol::Encode(Protocol::VoiceData{ 0, SilencePacket(2400) }, Protocol::MessageType::kVoice), false);
		}

		if (welcomed && now >= nextSend) {
			nextSend = now + std::chrono::milliseconds(33);  // 30 Hz like the game client

			// Move around the circle at --speed (walk ~150, run ~370 units/s) for 4 s, then stand for 3 s,
			// so both locomotion start and stop get exercised.
			const float elapsed = std::chrono::duration<float>(now - start).count();
			const float dt = std::chrono::duration<float>(now - lastStep).count();
			lastStep = now;
			const bool  walking = std::fmod(elapsed, 7.0f) < 4.0f;

			if (walking) {
				angle += dt * walkSpeed / radius;
			}
			const float a = angle;

			Protocol::PlayerState state;
			state.sequence = ++sequence;
			state.cell = cell;
			state.sentMs = Protocol::SentMs(now);
			state.pitch = Protocol::PackPitch(pitch);
			state.worldspace = cell ? 0 : worldspace;
			state.x = cx + radius * std::sin(a);
			state.y = cy + radius * std::cos(a);
			state.z = cz;

			// --follow: towards them instead of round the circle.
			float followSpeed = 0.0f;
			if (!followName.empty()) {
				if (followId == 0) {
					for (const auto& [id, theirName] : names) {
						if (heard.contains(id) && (followName == "any" || sameName(theirName, followName))) {
							followId = id;
							std::cout << "follow: following player " << id << std::endl;
							if (!placed) {
								BotFollow::Arrive(mover, heard[id]);
								placed = true;
							}
							break;
						}
					}
				}
				if (const auto it = heard.find(followId); followId != 0 && it != heard.end()) {
					const auto step = BotFollow::Advance(mover, it->second, std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::duration<float>(dt)), walkSpeed);
					followSpeed = step.speed;
					if (step.moved) {
						std::cout << "follow: through a door after them, cell " << std::hex << mover.cell << " worldspace " << mover.worldspace << std::dec << std::endl;
					} else if (sequence % 60 == 0 && mover.elsewhere.count() == 0) {  // every 2 s
						std::cout << "follow: " << std::lround(step.distance) << " units from them" << std::endl;
					}
				}
				state.cell = mover.cell;
				state.worldspace = mover.worldspace;
				state.x = mover.x;
				state.y = mover.y;
				state.z = mover.z;
			} else if (stroll) {
				// The market: round the places a person can walk between, not round the circle.
				std::vector<MarketWalk::Place> others;
				for (const auto& [id, them] : heard) {
					if (id != ourId && them.cell == mover.cell && them.worldspace == mover.worldspace) {
						others.push_back({ them.x, them.y, them.z });
					}
				}
				const bool wasWalking = stroller.Walking();
				const auto& pose = stroller.Step(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::duration<float>(dt)), walkSpeed, others);
				if (stroller.Walking() != wasWalking) {
					std::cout << "stroll: " << (stroller.Walking() ? "walking to place " : "standing at place ") << int(stroller.Walking() ? stroller.Towards() : stroller.At()) << std::endl;
				}
				followSpeed = pose.speed;
				mover.x = state.x = pose.x;
				mover.y = state.y = pose.y;
				mover.z = state.z = pose.z;
				mover.heading = pose.heading;
			}

			// Optional jump 1 s into the standing phase: 0.8 s arc, 60 units high.
			const float standTime = std::fmod(elapsed, 7.0f) - 4.0f;
			if (jump && standTime > 1.0f && standTime < 1.8f) {
				const float t = (standTime - 1.0f) / 0.8f;
				state.z += 60.0f * std::sin(t * std::numbers::pi_v<float>);
				state.flags |= Protocol::kInAir;
				if (t < 0.5f) {
					state.flags |= Protocol::kJumping;
				}
			}
			state.heading = a + std::numbers::pi_v<float> / 2;  // tangent to the circle
			if (shootIn && !walking) {
				state.heading = std::atan2(cx - state.x, cy - state.y);
			}
			state.speed = walking ? walkSpeed : 0.0f;
			// ActorState::moveMode: 0x01 forward, 0x40 walking, 0x80 running.
			state.moveMode = walking ? (walkSpeed > 200.0f ? 0x81 : 0x41) : 0;
			if (!followName.empty() || stroll) {
				state.heading = mover.heading;
				state.speed = followSpeed;
				state.moveMode = followSpeed > 0.0f ? (followSpeed > 200.0f ? 0x81 : 0x41) : 0;
			}
			// --replay: the recording's sample instead of the circle, the whole of it (flags too: a recorded jump is its own)
			if (!replay.empty()) {
				const auto playedMs = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count());
				const auto s = *Replay::At(replay, playedMs, replayLoop);
				const auto& first = replay.front();
				state.x = replayOffset ? cx + (s.x - first.x) : s.x;
				state.y = replayOffset ? cy + (s.y - first.y) : s.y;
				state.z = replayOffset ? cz + (s.z - first.z) : s.z;
				state.heading = s.headingDeg * std::numbers::pi_v<float> / 180.0f;
				state.speed = s.speed;
				state.moveMode = s.moveMode;
				state.flags = s.flags;
				state.direction = s.direction;
				state.pitch = Protocol::PackPitch(s.pitchDeg);
				if (!replayToldDone && Replay::Done(replay, playedMs, replayLoop)) {
					replayToldDone = true;
					std::cout << "replay done: " << replay.size() << " samples over " << replay.back().ms << " ms" << std::endl;
				}
			}
			if (reviveTarget && !reviveSent && sequence >= REVIVE_AFTER) {
				reviveSent = true;
				Net::Send(peer, link, Protocol::Encode(Protocol::Revive{ reviveTarget }, Protocol::MessageType::kRevive), true);
				std::cout << "helped up player " << reviveTarget << std::endl;
			}
			// --climb: by the frame, which faces north at --x + 150
			if (climb) {
				const auto place = ClimbArgs::Where(*climb, std::chrono::duration_cast<ClimbArgs::Ms>(now - climbFrom));
				state.x = cx + 150.0f;
				state.y = cy - place.behind;
				state.z = cz;
				state.heading = 0.0f;
				state.speed = place.walking ? ClimbArgs::WALK : 0.0f;
				state.moveMode = place.walking ? 0x41 : 0;
				state.flags = climbGear.drawn ? Protocol::kWeaponDrawn : Protocol::kNone;
			}
			// The shots due by this send and by the last: one goes out as the whole number rises.
			const bool shoot = shootWeapon && !walking && std::floor((sequence + 1) * shootRate / 30.0) > std::floor(sequence * shootRate / 30.0);
			if (timeHour >= 0.0f && sequence % 150 == 1) {
				const float hour = static_cast<float>(std::fmod(timeDays, 1.0) * 24.0);
				Net::Send(peer, link, Protocol::Encode(Protocol::WorldTime{ 0, hour, static_cast<float>(timeDays), worldspace, timeWeather }, Protocol::MessageType::kReportTime), false);
				timeDays += timeStep / 24.0;
			}
			if (shootWeapon) {
				state.flags |= Protocol::kWeaponDrawn;
			}
			// --lines-file: what was added since the last look, a whole line at a time (one being written is left for the next).
			if (!linesFile.empty() && sequence % 6 == 3) {
				if (std::ifstream file{ linesFile, std::ios::binary }) {
					file.seekg(0, std::ios::end);
					const auto size = static_cast<std::streamoff>(file.tellg());
					if (!linesStarted || size < linesRead) {
						// The first look, or a file written anew: only what comes after this is said.
						linesStarted = true;
						linesRead = size;
					} else if (size > linesRead) {
						std::string added(static_cast<std::size_t>(size - linesRead), '\0');
						file.seekg(linesRead);
						file.read(added.data(), static_cast<std::streamsize>(added.size()));
						const auto whole = added.rfind('\n');
						if (file && whole != std::string::npos) {
							linesRead += static_cast<std::streamoff>(whole + 1);
							std::string_view rest{ added.data(), whole + 1 };
							while (!rest.empty()) {
								const auto end = rest.find('\n');
								if (const auto entry = BotLines::Parse(rest.substr(0, end))) {
									if (entry->chat) {
										chatWaiting.push_back(entry->text);
									} else {
										linesWaiting.push_back(*entry);
										silence.Spoken();
									}
								}
								rest.remove_prefix(end + 1);
							}
						}
					}
				}
			}
			// --events-file: who is within earshot, every five seconds (their names, by a comma).
			if (!eventsFile.empty() && welcomed && sequence % 150 == 20) {
				const BotSocial::Where here{ mover.cell, mover.worldspace, mover.x, mover.y, mover.z };
				std::string inEarshot;
				for (const auto& [id, them] : heard) {
					if (id != ourId && names.contains(id) && BotSocial::Hears(here, { them.cell, them.worldspace, them.x, them.y, them.z })) {
						inEarshot += (inEarshot.empty() ? "" : ",") + names[id];
					}
				}
				heardEvent("near", ourId, {}, inEarshot);
			}
			// One line every half second: the server takes one each quarter second from a player and drops what comes sooner.
			if (!linesWaiting.empty() && sequence % 15 == 7) {
				const auto line = BotLines::ToLine(linesWaiting.front(), sessionTable);
				linesWaiting.pop_front();
				// --social: aloud only to someone near enough to hear; with nobody near, the words go to the text chat.
				const BotSocial::Where here{ mover.cell, mover.worldspace, mover.x, mover.y, mover.z };
				const bool someoneNear = std::ranges::any_of(heard, [&](const auto& a_entry) {
					const auto& them = a_entry.second;
					return a_entry.first != ourId && BotSocial::Hears(here, { them.cell, them.worldspace, them.x, them.y, them.z });
				});
				// Anyone who wrote in the text chat a short while ago and is too far to hear: the line is owed there too
				// (near enough counts the other bot players; a player across the map who typed "hi" heard nothing). Anyone,
				// not only who wrote last: a bot player beside us that answered in between does not hide who asked.
				const bool owedInChat = social && chatWriters.OwedInChat(std::chrono::steady_clock::now(), [&](const std::uint32_t a_player) {
					const auto them = heard.find(a_player);
					return them != heard.end() && BotSocial::Hears(here, { them->second.cell, them->second.worldspace, them->second.x, them->second.y, them->second.z });
				});
				if (social && someoneNear && owedInChat) {
					chatWaiting.push_back(line.text);
					std::cout << "who asked is out of earshot: also typed '" << line.text << "'" << std::endl;
				}
				if (social && !someoneNear) {
					chatWaiting.push_back(line.text);
					std::cout << "nobody near: typed '" << line.text << "'" << std::endl;
				} else {
					Net::Send(peer, link, Protocol::Encode(line, Protocol::MessageType::kReportLine), true);
					std::cout << "said: " << (line.info ? "recorded" : "typed") << " '" << line.text << "'" << std::endl;
				}
			}
			if (auto own = silence.Due(std::chrono::steady_clock::now())) {
				std::cout << "nobody spoke for it: its own answer" << std::endl;
				chatWaiting.push_back(std::move(*own));
			}
			// --social: one line of text chat about every two seconds (the server takes five in ten from a player).
			if (!chatWaiting.empty() && sequence % 66 == 11) {
				auto text = std::move(chatWaiting.front());
				chatWaiting.pop_front();
				if (text.size() > Protocol::MAX_ONLINE_CHAT_LENGTH) {
					text.resize(Protocol::MAX_ONLINE_CHAT_LENGTH);
				}
				Net::Send(peer, link, Protocol::Encode(Protocol::ChatLine{ 0, text }, Protocol::MessageType::kOnlineChat), true);
				std::cout << "typed: " << text << std::endl;
			}
			if (sayRef && sequence % 90 == 5) {
				const auto text = std::format("Test line {} - can you hear me?", ++linesSaid);
				Net::Send(peer, link, Protocol::Encode(Protocol::Line{ 0, *sayRef, text }, Protocol::MessageType::kReportLine), true);
			}
			if (talkRef && sequence % 60 == 1) {
				Net::Send(peer, link, Protocol::Encode(std::vector<Protocol::ActorClaim>{ { talkRef, Protocol::ClaimReason::kInteract } }), true);
			}
			if (shoot) {
				Net::Send(peer, link, Protocol::Encode(Protocol::Shot{ 0, ownRef }, Protocol::MessageType::kReportShot), false);
				if (hitRef && hitsLeft) {
					// As a game whose player hit its copy of the NPC: a numbered damage, for the game that runs it to take off.
					--hitsLeft;
					Net::Send(peer, link, Protocol::Encode(Protocol::ActorHealth{ .refId = hitRef, .health = hitShare, .seq = ++hitSeq }, Protocol::MessageType::kReportDamage), true);
					if (!hitsLeft) {
						std::cout << "hits: all " << hitSeq << " on " << std::hex << hitRef << std::dec << " reported" << std::endl;
					}
				}
			}
			if (flood != Flood::kNone && floodSent < floodCount) {
				if (flood == Flood::kClaims) {
					std::vector<Protocol::ActorClaim> claims;
					for (; claims.size() < FLOOD_CLAIMS_PER_PACKET && floodSent < floodCount; ++floodSent) {
						claims.push_back({ floodFrom + floodSent, Protocol::ClaimReason::kUnowned });
					}
					Net::Send(peer, link, Protocol::Encode(claims), true);
				}
				for (std::uint32_t n = 0; flood != Flood::kClaims && n < FLOOD_PER_SEND && floodSent < floodCount; ++n, ++floodSent) {
					const auto ref = floodFrom + floodSent;
					if (flood == Flood::kKills) {
						Net::Send(peer, link, Protocol::Encode(Protocol::ActorDeath{ ref, 0, true }, Protocol::MessageType::kReportDeath), true);
					} else if (flood == Flood::kLoot) {
						Net::Send(peer, link, Protocol::Encode(Protocol::ContainerChange{ ref, 0x0000000F, -1 }, Protocol::MessageType::kReportContainer), true);
					} else {
						Net::Send(peer, link, Protocol::Encode(Protocol::RefPickedUp{ ref }, Protocol::MessageType::kReportPickup), true);
					}
				}
				if (floodSent == floodCount) {
					std::cout << "flood: all " << floodCount << " sent" << std::endl;
				}
			}
			// --ride: aboard the vertibird, which is flown as a game that made it runs it: its states beside our own.
			if (ride) {
				if (!rideFrom) {
					rideFrom = now;
					Net::Send(peer, link, Protocol::Encode(Protocol::Spawn{ 0, ride->spawnId, ride->base, cell, cell ? 0 : worldspace, cx, cy + flight.away, cz, std::numbers::pi_v<float> / 2 }, Protocol::MessageType::kReportSpawn), true);
					std::cout << std::format("ride: spawn {:08X} base {:08X} shared", ride->spawnId, ride->base) << std::endl;
				}
				flight.radius = radius;
				flight.speed = walkSpeed;
				const auto at = RideArgs::Where(flight, std::chrono::duration<float>(now - *rideFrom).count());
				if (at.aboard != rideAboard) {
					rideAboard = at.aboard;
					Net::Send(peer, link, Protocol::Encode(at.aboard ? Protocol::Ride{ 0, Protocol::RideSeat::kGunner, ride->spawnId, rideAlias ? rideAlias->quest : 0, rideAlias ? rideAlias->alias : std::uint16_t{ 0 } } : Protocol::Ride{}, Protocol::MessageType::kReportRide), true);
					std::cout << (at.aboard ? "ride: aboard" : "ride: off") << std::endl;
				}
				if (at.flying != rideFlying) {
					rideFlying = at.flying;
					std::cout << (at.flying ? "ride: takes off" : "ride: landed") << std::endl;
				}
				Protocol::ActorState bird;
				bird.refId = ride->spawnId;
				bird.cell = state.cell;
				bird.worldspace = state.worldspace;
				bird.x = cx + at.x;
				bird.y = cy + flight.away + at.y;
				bird.z = cz + at.z;
				bird.heading = at.heading;
				bird.speed = at.speed;
				bird.moveMode = at.speed > 1.0f ? 0x81 : 0;
				bird.sentMs = state.sentMs;
				if (sequence % 3 != 0) {
					Net::Send(peer, link, Protocol::Encode(std::vector<Protocol::ActorState>{ bird }, Protocol::MessageType::kActorStates), false);
				}
				// Aboard we are where its door is, sitting as the engine has a rider sit; off it we stand beside it.
				state.x = bird.x + (at.aboard ? 0.0f : 300.0f);
				state.y = bird.y - (at.aboard ? 0.0f : 200.0f);
				state.z = bird.z;
				state.heading = at.heading;
				state.speed = at.aboard ? at.speed : 0.0f;
				state.moveMode = 0;
			}
			if (ownRef) {
				// We walk the NPC instead; our own player stays put far away.
				Protocol::ActorState npc;
				npc.refId = ownRef;
				npc.cell = state.cell;
				npc.worldspace = state.worldspace;
				npc.x = state.x;
				npc.y = state.y;
				npc.z = state.z;
				npc.heading = state.heading;
				npc.speed = state.speed;
				npc.moveMode = state.moveMode;
				npc.flags = state.flags & Protocol::kWeaponDrawn;
				npc.sentMs = state.sentMs;  // sampled with our own state: the copies draw it by our clock (MirrorClock.h)
				// Like the game: 20 a second near players (2 of every 3 sends), else 10.
				if (npcSlow ? sequence % 3 == 0 : sequence % 3 != 0) {
					Net::Send(peer, link, Protocol::Encode(std::vector<Protocol::ActorState>{ npc }, Protocol::MessageType::kActorStates), false);
				}
				state.x = state.y = 0.0f;
			}
			// A follower with no place of its own yet is nowhere: no state until it has heard them.
			if (followName.empty() || placed) {
				Net::Send(peer, link, Protocol::Encode(state), false);
			}
		}
	}

	if (voiceBytes) {
		std::cout << "voice: " << voiceBytes << " bytes heard" << std::endl;
	}
	if (worldStates) {
		std::cout << "world states: " << worldStates << std::endl;
	}
	if (firstHeard) {
		const float heardFor = std::chrono::duration<float>(std::chrono::steady_clock::now() - *firstHeard).count();
		std::cout << "rates: player states " << std::lround(playerStatesHeard / heardFor) << "/s, npc states/s:";
		for (const auto& [ref, count] : npcStatesHeard) {
			std::cout << ' ' << std::hex << ref << std::dec << '=' << std::lround(count / heardFor);
		}
		std::cout << std::endl;
	}
	enet_peer_disconnect(peer, 0);
	enet_host_flush(host);
	enet_host_destroy(host);
	Net::Shutdown();
	if (!everWelcomed) {
		std::cout << "never welcomed" << std::endl;
		return 5;
	}
	return 0;
}

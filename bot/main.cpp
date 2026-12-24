// Test client that pretends to be a player: connects to a server and walks in a circle.
//
//   F4MPBot --server 127.0.0.1:7779 --name Bot --cell 0 --worldspace 0000003C
//           --x -80352 --y 89600 --z 7790 [--radius 300] [--speed 150] [--content-hash HEX] [--seconds N]
//           [--pitch DEGREES]  (aims up (+) or down (-))
//           [--shoot WEAPONHEX]  (holds the weapon out and reports shots; with --own, the NPC's)
//           [--status-health PERCENT] [--ping 1] [--xp N]  [--time HOUR --weather HEX [--time-step HOURS]]  (health in the status sent after joining, an "over here", a kill XP report)
//           [--quest-done QUESTHEX]  (reports completing this quest once welcomed)
//           [--downed 1] [--revive PLAYERID]  (status says the bot is down; helps that player up once welcomed)
//           [--voice-echo 1]  (sends every piece of voice it hears back as its own)
//           [--voice-silence 1]  (talks: Steam voice packets holding 100 ms of silence, 10 a second)
//           [--marker REFHEX]  (reports discovering this map marker once welcomed)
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
//           [--identity HEX]  (sent in Hello; the server gives the same identity the same player ID again)
//           [--npc-slow 1]  (with --own: the NPC sends 10 states a second, like one far from every player, instead of 20)
//           [--hit-player ID:DAMAGE:ATTACKERHEX|p]  (reports hitting that player once they are in the game)
//           [--found-dead REFHEX]  (reports this NPC found already dead in the bot's save, as the host's game does; only the host's game is believed over the NPC's runner)
//           [--flood kills|loot|pickups|claims:COUNT[:FROMHEX]]  (abuse: once welcomed, reports COUNT made-up references (from FROMHEX on, default
//                                                       00A00000; give each flooding bot its own) killed, looted
//                                                       (one taken from each), picked up or claimed, 10 a send (300 a second;
//                                                       claims 32 a packet), to show the server's per-player shares hold)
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

#include "ApprovedLooks.h"
#include "BotFollow.h"
#include "MarketWalk.h"
#include "MarketWalkTable.h"
#include "BotLines.h"
#include "BotSocial.h"
#include "JoinProof.h"
#include "Net.h"
#include "Protocol.h"
#include "SessionFile.h"

#include <set>
#include <deque>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iterator>
#include <iostream>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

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
	std::uint32_t shootWeapon = 0;  // hold this weapon drawn and fire it twice a second while standing
	int           statusHealth = 100;
	bool          statusDowned = false;
	bool          statusOpening = false;  // status says the bot hasn't left Vault 111 yet
	std::uint64_t identity = 0;           // Hello::identity: the same value comes back as the same player
	bool          voiceEcho = false;
	bool          voiceSilence = false;
	std::uint32_t markerRef = 0;
	std::uint64_t voiceBytes = 0;
	std::uint32_t reviveTarget = 0;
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
	Protocol::QuestStage questStage;  // report this quest stage once welcomed (quest 0 = none)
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
			// quest:stage, hex:decimal
			const auto colon = value.find(':');
			ok = colon != std::string_view::npos && ParseNumber(value.substr(0, colon), questStage.quest, 16) && ParseNumber(value.substr(colon + 1), questStage.stage);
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
		} else {
			ok = false;
		}
		if (!ok) {
			std::cerr << "bad argument: " << key << ' ' << value << '\n';
			return 2;
		}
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
	const auto start = Clock::now();
	auto       nextSend = start;
	auto       nextVoice = start;
	auto       lastStep = start;
	float      angle = 0.0f;  // position on the circle, radians
	bool       welcomed = false;
	bool       everWelcomed = false;  // (--rejoin-loop can end waiting for a welcome)
	std::uint32_t sequence = 0;
	Protocol::Hello sentHello;  // kept to say again with the answer to a password challenge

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
				sentHello = Protocol::Hello{ .contentHash = contentHash, .name = name, .password = password, .appearance = appearance, .world = world, .identity = identity, .plugins = plugins };
				Net::Send(peer, Protocol::Encode(sentHello), true);
				break;
			case ENET_EVENT_TYPE_RECEIVE:
				{
					const std::span<const std::uint8_t> data{ event.packet->data, event.packet->dataLength };
					switch (Protocol::PeekType(data).value_or(Protocol::MessageType{})) {
					case Protocol::MessageType::kChallenge:
						// A server holding a password wants it proved: the hello again, with the answer in place of the password.
						if (const auto msg = Protocol::DecodeChallenge(data)) {
							const auto key = JoinProof::DeriveKey(password, msg->salt);
							const auto answer = key ? JoinProof::Answer(*key, msg->nonce) : std::nullopt;
							if (answer) {
								auto hello = sentHello;
								hello.password.clear();
								hello.proof.assign(answer->begin(), answer->end());
								Net::Send(peer, Protocol::Encode(hello), true);
							}
						}
						break;
					case Protocol::MessageType::kWelcome:
						if (const auto msg = Protocol::DecodeWelcome(data)) {
							std::cout << "welcomed as player " << msg->playerId << " in session " << std::hex << msg->sessionId << std::dec << (msg->friendlyFire ? " (friendly fire)" : "") << (msg->sharedStory ? " (shared story)" : "") << std::endl;
							welcomed = true;
							everWelcomed = true;
							ourId = msg->playerId;
							chat.ourName = name;
							heardEvent("welcome", ourId, name);
							welcomedAt = std::chrono::steady_clock::now();
							if (shootWeapon) {
								Net::Send(peer, Protocol::Encode(Protocol::Equipment{ 0, { shootWeapon } }, Protocol::MessageType::kEquipment), true);
							}
							{
								Protocol::PlayerStatus status{ 0, 0x0001F228, 0, static_cast<std::uint8_t>(statusDowned ? 0 : statusHealth), statusLevel, statusDowned, statusOpening };
								status.character = character;
								Net::Send(peer, Protocol::Encode(status, Protocol::MessageType::kReportStatus), true);
							}
							if (reviveTarget) {
								Net::Send(peer, Protocol::Encode(Protocol::Revive{ reviveTarget }, Protocol::MessageType::kRevive), true);
							}
							if (sendPing) {
								Net::Send(peer, Protocol::Encode(Protocol::Ping{ 0, cell, cell ? 0 : worldspace, cx + 2000.0f, cy, cz }, Protocol::MessageType::kPing), true);
							}
							if (xpGain > 0.0f) {
								Net::Send(peer, Protocol::Encode(Protocol::XpGain{ 0, xpGain }, Protocol::MessageType::kReportXp), true);
							}
							if (markerRef) {
								Net::Send(peer, Protocol::Encode(Protocol::MarkersFound{ 0, { { markerRef, 3 } } }, Protocol::MessageType::kReportMarkers), true);
							}
							if (questDone) {
								Net::Send(peer, Protocol::Encode(Protocol::QuestDone{ 0, questDone }, Protocol::MessageType::kReportQuestDone), true);
							}
							if (questStage.quest) {
								std::cout << "reporting quest stage\n";
								Net::Send(peer, Protocol::Encode(questStage, Protocol::MessageType::kReportQuestStage), true);
							}
							if (ownRef) {
								std::cout << "claiming npc\n";
								Net::Send(peer, Protocol::Encode(std::vector<Protocol::ActorClaim>{ { ownRef, Protocol::ClaimReason::kCompanion } }), true);
							}
							if (doorState.refId) {
								std::cout << "reporting door state\n";
								Net::Send(peer, Protocol::Encode(doorState, Protocol::MessageType::kReportRefState), true);
							}
							if (pickupRef) {
								std::cout << "reporting pickup\n";
								Net::Send(peer, Protocol::Encode(Protocol::RefPickedUp{ pickupRef }, Protocol::MessageType::kReportPickup), true);
							}
							if (lootContainer) {
								std::cout << "reporting container change\n";
								Net::Send(peer, Protocol::Encode(Protocol::ContainerChange{ lootContainer, lootItem, lootCount }, Protocol::MessageType::kReportContainer), true);
							}
							if (healthRef) {
								std::cout << "reporting health of " << std::hex << healthRef << std::dec << " = " << healthValue << '\n';
								Net::Send(peer, Protocol::Encode(Protocol::ActorHealth{ healthRef, healthValue }, Protocol::MessageType::kReportHealth), true);
							}
							if (killRef) {
								std::cout << "reporting kill of " << std::hex << killRef << std::dec << '\n';
								Net::Send(peer, Protocol::Encode(Protocol::ActorDeath{ killRef, 0, true }, Protocol::MessageType::kReportDeath), true);
							}
							if (foundDeadRef) {
								std::cout << "reporting " << std::hex << foundDeadRef << std::dec << " found dead\n";
								Net::Send(peer, Protocol::Encode(Protocol::ActorDeath{ .refId = foundDeadRef, .foundDead = true }, Protocol::MessageType::kReportDeath), true);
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
							// Players already here are announced right after our Welcome, so this
							// covers a target who joined before us as well as one who joins later.
							if (hitPlayer.playerId == msg->playerId && !hitSent) {
								hitSent = true;
								std::cout << "reporting player hit" << std::endl;
								Net::Send(peer, Protocol::Encode(hitPlayer, Protocol::MessageType::kPlayerHit), true);
							}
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
					case Protocol::MessageType::kPlayerStatus:
						if (const auto msg = Protocol::DecodePlayerStatus(data)) {
							std::cout << "status: player " << msg->playerId << " hp " << int(msg->health) << " level " << msg->level << std::hex << " location " << msg->location << " cell " << msg->cell << std::dec << (msg->downed ? " downed" : "") << std::endl;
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
								Net::Send(peer, Protocol::Encode(*msg, Protocol::MessageType::kVoice), false);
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
					enet_packet_destroy(event.packet);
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

		if (welcomed && voiceSilence && now >= nextVoice) {
			nextVoice = now + std::chrono::milliseconds(100);
			Net::Send(peer, Protocol::Encode(Protocol::VoiceData{ 0, SilencePacket(2400) }, Protocol::MessageType::kVoice), false);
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
			state.speed = walking ? walkSpeed : 0.0f;
			// ActorState::moveMode: 0x01 forward, 0x40 walking, 0x80 running.
			state.moveMode = walking ? (walkSpeed > 200.0f ? 0x81 : 0x41) : 0;
			if (!followName.empty() || stroll) {
				state.heading = mover.heading;
				state.speed = followSpeed;
				state.moveMode = followSpeed > 0.0f ? (followSpeed > 200.0f ? 0x81 : 0x41) : 0;
			}
			const bool shoot = shootWeapon && !walking && sequence % 15 == 0;
			if (timeHour >= 0.0f && sequence % 150 == 1) {
				const float hour = static_cast<float>(std::fmod(timeDays, 1.0) * 24.0);
				Net::Send(peer, Protocol::Encode(Protocol::WorldTime{ 0, hour, static_cast<float>(timeDays), worldspace, timeWeather }, Protocol::MessageType::kReportTime), false);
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
					Net::Send(peer, Protocol::Encode(line, Protocol::MessageType::kReportLine), true);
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
				if (text.size() > Protocol::MAX_CHAT_LENGTH) {
					text.resize(Protocol::MAX_CHAT_LENGTH);
				}
				Net::Send(peer, Protocol::Encode(Protocol::ChatLine{ 0, text }, Protocol::MessageType::kChat), true);
				std::cout << "typed: " << text << std::endl;
			}
			if (sayRef && sequence % 90 == 5) {
				const auto text = std::format("Test line {} - can you hear me?", ++linesSaid);
				Net::Send(peer, Protocol::Encode(Protocol::Line{ 0, *sayRef, text }, Protocol::MessageType::kReportLine), true);
			}
			if (talkRef && sequence % 60 == 1) {
				Net::Send(peer, Protocol::Encode(std::vector<Protocol::ActorClaim>{ { talkRef, Protocol::ClaimReason::kInteract } }), true);
			}
			if (shoot) {
				Net::Send(peer, Protocol::Encode(Protocol::Shot{ 0, ownRef }, Protocol::MessageType::kReportShot), false);
			}
			if (flood != Flood::kNone && floodSent < floodCount) {
				if (flood == Flood::kClaims) {
					std::vector<Protocol::ActorClaim> claims;
					for (; claims.size() < FLOOD_CLAIMS_PER_PACKET && floodSent < floodCount; ++floodSent) {
						claims.push_back({ floodFrom + floodSent, Protocol::ClaimReason::kUnowned });
					}
					Net::Send(peer, Protocol::Encode(claims), true);
				}
				for (std::uint32_t n = 0; flood != Flood::kClaims && n < FLOOD_PER_SEND && floodSent < floodCount; ++n, ++floodSent) {
					const auto ref = floodFrom + floodSent;
					if (flood == Flood::kKills) {
						Net::Send(peer, Protocol::Encode(Protocol::ActorDeath{ ref, 0, true }, Protocol::MessageType::kReportDeath), true);
					} else if (flood == Flood::kLoot) {
						Net::Send(peer, Protocol::Encode(Protocol::ContainerChange{ ref, 0x0000000F, -1 }, Protocol::MessageType::kReportContainer), true);
					} else {
						Net::Send(peer, Protocol::Encode(Protocol::RefPickedUp{ ref }, Protocol::MessageType::kReportPickup), true);
					}
				}
				if (floodSent == floodCount) {
					std::cout << "flood: all " << floodCount << " sent" << std::endl;
				}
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
					Net::Send(peer, Protocol::Encode(std::vector<Protocol::ActorState>{ npc }, Protocol::MessageType::kActorStates), false);
				}
				state.x = state.y = 0.0f;
			}
			// A follower with no place of its own yet is nowhere: no state until it has heard them.
			if (followName.empty() || placed) {
				Net::Send(peer, Protocol::Encode(state), false);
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

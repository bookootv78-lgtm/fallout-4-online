#include "game/ChatFriends.h"
#include "game/Extras.h"

#include "Config.h"
#include "Text.h"
#include "game/AltStart.h"
#include "game/Hud.h"
#include "game/Online.h"
#include "game/OpenMenus.h"
#include "game/Party.h"
#include "game/Tips.h"
#include "net/Session.h"

#include <ShlObj.h>
#include <atomic>
#include <mutex>
#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace Extras
{
	namespace
	{
		using Clock = std::chrono::steady_clock;
		using namespace std::chrono_literals;

		const auto started = Clock::now();
		std::uint32_t sessionKills = 0;

		// Fallout 4 Online's own version (the launcher's, launcher/Launcher.cs VERSION), for the status file.
		constexpr auto ONLINE_VERSION = "0.4.9";

		// ---- files beside the mod's log (Documents\My Games\Fallout4\F4SE), the folder asked of Windows once ----
		const std::filesystem::path& F4seFolder()
		{
			static const std::filesystem::path folder = [] {
				PWSTR docs = nullptr;
				if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs))) {
					return std::filesystem::path{};
				}
				auto path = std::filesystem::path{ docs } / "My Games" / "Fallout4" / "F4SE";
				CoTaskMemFree(docs);
				return path;
			}();
			return folder;
		}

		// ---- weekly challenge: kills in the week, kept in a small file ----
		struct Weekly
		{
			std::string   week;
			std::uint32_t kills = 0;
			bool          claimed = false;
			bool          loaded = false;
		} weekly;

		std::string ThisWeek()
		{
			const auto now = std::chrono::system_clock::now();
			const auto days = std::chrono::floor<std::chrono::days>(now).time_since_epoch().count();
			return std::to_string((days + 3) / 7);  // weeks since the epoch's Monday
		}

		std::uint32_t WeeklyTarget()
		{
			static constexpr std::uint32_t TARGETS[] = { 40, 60, 80, 100 };
			return TARGETS[std::stoul(ThisWeek()) % std::size(TARGETS)];
		}

		std::uint32_t WeeklyReward()
		{
			return WeeklyTarget() * 2;  // caps
		}

		void SaveWeekly()
		{
			const auto& folder = F4seFolder();
			if (folder.empty()) {
				return;
			}
			std::ofstream out(folder / "FalloutOnline-weekly.txt", std::ios::trunc);
			out << "week=" << weekly.week << "\nkills=" << weekly.kills << "\nclaimed=" << (weekly.claimed ? 1 : 0) << "\n";
		}

		void LoadWeekly()
		{
			if (weekly.loaded) {
				return;
			}
			weekly.loaded = true;
			if (const auto& folder = F4seFolder(); !folder.empty()) {
				std::ifstream in(folder / "FalloutOnline-weekly.txt");
				std::string   line;
				while (std::getline(in, line)) {
					const auto at = line.find('=');
					if (at == std::string::npos) {
						continue;
					}
					const auto key = line.substr(0, at);
					const auto value = line.substr(at + 1);
					if (key == "week") {
						weekly.week = value;
					} else if (key == "kills") {
						weekly.kills = static_cast<std::uint32_t>(std::strtoul(value.c_str(), nullptr, 10));
					} else if (key == "claimed") {
						weekly.claimed = value == "1";
					}
				}
			}
			if (weekly.week != ThisWeek()) {
				weekly = { ThisWeek(), 0, false, true };
				SaveWeekly();
			}
		}

		void Run(const std::string& a_command)
		{
			REX::INFO("Extras: {}", a_command);
			RE::Console::ExecuteCommand(a_command.c_str());
		}

		void GiveCaps(std::uint32_t a_caps)
		{
			Run(std::format("player.additem 0000000F {}", a_caps));
		}

		// A line for everyone in the session (as chat), or just us when not in one.
		void Post(const std::string& a_text)
		{
			if (Session::GetStatus().link == Session::Status::Link::kJoined) {
				Online::SendChat(a_text);
			} else {
				Hud::Notify(a_text);
			}
		}

		// ---- bounties: one PvE target at a time ----
		RE::ObjectRefHandle bountyTarget;
		std::string         bountyName;
		std::uint32_t       bountyReward = 0;
		Clock::time_point   bountyCheck{};

		void PostBounty()
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto lists = RE::ProcessLists::GetSingleton();
			if (!player || !lists) {
				return;
			}
			RE::Actor* best = nullptr;
			float      bestDistance = 0.0f;
			for (const auto& handle : lists->highActorHandles) {
				const auto ptr = handle.get();
				const auto actor = ptr.get();
				if (!actor || actor == player || actor->IsDead(false) || actor->IsDisabled() || !actor->Get3D() || !actor->GetHostileToActor(player)) {
					continue;
				}
				const auto distance = actor->data.location.GetDistance(player->data.location);
				if (distance > 300.0f && distance < 8000.0f && (!best || distance < bestDistance)) {
					best = actor;
					bestDistance = distance;
				}
			}
			if (!best) {
				Hud::Notify(Text::Get("extras.no_bounty"));
				return;
			}
			bountyTarget = best->GetHandle();
			const auto base = best->GetObjectReference();
			bountyName = base ? std::string{ RE::TESFullName::GetFullName(*base) } : std::string{ "a target" };
			bountyReward = 25 + 5 * static_cast<std::uint32_t>((std::max)(best->GetLevel(), std::int16_t{ 1 }));
			REX::INFO("Extras: bounty on {:08X} ({}), {} caps", best->GetFormID(), bountyName, bountyReward);
			Post(std::format("[Bounty] {} wanted, {:.0f} m away, reward {} caps", bountyName, bestDistance * 0.0142f, bountyReward));
		}

		void CheckBounty(Clock::time_point a_now)
		{
			if (!bountyReward || a_now - bountyCheck < 1s) {
				return;
			}
			bountyCheck = a_now;
			const auto ptr = bountyTarget.get();
			const auto target = ptr ? ptr->As<RE::Actor>() : nullptr;
			if (!target) {
				return;  // unloaded: the bounty waits
			}
			if (target->IsDead(false)) {
				GiveCaps(bountyReward);
				Post(std::format("[Bounty] {} is down: {} caps paid", bountyName, bountyReward));
				bountyReward = 0;
			}
		}

		// ---- the shared quest view: our active quests, posted for the party ----
		void PostQuests()
		{
			const auto data = RE::TESDataHandler::GetSingleton();
			if (!data) {
				return;
			}
			std::vector<std::string> names;
			for (const auto quest : data->GetFormArray<RE::TESQuest>()) {
				if (!quest || !(quest->data.flags & 1)) {
					continue;  // not running
				}
				const bool shown = std::ranges::any_of(quest->objectives, [](const RE::BGSQuestObjective* a_objective) {
					return a_objective && (a_objective->state & 1) && !(a_objective->state & 2);  // displayed, not done
				});
				const auto name = std::string{ RE::TESFullName::GetFullName(*quest) };
				if (shown && !name.empty() && std::ranges::find(names, name) == names.end()) {
					names.push_back(name);
				}
				if (names.size() >= 6) {
					break;
				}
			}
			std::string text = names.empty() ? "no active quests" : names[0];
			for (std::size_t i = 1; i < names.size(); ++i) {
				text += "; " + names[i];
			}
			Post("[Quests] " + text);
		}

		// "/quest", "/quest first step": one of our active quests and what it asks for now, said in chat.
		void PostQuest(const std::string& a_what)
		{
			const auto data = RE::TESDataHandler::GetSingleton();
			if (!data) {
				return;
			}
			std::vector<std::string> names;
			std::vector<std::string> asks;
			for (const auto quest : data->GetFormArray<RE::TESQuest>()) {
				if (!quest || !(quest->data.flags & 1)) {
					continue;  // not running
				}
				const auto shown = std::ranges::find_if(quest->objectives, [](const RE::BGSQuestObjective* a_objective) {
					return a_objective && (a_objective->state & 1) && !(a_objective->state & 2);  // displayed, not done
				});
				const auto name = std::string{ RE::TESFullName::GetFullName(*quest) };
				if (shown == quest->objectives.end() || name.empty() || std::ranges::find(names, name) != names.end()) {
					continue;
				}
				const char* text = (*shown)->displayText.c_str();
				names.push_back(name);
				asks.emplace_back(text ? text : "");
				if (names.size() >= 40) {
					break;
				}
			}
			if (const auto found = ChatFriends::FindQuest(names, a_what)) {
				Post(ChatFriends::QuestLine(names[*found], asks[*found]));
			} else {
				Hud::Notify(Text::Get("chat.quest_none"));
			}
		}

		void PostStats()
		{
			LoadWeekly();
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(Clock::now() - started).count();
			Post(std::format("[Stats] level {}, {} caps, {} kills this session, {} this week, playing {}h {:02}m", player ? player->GetLevel() : 0, Online::Caps(),
				sessionKills, weekly.kills, minutes / 60, minutes % 60));
		}

		void ShowChallenge()
		{
			LoadWeekly();
			const auto target = WeeklyTarget();
			Hud::Notify(Text::Format(weekly.claimed ? "extras.challenge_taken" : "extras.challenge",
				{ { "target", target }, { "done", (std::min)(weekly.kills, target) }, { "caps", WeeklyReward() } }));
		}

		// ---- host rule presets: kept in the ini, used from the next time you host ----
		void Preset(const std::string& a_name)
		{
			struct Values
			{
				const char* bleed;
				const char* group;
				const char* revive;
				const char* xp;
			};
			const std::pair<const char*, Values> PRESETS[] = {
				{ "casual", { "60", "0", "60", "1.0" } },
				{ "normal", { "30", "25", "30", "0.5" } },
				{ "hard", { "15", "50", "15", "0.25" } },
			};
			for (const auto& [name, v] : PRESETS) {
				if (a_name == name) {
					auto& s = Config::Mutable();
					s.bleedOutSeconds = std::strtoul(v.bleed, nullptr, 10);
					s.groupDifficulty = static_cast<std::uint8_t>(std::strtoul(v.group, nullptr, 10));
					s.reviveHealth = std::strtoul(v.revive, nullptr, 10);
					s.xpShare = std::strtof(v.xp, nullptr);
					Config::Write("iBleedOutSeconds", v.bleed);
					Config::Write("iGroupDifficulty", v.group);
					Config::Write("iReviveHealth", v.revive);
					Config::Write("fXpShare", v.xp);
					Config::Write("sRulePreset", name);
					REX::INFO("Extras: rule preset {}", name);
					Hud::Notify(Text::Format("extras.preset_set", { { "preset", name } }));
					return;
				}
			}
			Hud::Notify(Text::Get("extras.presets"));
		}

		// ---- photo mode: HUD and menus hidden, free camera ----
		bool photo = false;
		bool photoKeyDown = false;

		void TogglePhoto()
		{
			photo = !photo;
			Run("tm");                       // hide (or show again) the HUD and menus
			Run(photo ? "tfc 1" : "tfc");    // free camera, the world frozen; off again
			REX::INFO("Extras: photo mode {}", photo ? "on" : "off");
		}

		// ---- the host's server status file (FalloutOnline-status.json) ----
		Clock::time_point statusWritten{};

		std::string Json(const std::string& a_text)
		{
			std::string out = "\"";
			for (const char c : a_text) {
				if (c == '"' || c == '\\') {
					out += '\\';
					out += c;
				} else if (static_cast<unsigned char>(c) >= 0x20) {
					out += c;
				}
			}
			return out + "\"";
		}

		void WriteStatus(Clock::time_point a_now)
		{
			if (a_now - statusWritten < 10s) {
				return;
			}
			statusWritten = a_now;
			const auto status = Session::GetStatus();
			if (!status.hosting) {
				return;
			}
			const auto& folder = F4seFolder();
			if (folder.empty()) {
				return;
			}
			std::string players;
			for (const auto& line : Party::PlayerLines()) {
				players += (players.empty() ? "" : ", ") + Json(line);
			}
			const auto unix = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
			std::ofstream out(folder / "FalloutOnline-status.json", std::ios::trunc);
			out << "{\n  \"game\": \"Fallout 4 Online\",\n  \"version\": \"" << ONLINE_VERSION << "\",\n  \"hosting\": true,\n  \"link\": " << static_cast<int>(status.link)
				<< ",\n  \"otherPlayers\": [" << players << "],\n  \"updated\": " << unix << "\n}\n";
		}
	}

	namespace
	{
		// 0.4.7: the caps we hold, told to the server every few minutes for its leaderboard ("!caps N": a server command,
		// answered by nobody and shown to nobody; common/OnlineExtras.h). A server without the command answers it with its
		// "unknown command" line, so only once one is joined, and not more often than this.
		Clock::time_point capsReported{};

		void ReportCaps(Clock::time_point a_now)
		{
			if (a_now - capsReported < std::chrono::minutes(3) || Session::GetStatus().link != Session::Status::Link::kJoined) {
				return;
			}
			capsReported = a_now;
			Online::SendChat(std::format("!caps {}", Online::Caps()));
		}
	}

	bool Command(const std::string& a_text)
	{
		if (a_text.empty() || a_text[0] != '/') {
			return false;
		}
		std::string word, arg;
		{
			std::istringstream in(a_text.substr(1));
			in >> word >> arg;
			std::ranges::transform(word, word.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			std::ranges::transform(arg, arg.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		}
		if (word == "stats") {
			PostStats();
		} else if (word == "quests") {
			PostQuests();
		} else if (word == "quest") {
			const auto space = a_text.find(' ');
			PostQuest(space == std::string::npos ? std::string{} : a_text.substr(space + 1));
		} else if (word == "bounty") {
			PostBounty();
		} else if (word == "need" || word == "greed" || word == "roll") {
			const auto kind = word == "roll" ? (arg == "greed" ? "greed" : "need") : word.c_str();
			const auto top = std::string_view{ kind } == "need" ? 100 : 50;  // need beats greed
			static std::mt19937 dice{ std::random_device{}() };  // seeded once, not a new device for every command
			Post(std::format("[Loot roll] {}: {} (1-{})", kind, std::uniform_int_distribution<int>{ 1, top }(dice), top));
		} else if (word == "pass") {
			Post("[Loot roll] pass");
		} else if (word == "challenge") {
			ShowChallenge();
		} else if (word == "preset") {
			// Fallout 4 Online: the launcher's game plays on the one server only, which sets the rules; nobody hosts.
			if (const auto& settings = Config::Get(); settings.onlineOnly && !settings.serverAddress.empty()) {
				Hud::Notify(Text::Get("extras.preset_server"));
			} else {
				Preset(arg);
			}
		} else if (word == "photo") {
			TogglePhoto();
		} else if (word == "tips") {
			Tips::Command(arg);
		} else {
			Hud::Notify(Text::Get("extras.commands"));
		}
		return true;
	}

	void OnOwnKill()
	{
		++sessionKills;
		LoadWeekly();
		if (weekly.week != ThisWeek()) {
			weekly = { ThisWeek(), 0, false, true };
		}
		++weekly.kills;
		if (!weekly.claimed && weekly.kills >= WeeklyTarget()) {
			weekly.claimed = true;
			GiveCaps(WeeklyReward());
			Hud::Notify(Text::Format("extras.challenge_done", { { "caps", WeeklyReward() } }));
		}
		SaveWeekly();
	}

	namespace
	{
		// The server's daily reward or a bounty board job's pay, given on the main thread (OnDailyReward): only to the
		// character still in the session it came in, within DAILY_KEEP, after the fast start's own items are in (its
		// removeallitems would take them); otherwise it is dropped, never given to whatever game loads next.
		constexpr auto             DAILY_KEEP = std::chrono::minutes(3);
		std::mutex                 dailyLock;
		std::uint32_t              dailyCaps = 0;
		Clock::time_point          dailyAt{};
	}

	void OnDailyReward(std::uint32_t a_caps)
	{
		std::scoped_lock l{ dailyLock };
		dailyCaps = (std::min)(dailyCaps + a_caps, Protocol::MAX_DAILY_REWARD * 4);
		dailyAt = Clock::now();
	}

	void Frame()
	{
		const auto now = Clock::now();
		// The server's line in chat says what it is for; the caps go in once the game is settled (not mid-load).
		{
			std::unique_lock l{ dailyLock };
			if (dailyCaps != 0) {
				if (now - dailyAt > DAILY_KEEP || Session::GetStatus().link != Session::Status::Link::kJoined) {
					REX::INFO("Extras: dropped {} caps from the server (out of the session, or too late)", dailyCaps);
					dailyCaps = 0;
				} else if (Hud::IsSettled() && !AltStart::Busy() && RE::PlayerCharacter::GetSingleton() && RE::PlayerCharacter::GetSingleton()->GetParentCell()) {
					const auto caps = std::exchange(dailyCaps, 0);
					l.unlock();
					REX::INFO("Extras: daily login reward, {} caps", caps);
					GiveCaps(caps);
				}
			}
		}
		CheckBounty(now);
		WriteStatus(now);
		ReportCaps(now);
		const auto key = Config::Get().keyPhoto;
		if (key != 0) {
			const bool down = (GetAsyncKeyState(static_cast<int>(key)) & 0x8000) != 0;
			// Only on the press itself: whether the game has the focus, and which menus are up (OpenMenus: asking the UI
			// can freeze the game, see OpenMenus.h).
			if (down && !photoKeyDown) {
				DWORD pid = 0;
				GetWindowThreadProcessId(GetForegroundWindow(), &pid);
				const bool foreground = pid == GetCurrentProcessId();
				if (foreground && (photo || !OpenMenus::AnyOpen({ OpenMenus::Menu::kPipboy, OpenMenus::Menu::kConsole }))) {
					TogglePhoto();
				}
			}
			photoKeyDown = down;
		}
	}
}

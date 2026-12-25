#include "game/AltStart.h"

#include "Config.h"
#include "ServerCharacters.h"
#include "Text.h"
#include "game/FadeWatch.h"
#include "game/Hud.h"
#include "game/OpenMenus.h"
#include "game/Papyrus.h"
#include "game/Party.h"
#include "game/SaveGuard.h"
#include "game/Tips.h"
#include "net/Session.h"

#include <ShlObj.h>
#include <cmath>
#include <filesystem>
#include <random>

// Fallout 4 Online: see AltStart.h. Everything here is our own; the quest stages it sets are the game's own (MQ101's
// last stage, 1000, closes the opening as the game does when the player leaves the cryo pod; Out of Time's stage 10 is
// "out of the vault"), found by reading the game's own quest fragments (tools/questscan.cs).
namespace AltStart
{
	namespace
	{
		using Clock = std::chrono::steady_clock;
		using namespace std::chrono_literals;

		constexpr std::uint32_t PREWAR_WORLDSPACE = 0x000A7FF4;  // SanctuaryHillsWorld before the bombs
		constexpr std::uint32_t VAULT_SUIT = 0x0001EED7;         // Vault 111 jumpsuit
		constexpr std::uint32_t PIPBOY = 0x00021B3B;
		constexpr auto          GRACE = 30s;
		constexpr std::string_view MARKET_CELL = "coc DiamondCityOrigin";  // inside Diamond City's walls, at the market
		constexpr auto          SETTLE = 3s;   // in the world this long before anything is done
		constexpr auto          MENU_WAIT = 8s;  // a menu asked for that never opens is let go after this

		// ---- starter packs: five of about the same worth, one weapon each, the same armor for all ----
		enum class Kind
		{
			kWeapon,
			kAmmo,
			kAid,
			kMisc,
			kArmor
		};
		struct Item
		{
			Kind          kind;
			const char*   english;  // the game's English name (looked up among Fallout4.esm's forms)
			std::uint32_t hint;   // its form ID when known (other languages), 0 = by name only
			std::uint32_t count;
			bool          equip = false;
		};
		struct Pack
		{
			std::string       title;
			std::string       about;
			std::vector<Item> items;
		};
		const std::vector<Item> COMMON = {
			{ Kind::kArmor, "Leather Chest Piece", 0, 1, true },
			{ Kind::kAid, "Stimpak", 0x00023736, 3 },
			{ Kind::kAid, "Purified Water", 0, 2 },
		};
		const std::vector<Pack> PACKS = {
			{ "Gunslinger", "10mm pistol, 120 rounds, 50 caps",
				{ { Kind::kWeapon, "10mm", 0x0004822B, 1, true }, { Kind::kAmmo, "10mm Round", 0x0001F276, 120 }, { Kind::kMisc, "Bottle Cap", 0x0000000F, 50 } } },
			{ "Ranger", "Hunting rifle, 40 .308 rounds, 25 caps",
				{ { Kind::kWeapon, "Hunting Rifle", 0x0004F46A, 1, true }, { Kind::kAmmo, ".308 Round", 0, 40 }, { Kind::kMisc, "Bottle Cap", 0x0000000F, 25 } } },
			{ "Scavenger", "Baseball bat, 150 caps, useful junk",
				{ { Kind::kWeapon, "Baseball Bat", 0, 1, true }, { Kind::kMisc, "Bottle Cap", 0x0000000F, 150 }, { Kind::kMisc, "Duct Tape", 0, 3 },
					{ Kind::kMisc, "Wonderglue", 0, 2 }, { Kind::kMisc, "Desk Fan", 0, 2 }, { Kind::kMisc, "Hot Plate", 0, 2 } } },
			{ "Medic", "Pipe gun, 60 .38 rounds, extra stimpaks and chems",
				{ { Kind::kWeapon, "Pipe Gun", 0, 1, true }, { Kind::kAmmo, ".38 Round", 0, 60 }, { Kind::kAid, "Stimpak", 0x00023736, 4 },
					{ Kind::kAid, "RadAway", 0x00023742, 3 }, { Kind::kAid, "Rad-X", 0, 2 }, { Kind::kAid, "Med-X", 0, 2 } } },
			{ "Settler", "Lead pipe, building materials, food and water, 50 caps",
				{ { Kind::kWeapon, "Lead Pipe", 0, 1, true }, { Kind::kMisc, "Steel", 0x000731A4, 25 }, { Kind::kMisc, "Wood", 0x000731A3, 25 },
					{ Kind::kMisc, "Cloth", 0, 10 }, { Kind::kMisc, "Duct Tape", 0, 2 }, { Kind::kAid, "Purified Water", 0, 4 }, { Kind::kAid, "Cram", 0, 4 },
					{ Kind::kMisc, "Bottle Cap", 0x0000000F, 50 } } },
		};

		// Fallout 4 Online: a server that keeps its own characters gives each new one a pack of its own (Protocol::StarterPack):
		// the five above first, then these, made to match them: one weapon (with ammo, or more caps for a melee one) and one
		// bundle of supplies, in an order where no two numbers make the same pack.
		struct Weapon
		{
			Item          weapon;
			const char*   ammo;  // nullptr: melee
			std::uint32_t rounds;
			std::uint32_t caps;
		};
		const std::vector<Weapon> MORE_WEAPONS = {
			{ { Kind::kWeapon, "Pipe Revolver", 0, 1, true }, ".45 Round", 60, 50 },
			{ { Kind::kWeapon, "Double-Barrel Shotgun", 0, 1, true }, "Shotgun Shell", 30, 25 },
			{ { Kind::kWeapon, "Combat Knife", 0, 1, true }, nullptr, 0, 125 },
			{ { Kind::kWeapon, "Machete", 0, 1, true }, nullptr, 0, 125 },
			{ { Kind::kWeapon, "Tire Iron", 0, 1, true }, nullptr, 0, 125 },
			{ { Kind::kWeapon, "Pool Cue", 0, 1, true }, nullptr, 0, 125 },
			{ { Kind::kWeapon, "Switchblade", 0, 1, true }, nullptr, 0, 125 },
			{ { Kind::kWeapon, "Sledgehammer", 0, 1, true }, nullptr, 0, 100 },
			{ { Kind::kWeapon, "Knuckles", 0, 1, true }, nullptr, 0, 125 },
		};
		struct Bundle
		{
			const char*       name;
			const char*       about;
			std::vector<Item> items;
		};
		const std::vector<Bundle> MORE_BUNDLES = {
			{ "Chems", "2 stimpaks, 2 RadAway, Med-X",
				{ { Kind::kAid, "Stimpak", 0x00023736, 2 }, { Kind::kAid, "RadAway", 0x00023742, 2 }, { Kind::kAid, "Med-X", 0, 1 } } },
			{ "Builder", "steel, wood, duct tape",
				{ { Kind::kMisc, "Steel", 0x000731A4, 15 }, { Kind::kMisc, "Wood", 0x000731A3, 15 }, { Kind::kMisc, "Duct Tape", 0, 2 } } },
			{ "Provisions", "water, Cram, Nuka-Cola",
				{ { Kind::kAid, "Purified Water", 0, 3 }, { Kind::kAid, "Cram", 0, 3 }, { Kind::kAid, "Nuka-Cola", 0, 2 } } },
			{ "Tinkerer", "wonderglue, duct tape, fans and hot plates",
				{ { Kind::kMisc, "Wonderglue", 0, 2 }, { Kind::kMisc, "Duct Tape", 0, 2 }, { Kind::kMisc, "Desk Fan", 0, 2 }, { Kind::kMisc, "Hot Plate", 0, 1 } } },
		};

		// Pack a_index: the five first, then the made ones (a round of every weapon with every bundle, then again with a
		// few more caps each round, so the number still makes a pack no other number does).
		Pack PackAt(int a_index)
		{
			if (a_index >= 0 && a_index < static_cast<int>(PACKS.size())) {
				return PACKS[static_cast<std::size_t>(a_index)];
			}
			const auto made = static_cast<std::size_t>((std::max)(a_index - static_cast<int>(PACKS.size()), 0));
			const auto combos = MORE_WEAPONS.size() * MORE_BUNDLES.size();
			const auto& weapon = MORE_WEAPONS[made % MORE_WEAPONS.size()];
			const auto& bundle = MORE_BUNDLES[(made / MORE_WEAPONS.size()) % MORE_BUNDLES.size()];
			const auto  round = static_cast<std::uint32_t>(made / combos);
			Pack        pack;
			pack.title = std::format("{} {}{}", weapon.weapon.english, bundle.name, round ? std::format(" {}", round + 1) : std::string{});
			const auto caps = weapon.caps + 5 * round;
			pack.about = weapon.ammo ? std::format("{}, {} rounds, {} caps, {}", weapon.weapon.english, weapon.rounds, caps, bundle.about) :
			                           std::format("{}, {} caps, {}", weapon.weapon.english, caps, bundle.about);
			pack.items.push_back(weapon.weapon);
			if (weapon.ammo) {
				pack.items.push_back({ Kind::kAmmo, weapon.ammo, 0, weapon.rounds });
			}
			pack.items.push_back({ Kind::kMisc, "Bottle Cap", 0x0000000F, caps });
			pack.items.insert(pack.items.end(), bundle.items.begin(), bundle.items.end());
			return pack;
		}

		enum class Phase
		{
			kOff,
			kWaitWorld,   // a new game: waiting to be in the world
			kMove,        // being moved to Diamond City: moved again until the player is really there
			kClear,       // the intro's leftovers cleared (fade, image effects, locked controls), a moment to take effect
			kLooks,       // the looks menu (face and body)
			kSpecial,     // name and S.P.E.C.I.A.L.
			kPack,        // the starter pack box
			kGrace,       // unhittable for a while
			kDone
		};

		Phase             phase = Phase::kOff;
		Clock::time_point since{};       // when the phase (or its wait) began
		bool              menuSeen = false;
		int               tries = 0;
		Clock::time_point lastMove{};
		bool              packTaken = false;  // this character's starter pack (co-save)
		int               packChosen = -1;
		bool              graceSaved = false;  // a save made in the grace period: it ends after that save's load
		Clock::time_point graceUntil{};
		Clock::time_point finishedAt{};      // the start is done (grace begins): a screen still faded 5 s later is forced clear
		bool              finishChecked = true;
		std::uint32_t     hostToReach = 0;    // a joiner's host, once welcomed
		Clock::time_point hostTry{};
		Clock::time_point hostSince{};
		bool              freshFromMenu = false;  // we started this game from the main menu (coc): it counts as new
		bool              menuDone = false;
		Clock::time_point mainMenuSince{};
		// 0.4.7: the skip is tried again if the main menu is still up a while after it (a load the game didn't take).
		Clock::time_point skipTriedAt{};
		Clock::time_point lookCameraAt{};  // when the camera was put in third person for the looks menu
		std::uint32_t     skipTries = 0;
		constexpr auto    SKIP_RETRY = 8s;
		constexpr std::uint32_t SKIP_TRIES = 3;
		std::string       launchState;  // what the launcher's loading screen was last told
		bool              ghostOn = false;  // what Ghost() last asked for (the autotest's `online` reads it)

		// The pack box's answer, from whichever thread runs the box.
		std::mutex                pressLock;
		std::optional<std::uint8_t> pressed;
		int                       boxPage = 0;

		// Fallout 4 Online: characters made for the server (common/ServerCharacters.h). This character is one (co-save): the
		// launcher started it, or it played on the server. Such a character plays only through the launcher (bOnlineOnly).
		bool              serverCharacter = false;
		bool              lockCheck = false;           // a load to look over once in the world
		Clock::time_point joinedSince{};               // joined since then (a character the server took: refused ones go at once)
		bool              forceNew = false;            // the next main-menu skip starts a new game, whatever saves there are
		std::string       refusedReason;               // the server refused our character (pressLock): the box to show
		bool              refusedPending = false;
		std::optional<std::uint8_t> characterPressed;  // the character box's answer (pressLock)
		enum class CharacterBox
		{
			kNone,
			kLocked,   // a server character loaded without the launcher
			kRefused,  // the server refused this character
			kPack,     // the starter pack the server gave
		};
		CharacterBox characterBox = CharacterBox::kNone;
		std::optional<std::uint16_t> serverPack;  // the pack the server gave this character (pressLock); none yet
		bool                         serverPackShown = false;  // its box is up (an OK box: its answer just closes it)

		class CharacterBoxCallback final : public RE::IMessageBoxCallback
		{
		public:
			void operator()(std::uint8_t a_button) override
			{
				std::scoped_lock l{ pressLock };
				characterPressed = a_button;
			}
		};

		class BoxCallback final : public RE::IMessageBoxCallback
		{
		public:
			void operator()(std::uint8_t a_button) override
			{
				std::scoped_lock l{ pressLock };
				pressed = a_button;
			}
		};

		void Set(Phase a_phase)
		{
			phase = a_phase;
			since = Clock::now();
			menuSeen = false;
		}

		void Run(const std::string& a_command)
		{
			REX::INFO("AltStart: {}", a_command);
			RE::Console::ExecuteCommand(a_command.c_str());
		}

		bool MenuOpen(OpenMenus::Menu a_menu)
		{
			return OpenMenus::Open(a_menu);
		}

		bool Joiner()
		{
			const auto& settings = Config::Get();
			return settings.onlineOnly && !settings.host;
		}

		std::uint32_t WorldspaceOf(const RE::TESObjectREFR* a_ref)
		{
			const auto cell = a_ref ? a_ref->GetParentCell() : nullptr;
			return cell && !cell->IsInterior() && cell->worldSpace ? cell->worldSpace->GetFormID() : 0;
		}

		bool InWorld()
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			return player && player->GetParentCell() && player->Get3D() && !MenuOpen(OpenMenus::Menu::kLoading) && !OpenMenus::MainMenuOpen();
		}

		bool SameName(std::string_view a_left, std::string_view a_right)
		{
			return std::ranges::equal(a_left, a_right, [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); });
		}

		template <class T>
		std::uint32_t Find(const Item& a_item)
		{
			const auto hinted = a_item.hint ? RE::TESForm::GetFormByID(a_item.hint) : nullptr;
			const bool hintOk = hinted && hinted->GetFormType() == T::FORM_ID;
			if (hintOk && SameName(RE::TESFullName::GetFullName(*hinted), a_item.english)) {
				return a_item.hint;
			}
			std::uint32_t best = 0;
			if (const auto data = RE::TESDataHandler::GetSingleton()) {
				for (const auto form : data->GetFormArray<T>()) {
					if (form && (form->GetFormID() >> 24) == 0 && SameName(RE::TESFullName::GetFullName(*form), a_item.english) && (best == 0 || form->GetFormID() < best)) {
						best = form->GetFormID();
					}
				}
			}
			return best ? best : (hintOk ? a_item.hint : 0);  // a game in another language: the known form ID
		}

		std::uint32_t FindItem(const Item& a_item)
		{
			switch (a_item.kind) {
			case Kind::kWeapon:
				return Find<RE::TESObjectWEAP>(a_item);
			case Kind::kAmmo:
				return Find<RE::TESAmmo>(a_item);
			case Kind::kAid:
				return Find<RE::AlchemyItem>(a_item);
			case Kind::kArmor:
				return Find<RE::TESObjectARMO>(a_item);
			default:
				return Find<RE::TESObjectMISC>(a_item);
			}
		}

		void Give(const Item& a_item)
		{
			const auto id = FindItem(a_item);
			if (!id) {
				REX::WARN("AltStart: no {} in this game: left out", a_item.english);
				return;
			}
			Run(std::format("player.additem {:08X} {} 1", id, a_item.count));
			if (a_item.equip) {
				Run(std::format("player.equipitem {:08X} 1", id));
			}
		}

		void Ghost(bool a_on)
		{
			ghostOn = a_on;
			Run(std::format("player.setghost {}", a_on ? 1 : 0));
		}

		void GameCall(std::string_view a_function, std::function<void(RE::BSScrapArray<RE::BSScript::Variable>&)> a_args)
		{
			if (!Papyrus::CallStatic("Game", a_function, a_args)) {
				REX::WARN("AltStart: Game.{} could not be called", a_function);
			}
		}

		// Every layer of the game's input locks lets everything through (the intro's scripts lock movement, looking, menus, the
		// Pip-Boy, VATS, fighting, favorites and the journal in layers of their own, and its skipped stages never unlock them).
		// Game.EnablePlayerControls is no Game function: it is a method of an InputEnableLayer, whose layers are the manager's.
		void EnableAllControls()
		{
			using User = RE::UserEvents::USER_EVENT_FLAG;
			using Other = RE::OtherInputEvents::OTHER_EVENT_FLAG;
			if (const auto manager = RE::BSInputEnableManager::GetSingleton()) {
				const auto layers = static_cast<std::uint32_t>(manager->layers.size());
				for (std::uint32_t i = 0; i < layers; ++i) {
					manager->EnableUserEvent(i, static_cast<User>(0xFFFFFFFFu), true, RE::UserEvents::SENDER_ID::kScript);
					manager->EnableOtherEvent(i, static_cast<Other>(0xFFFFFFFFu), true, RE::UserEvents::SENDER_ID::kScript);
				}
				REX::INFO("AltStart: {} input layers opened up", layers);
			}
			if (const auto controls = RE::PlayerControls::GetSingleton()) {
				controls->blockPlayerInput = false;
			}
		}

		// The pre-war opening's quests, stopped so nothing pulls the player back to the house (MQ101 and what it starts: the
		// pre-war Sanctuary, Vault 111's arrival, Kellogg's visit, the TV).
		void StopIntroQuests()
		{
			for (const auto name : { "MQ101", "MQ101SanctuaryHills", "MQ101Vault111", "MQ101KelloggSequence", "MQ101TVStation" }) {
				const auto quest = RE::TESForm::GetFormByEditorID<RE::TESQuest>(name);
				REX::INFO("AltStart: stopping {} ({})", name, quest ? std::format("{:08X}", quest->GetFormID()) : std::string{ "not found by name" });
				Run(std::format("stopquest {}", name));
			}
		}

		// The pre-war opening, closed the way the game closes it, and the story set to just out of Vault 111.
		void SkipOpening()
		{
			REX::INFO("AltStart: a new character: skipping the opening");
			Run("setstage MQ101 1000");          // the opening's own last stage: chargen off, the quest stopped
			StopIntroQuests();
			Run("player.RemoveAllItems");
			Run(std::format("player.additem {:08X} 1 1", VAULT_SUIT));
			Run(std::format("player.equipitem {:08X} 1", VAULT_SUIT));
			Run(std::format("player.additem {:08X} 1 1", PIPBOY));
			Run(std::format("player.equipitem {:08X} 1", PIPBOY));
			Run("startquest MQ102");
			Run("setstage MQ102 10");  // Out of Time: out of the vault ("Go home"), as when the vault door is passed
			Run("set timescale to 20");
			GameCall("SetCharGenHUDMode", [](auto& a_out) { a_out = RE::BSScript::detail::PackVariables(0); });
			Ghost(true);
		}

		// What the skipped opening would have cleared: its fade (the new game starts faded; the intro's own scripts fade it in),
		// its image effects (cryo, character creation, Pip-Boy), its locks on the controls, its hidden HUD.
		void ClearIntro(const char* a_why)
		{
			REX::INFO("AltStart: clearing the intro's fade, image effects and control locks ({})", a_why);
			for (const bool black : { true, false }) {
				GameCall("FadeOutGame", [black](auto& a_out) { a_out = RE::BSScript::detail::PackVariables(false, black, 0.0f, 0.1f, false); });
			}
			GameCall("SetCharGenHUDMode", [](auto& a_out) { a_out = RE::BSScript::detail::PackVariables(0); });
			GameCall("SetInCharGen", [](auto& a_out) { a_out = RE::BSScript::detail::PackVariables(false, false, false); });
			EnableAllControls();
			if (!Papyrus::CallStatic("ImageSpaceModifier", "RemoveCrossFade", [](auto& a_out) { a_out = RE::BSScript::detail::PackVariables(0.0f); })) {
				REX::WARN("AltStart: ImageSpaceModifier.RemoveCrossFade could not be called");
			}
			// Nothing meant to be on at a start: every image-space modifier is stopped (the cryo, the character creation's
			// camera and mirror, the Pip-Boy's, and any white-out among them).
			std::uint32_t stopped = 0;
			if (const auto data = RE::TESDataHandler::GetSingleton()) {
				for (const auto imod : data->GetFormArray<RE::TESImageSpaceModifier>()) {
					if (imod) {
						RE::ImageSpaceModifierInstanceForm::Stop(imod);
						++stopped;
					}
				}
			}
			REX::INFO("AltStart: {} image-space modifiers stopped", stopped);
		}

		// Diamond City's own marker (its location's map marker reference): the start of everyone. Its form ID is looked up
		// once (every location of the game is walked for it) and kept: the moves and every respawn ask for it again.
		std::uint32_t diamondCityMarkerId = 0;

		RE::NiPointer<RE::TESObjectREFR> DiamondCityMarker()
		{
			if (diamondCityMarkerId != 0) {
				if (const auto ref = SaveGuard::LookUp(diamondCityMarkerId)) {
					return RE::NiPointer<RE::TESObjectREFR>{ ref };
				}
				diamondCityMarkerId = 0;
			}
			if (const auto data = RE::TESDataHandler::GetSingleton()) {
				for (const auto location : data->GetFormArray<RE::BGSLocation>()) {
					if (location && SameName(RE::TESFullName::GetFullName(*location), "Diamond City")) {
						if (auto marker = location->worldLocMarker.get()) {
							diamondCityMarkerId = marker->GetFormID();
							return marker;
						}
					}
				}
			}
			return {};
		}

		// Where the player really is, from the game: the cell and the worldspace.
		std::string WhereIs()
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto cell = player ? player->GetParentCell() : nullptr;
			if (!cell) {
				return "no cell";
			}
			return std::format("cell {:08X}{}, worldspace {:08X}", cell->GetFormID(), cell->IsInterior() ? " (interior)" : "", cell->worldSpace ? cell->worldSpace->GetFormID() : 0u);
		}

		// The player stands outside in Diamond City's land (within about 80 m of its marker): read from the player's own cell
		// and position, never from a timer or a flag of ours. An interior (the pre-war house, a vault) and the pre-war
		// worldspace never count.
		// Inside the walls: the market's own worldspace, told by its name (as the location's marker is). The start and
		// every respawn go there, not to the gate outside: mic's level 1 character was killed at the gate 4 to 6 s after
		// each grace period ended (two different attackers, in the log's "what the down found").
		bool InMarket()
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto cell = player ? player->GetParentCell() : nullptr;
			const auto world = cell && !cell->IsInterior() ? cell->worldSpace : nullptr;
			return world && SameName(RE::TESFullName::GetFullName(*world), "Diamond City");
		}

		// The market could not be reached by its cell's name (two tries): the gate outside is the start, as it was.
		bool marketFailed = false;

		bool AtDiamondCity()
		{
			if (InMarket()) {
				return true;
			}
			if (!marketFailed) {
				return false;
			}
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto world = WorldspaceOf(player);
			if (!player || !world || world == PREWAR_WORLDSPACE) {
				return false;
			}
			const auto marker = DiamondCityMarker();
			if (!marker) {
				return tries > 0;  // no marker to measure by: in the open world after a try
			}
			const auto markerWorld = WorldspaceOf(marker.get());
			if (markerWorld && markerWorld != world) {
				return false;
			}
			const auto dx = marker->data.location.x - player->data.location.x;
			const auto dy = marker->data.location.y - player->data.location.y;
			return std::sqrt(dx * dx + dy * dy) < 5600.0f;
		}

		void MoveToDiamondCity()
		{
			++tries;
			lastMove = Clock::now();
			REX::INFO("AltStart: moving to Diamond City (try {}); the player is now in {}", tries, WhereIs());
			StopIntroQuests();
			if (!marketFailed && tries > 2) {
				marketFailed = true;
				REX::WARN("AltStart: the market was not reached by its cell's name in {} tries: the gate outside is the start", tries - 1);
			}
			if (!marketFailed) {
				Run(std::string{ MARKET_CELL });
			} else if (const auto marker = DiamondCityMarker()) {
				Run(std::format("player.moveto {:08X}", marker->GetFormID()));
			} else {
				REX::WARN("AltStart: Diamond City's marker was not found: trying its cell by name");
				Run("coc DiamondCityExt");
			}
		}

		// The settlement nearest the player: shown on the map (no fast travel to it until it is found on foot).
		void MarkNearestSettlement()
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto data = RE::TESDataHandler::GetSingleton();
			const auto world = WorldspaceOf(player);
			if (!player || !data || !world) {
				return;
			}
			RE::NiPointer<RE::TESObjectREFR> best;
			std::string                      bestName;
			float                            bestDistance = 0.0f;
			for (const auto location : data->GetFormArray<RE::BGSLocation>()) {
				if (!location || !location->HasKeywordString("LocTypeWorkshopSettlement")) {
					continue;
				}
				auto marker = location->worldLocMarker.get();
				if (!marker || WorldspaceOf(marker.get()) != world) {
					continue;
				}
				const auto dx = marker->data.location.x - player->data.location.x;
				const auto dy = marker->data.location.y - player->data.location.y;
				const auto distance = std::sqrt(dx * dx + dy * dy);
				if (!best || distance < bestDistance) {
					best = marker;
					bestDistance = distance;
					bestName = std::string{ RE::TESFullName::GetFullName(*location) };
				}
			}
			if (!best) {
				REX::INFO("AltStart: no settlement marker in this worldspace");
				return;
			}
			if (Papyrus::CallMethod(best.get(), "ObjectReference", "AddToMap", true, false)) {
				REX::INFO("AltStart: nearest settlement {} ({:.0f} units) marked on the map", bestName, bestDistance);
				Hud::Notify(Text::Format("start.settlement_marked", { { "place", bestName } }));
			}
		}

		void ShowPackBox()
		{
			const auto manager = RE::MessageMenuManager::GetSingleton();
			if (!manager || !Hud::IsSettled()) {
				return;  // the pack phase asks again in a moment
			}
			{
				std::scoped_lock l{ pressLock };
				pressed.reset();
			}
			std::string body = "Pick your starter pack (one per character). Every pack also has a leather chest piece, 3 stimpaks and 2 purified water.\n\n";
			if (boxPage == 0) {
				for (std::size_t i = 0; i < 3; ++i) {
					body += std::format("{}: {}\n", PACKS[i].title, PACKS[i].about);
				}
				manager->Create("Fallout 4 Online", body.c_str(), new BoxCallback(), RE::WARNING_TYPES::kDefault, PACKS[0].title.c_str(), PACKS[1].title.c_str(),
					PACKS[2].title.c_str(), "More packs...");
			} else {
				for (std::size_t i = 3; i < PACKS.size(); ++i) {
					body += std::format("{}: {}\n", PACKS[i].title, PACKS[i].about);
				}
				manager->Create("Fallout 4 Online", body.c_str(), new BoxCallback(), RE::WARNING_TYPES::kDefault, PACKS[3].title.c_str(), PACKS[4].title.c_str(), "Back", nullptr);
			}
		}

		void GivePack(int a_pack)
		{
			packTaken = true;
			packChosen = a_pack;
			const auto pack = PackAt(a_pack);
			REX::INFO("AltStart: starter pack {} ({})", a_pack + 1, pack.title);
			for (const auto& item : COMMON) {
				Give(item);
			}
			for (const auto& item : pack.items) {
				Give(item);
			}
			Hud::Notify(Text::Format("start.pack_given", { { "pack", pack.title } }));
			Tips::OnNewCharacter();  // a new character: tips for its first steps on the server
		}

		void StartGrace()
		{
			Ghost(true);
			graceUntil = Clock::now() + GRACE;
			finishedAt = Clock::now();
			finishChecked = false;
			Set(Phase::kGrace);
			Hud::Notify(Text::Format("start.grace", { { "n", std::chrono::duration_cast<std::chrono::seconds>(GRACE).count() } }));
		}

		void FinishCharacter()
		{
			GameCall("SetInCharGen", [](auto& a_out) { a_out = RE::BSScript::detail::PackVariables(false, false, false); });
			StartGrace();
		}

		// The Pip-Boy, carried and worn: what our player's inventory says of it.
		struct PipboyState
		{
			bool carried = false;
			bool worn = false;
		};
		PipboyState Pipboy()
		{
			PipboyState state;
			const auto  player = RE::PlayerCharacter::GetSingleton();
			const auto  list = player ? player->inventoryList : nullptr;
			if (!list) {
				return state;
			}
			RE::BSAutoReadLock l{ list->rwLock };
			for (auto& item : list->data) {
				if (!item.object || item.object->GetFormID() != PIPBOY) {
					continue;
				}
				for (auto stack = item.stackData.get(); stack; stack = stack->nextStack.get()) {
					state.carried = state.carried || stack->count > 0;
					state.worn = state.worn || stack->IsEquipped();
				}
			}
			return state;
		}

		// A character of our fast start has its Pip-Boy on, always. The start's removeallitems ran after the Pip-Boy it
		// gave was added and took it away again (mic's first server game, 2026-12-08: arms up on B, no Pip-Boy, nothing to
		// see), and a character saved like that is put right as it loads. Looked at every 3 s in the world.
		// A save was loaded: the character is looked over once it stands in the world (Frame). A save made in the middle of
		// our start (the game autosaves as the player arrives) holds the start's ghost and no starter pack: loaded, that
		// character could not be hurt, ever, and never got its Pip-Boy back (mic's, 2026-12-09).
		bool              loadedCheck = false;
		Clock::time_point loadedSince{};
		Clock::time_point pipboyLook{};
		std::uint32_t     pipboyFixes = 0;
		void KeepPipboy(Clock::time_point a_now)
		{
			if (a_now - pipboyLook < 3s) {
				return;
			}
			pipboyLook = a_now;
			const auto player = RE::PlayerCharacter::GetSingleton();
			if (!Config::Get().altStart || !InWorld() || !player || player->IsDead(false) || WorldspaceOf(player) == PREWAR_WORLDSPACE ||
				OpenMenus::AnyOpen({ OpenMenus::Menu::kLooks, OpenMenus::Menu::kSpecial, OpenMenus::Menu::kPipboy })) {
				return;
			}
			const auto state = Pipboy();
			if (state.carried && state.worn) {
				return;
			}
			++pipboyFixes;
			REX::INFO("AltStart: our character's Pip-Boy is {} ({} fix(es) so far): {}", state.carried ? "carried but not worn" : "missing", pipboyFixes,
				state.carried ? "putting it on" : "giving it and putting it on");
			if (!state.carried) {
				Run(std::format("player.additem {:08X} 1 1", PIPBOY));
			}
			Run(std::format("player.equipitem {:08X} 1", PIPBOY));
		}

		std::filesystem::path NewestSave()
		{
			PWSTR docs = nullptr;
			if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs))) {
				return {};
			}
			// Only this copy's own saves (its MO2 profile's local saves, sLocalSavePath=__MO_Saves\): never the normal game's.
			const auto folder = std::filesystem::path{ docs } / "My Games" / "Fallout4" / "__MO_Saves";
			CoTaskMemFree(docs);
			std::error_code             error;
			std::filesystem::path       newest;
			std::filesystem::file_time_type newestTime{};
			for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
				if (entry.path().extension() == ".fos" && (newest.empty() || entry.last_write_time(error) > newestTime)) {
					newest = entry.path();
					newestTime = entry.last_write_time(error);
				}
			}
			return newest;
		}

		// The launcher's start: no main menu. The newest save of this copy, or a new game started in the world (coc), which
		// the steps above then treat as a new character.
		// The main menu is up. The book (OpenMenus) is filled from the menus' own events from game data ready on, and with
		// the 0.4.6 mods the main menu shows before the data is ready (13 s before, on mic's PC, 2026-12-10): no event ever
		// said it opened, the book said "closed" and the skip never ran. So: no main menu seen yet, no loading screen and
		// no world is the main menu too.
		bool AtMainMenu()
		{
			if (OpenMenus::MainMenuOpen()) {
				return true;
			}
			const auto player = RE::PlayerCharacter::GetSingleton();
			return OpenMenus::MainMenus() == 0 && !MenuOpen(OpenMenus::Menu::kLoading) && !(player && player->GetParentCell());
		}

		// 0.4.7: the looks menu's camera looked at the new character's back (mic, 2026-12-10). Once the menu is up (its
		// camera set), the character is turned to face the camera, and while it is up the mouse (right button held, moved
		// left or right) and the gamepad's right stick turn the character (mic's ask).
		Clock::time_point looksTurnAt{};
		bool              looksTurned = false;
		POINT             lastCursor{};
		bool              cursorHeld = false;

		using XInputGetStateFn = DWORD(WINAPI*)(DWORD, void*);
		XInputGetStateFn PadState()
		{
			static XInputGetStateFn get = [] {
				for (const auto name : { L"XINPUT1_4.dll", L"XINPUT1_3.dll", L"XINPUT9_1_0.dll" }) {
					if (const auto lib = LoadLibraryW(name)) {
						if (const auto fn = reinterpret_cast<XInputGetStateFn>(GetProcAddress(lib, "XInputGetState"))) {
							return fn;
						}
					}
				}
				return XInputGetStateFn{};
			}();
			return get;
		}

		void TurnPlayer(float a_heading)
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			if (!player || !std::isfinite(a_heading)) {
				return;
			}
			constexpr float TWO_PI = 6.2831853f;
			a_heading = std::fmod(a_heading, TWO_PI);
			if (a_heading < 0.0f) {
				a_heading += TWO_PI;
			}
			player->SetAngleOnReference({ player->data.angle.x, player->data.angle.y, a_heading });
		}

		void TurnToCamera()
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto camera = RE::PlayerCamera::GetSingleton();
			if (!player || !camera || !camera->cameraRoot) {
				return;
			}
			const auto& at = camera->cameraRoot->world.translate;
			const float dx = at.x - player->data.location.x;
			const float dy = at.y - player->data.location.y;
			if (!std::isfinite(dx) || !std::isfinite(dy) || (std::abs(dx) < 1.0f && std::abs(dy) < 1.0f)) {
				TurnPlayer(player->data.angle.z + 3.14159265f);  // no camera spot to read: half a turn
				REX::INFO("AltStart: looks menu: character turned half a circle");
				return;
			}
			TurnPlayer(std::atan2(dx, dy));
			REX::INFO("AltStart: looks menu: character turned to face the camera");
		}

		void LooksTurnFrame(Clock::time_point a_now)
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return;
			}
			const float secs = looksTurnAt == Clock::time_point{} ? 0.0f : (std::min)(std::chrono::duration<float>(a_now - looksTurnAt).count(), 0.1f);
			looksTurnAt = a_now;
			float turn = 0.0f;  // radians
			// The right stick: full tilt turns about one circle in 2.5 s.
			if (const auto get = PadState()) {
				struct
				{
					DWORD packet;
					WORD  buttons;
					BYTE  lt, rt;
					SHORT lx, ly, rx, ry;
				} pad{};
				if (get(0, &pad) == ERROR_SUCCESS) {
					const float x = pad.rx / 32767.0f;
					if (std::abs(x) > 0.25f) {
						turn += x * 2.5f * secs;
					}
				}
			}
			// The mouse, right button held: the cursor's move left or right (only while the game is in front).
			DWORD pid = 0;
			GetWindowThreadProcessId(GetForegroundWindow(), &pid);
			POINT cursor{};
			const bool held = pid == GetCurrentProcessId() && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) && GetCursorPos(&cursor);
			if (held && cursorHeld) {
				turn += (cursor.x - lastCursor.x) * 0.01f;
			}
			cursorHeld = held;
			lastCursor = cursor;
			if (turn != 0.0f) {
				TurnPlayer(player->data.angle.z + turn);
			}
		}

		// 0.4.7: the launcher's loading screen (launcher/Splash.cs) covers the game until the character stands in the world,
		// and reads how far the start is from this file: menu, loading, world, joined, or stuck (the skip gave up: the main
		// menu is the player's). Only with the launcher's start (bOnlineOnly, bAutoStart).
		void TellLauncher(std::string_view a_state)
		{
			const auto& settings = Config::Get();
			if (!settings.onlineOnly || !settings.autoStart || launchState == a_state) {
				return;
			}
			launchState = a_state;
			PWSTR docs = nullptr;
			if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs))) {
				return;
			}
			const auto file = std::filesystem::path{ docs } / "My Games" / "Fallout4" / "F4SE" / "F4Online-launch.txt";
			CoTaskMemFree(docs);
			std::error_code error;
			const auto      temp = std::filesystem::path{ file }.concat(".tmp");
			if (FILE* out = nullptr; _wfopen_s(&out, temp.c_str(), L"wb") == 0 && out) {
				std::fwrite(a_state.data(), 1, a_state.size(), out);
				std::fclose(out);
				std::filesystem::rename(temp, file, error);
			}
			REX::INFO("AltStart: the launcher's loading screen: {}{}", a_state, error ? " (could not write it)" : "");
		}

		void LaunchStateFrame()
		{
			if (launchState == "joined" || launchState == "stuck") {
				return;
			}
			if (MenuOpen(OpenMenus::Menu::kLoading)) {
				TellLauncher("loading");
			} else if (AtMainMenu()) {
				TellLauncher("menu");
			} else if (phase == Phase::kWaitWorld || phase == Phase::kMove || phase == Phase::kClear ||
					   (phase == Phase::kLooks && !MenuOpen(OpenMenus::Menu::kLooks))) {
				// 0.4.7: a new character is still on its way to Diamond City (moves with their own loading screens): the
				// loading screen stays until the looks menu is up (mic saw the game's loading screens before).
				TellLauncher("spawning");
			} else if (InWorld()) {
				const auto status = Session::GetStatus();
				TellLauncher(status.link == Session::Status::Link::kJoined || status.hosting ? "joined" : "world");
			}
		}

		// 0.4.8: the launcher's "Start a new character" (its loading screen or window) leaves this file; the next skip of
		// the main menu starts a new game instead of loading the newest save. Read once, then removed.
		bool LauncherAskedNewCharacter()
		{
			PWSTR docs = nullptr;
			if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs))) {
				return false;
			}
			const auto file = std::filesystem::path{ docs } / "My Games" / "Fallout4" / "F4SE" / "F4Online-new-character.txt";
			CoTaskMemFree(docs);
			std::error_code error;
			if (!std::filesystem::exists(file, error)) {
				return false;
			}
			std::filesystem::remove(file, error);
			return true;
		}

		void SkipMainMenu()
		{
			const auto& settings = Config::Get();
			if (menuDone || !settings.onlineOnly || !settings.autoStart) {
				menuDone = true;
				return;
			}
			if (!AtMainMenu() || MenuOpen(OpenMenus::Menu::kLoading)) {
				mainMenuSince = {};
				if (skipTries > 0 && !AtMainMenu()) {
					menuDone = true;  // the skip took: in the world (or on its way there)
				}
				return;
			}
			const auto now = Clock::now();
			if (mainMenuSince == Clock::time_point{}) {
				mainMenuSince = now;
				REX::INFO("AltStart: the main menu is up{}", skipTries ? " again" : "");
			}
			if (now - mainMenuSince < 1500ms || (skipTries > 0 && now - skipTriedAt < SKIP_RETRY)) {
				return;
			}
			if (skipTries >= SKIP_TRIES) {
				REX::WARN("AltStart: the main menu is still up after {} tries to skip it: leaving it to the player", skipTries);
				menuDone = true;
				TellLauncher("stuck");
				return;
			}
			if (skipTries == 0 && LauncherAskedNewCharacter()) {
				REX::INFO("AltStart: the launcher asked for a new character");
				serverCharacter = false;
				forceNew = true;
			}
			++skipTries;
			skipTriedAt = now;
			if (const auto save = forceNew ? std::filesystem::path{} : NewestSave(); !save.empty()) {
				REX::INFO("AltStart: main menu skipped (try {}): loading the newest save, {}", skipTries, save.stem().string());
				Run(std::format("load \"{}\"", save.stem().string()));
				return;
			}
			if (skipTries > 1) {
				REX::WARN("AltStart: try {}: no save found and the new game didn't start", skipTries);
			}
			REX::INFO("AltStart: main menu skipped: {}, starting a new game", forceNew ? "a new character for the server" : "no save yet");
			forceNew = false;
			freshFromMenu = true;
			Run("coc Vault111Ext");
			OnNewGame();
		}
	}

	void OnNewGame()
	{
		// A new game the launcher started is the server's character from its first moment (ServerCharacters).
		serverCharacter = Config::Get().onlineOnly;
		joinedSince = {};
		if (!Config::Get().altStart) {
			REX::INFO("AltStart: off (bAltStart)");
			return;
		}
		packTaken = false;
		packChosen = -1;
		tries = 0;
		hostToReach = 0;
		boxPage = 0;
		Set(Phase::kWaitWorld);
	}

	void OnLoaded()
	{
		if (std::exchange(freshFromMenu, false) && phase == Phase::kWaitWorld) {
			return;  // the game we started from the main menu said it loaded: still our new game
		}
		phase = Phase::kOff;
		hostToReach = 0;
		lockCheck = true;    // a server character without the launcher? (CharacterFrame)
		joinedSince = {};
		loadedCheck = true;  // looked over once in the world (Frame, kOff)
		loadedSince = {};
		if (std::exchange(graceSaved, false)) {
			Ghost(false);  // a save made in a grace period
		}
	}

	void OnWelcome(std::uint32_t a_hostId)
	{
		if (Joiner() && phase != Phase::kOff && a_hostId != 0) {
			REX::INFO("AltStart: joined: going to the host ({}) once the start is done", a_hostId);
			hostToReach = a_hostId;
			hostSince = Clock::now();
		}
	}

	bool AtStart()
	{
		return AtDiamondCity();
	}

	void GiveRespawnKit()
	{
		Give({ Kind::kArmor, "Vault 111 Jumpsuit", VAULT_SUIT, 1, true });
		Give({ Kind::kWeapon, "Combat Knife", 0, 1, true });
		Run(std::format("player.equipitem {:08X} 1", PIPBOY));
	}

	void Protect()
	{
		if (!Config::Get().altStart || (phase != Phase::kOff && phase != Phase::kGrace && phase != Phase::kDone)) {
			return;  // off, or the start itself is under way (it has its own ghost)
		}
		REX::INFO("AltStart: a respawn: unhittable for the grace period");
		StartGrace();
	}

	bool MoveToStart()
	{
		if (!marketFailed) {
			REX::INFO("AltStart: to the market inside Diamond City; the player is now in {}", WhereIs());
			Run(std::string{ MARKET_CELL });
			return true;
		}
		if (const auto marker = DiamondCityMarker()) {
			REX::INFO("AltStart: to Diamond City's gate ({:08X}); the player is now in {}", marker->GetFormID(), WhereIs());
			Run(std::format("player.moveto {:08X}", marker->GetFormID()));
			return true;
		}
		return false;
	}

	void StartNotReached()
	{
		if (!marketFailed) {
			marketFailed = true;
			REX::WARN("AltStart: the market was not reached by its cell's name: the gate outside is the start from now");
		}
	}

	std::uint32_t StartMarker()
	{
		const auto marker = DiamondCityMarker();
		return marker ? marker->GetFormID() : 0;
	}

	bool PressBox(std::uint8_t a_button)
	{
		if (phase != Phase::kPack) {
			return false;
		}
		std::scoped_lock l{ pressLock };
		pressed = a_button;
		return true;
	}

	std::string Describe()
	{
		constexpr std::array<std::string_view, 9> PHASES{ "off", "wait_world", "move", "clear", "looks", "special", "pack", "grace", "done" };
		const auto index = static_cast<std::size_t>(phase);
		const auto left = phase == Phase::kGrace ? std::chrono::duration_cast<std::chrono::seconds>(graceUntil - Clock::now()).count() : 0;
		return std::format("phase={} ghost={} graceLeft={} pack={} launch={}", index < PHASES.size() ? PHASES[index] : "?", ghostOn ? 1 : 0, (std::max)(left, decltype(left){ 0 }),
			packTaken ? "taken" : "not_taken", launchState.empty() ? "-" : launchState);
	}

	bool Busy()
	{
		return phase != Phase::kOff && phase != Phase::kGrace && phase != Phase::kDone;
	}

	namespace
	{
		void ShowCharacterBox(CharacterBox a_box, const std::string& a_reason)
		{
			const auto manager = RE::MessageMenuManager::GetSingleton();
			if (!manager) {
				return;
			}
			{
				std::scoped_lock l{ pressLock };
				characterPressed.reset();
			}
			characterBox = a_box;
			if (a_box == CharacterBox::kLocked) {
				manager->Create("Fallout 4 Online",
					"This character belongs to the Fallout 4 Online server. It can only be played there: start the game with the Fallout 4 Online shortcut.",
					new CharacterBoxCallback(), RE::WARNING_TYPES::kDefault, "Back to the main menu", nullptr, nullptr, nullptr);
			} else {
				const auto reason = a_reason.substr((std::min)(a_reason.size(), ServerCharacters::REFUSAL_PREFIX.size()));
				const auto body = std::format("The server didn't let this character in:\n{}\n\nStart a new character for the server now? This one stays in your saves.", reason);
				manager->Create("Fallout 4 Online", body.c_str(), new CharacterBoxCallback(), RE::WARNING_TYPES::kDefault, "Start a new character", "Quit the game", nullptr,
					nullptr);
			}
		}

		void QuitToMainMenu()
		{
			if (!Papyrus::CallStatic("Game", "QuitToMainMenu", [](auto&) {})) {
				REX::WARN("AltStart: Game.QuitToMainMenu could not be called: quitting the game");
				Papyrus::CallStatic("Debug", "QuitGame", [](auto&) {});
			}
		}

		// Fallout 4 Online, a server game (bOnlineOnly): the quick save and quick load keys (F5, F9 and the pad's) do nothing.
		// Their buttons are taken off in the control map the game has in memory (never written to ControlMap_Custom.txt by
		// us), and looked at again every few seconds in case the game built its maps again (its controls settings).
		Clock::time_point quickKeysAt{};
		bool              quickKeysLogged = false;

		void UnmapQuickKeys(Clock::time_point a_now)
		{
			if (a_now - quickKeysAt < 5s) {
				return;
			}
			quickKeysAt = a_now;
			const auto map = RE::ControlMap::GetSingleton();
			if (!map) {
				return;
			}
			const RE::BSFixedString quicksave{ "Quicksave" };
			const RE::BSFixedString quickload{ "Quickload" };
			std::uint32_t           taken = 0;
			for (auto* context : map->controlMaps) {
				if (!context) {
					continue;
				}
				for (auto& mappings : context->deviceMappings) {
					for (auto& mapping : mappings) {
						if ((mapping.eventID == quicksave || mapping.eventID == quickload) && mapping.inputKey != static_cast<std::int32_t>(RE::ControlMap::kInvalid)) {
							mapping.inputKey = static_cast<std::int32_t>(RE::ControlMap::kInvalid);
							++taken;
						}
					}
				}
			}
			if (taken > 0 && !std::exchange(quickKeysLogged, true)) {
				REX::INFO("AltStart: server game: the quick save and quick load keys are off ({} buttons)", taken);
			}
		}

		// Fallout 4 Online: characters made for the server (common/ServerCharacters.h), the game's side.
		void CharacterFrame(Clock::time_point a_now)
		{
			const auto& settings = Config::Get();
			if (settings.onlineOnly) {
				UnmapQuickKeys(a_now);
			}
			// A box is up: its answer.
			if (characterBox != CharacterBox::kNone) {
				std::optional<std::uint8_t> answer;
				{
					std::scoped_lock l{ pressLock };
					answer = std::exchange(characterPressed, std::nullopt);
				}
				if (!answer) {
					return;
				}
				const auto box = std::exchange(characterBox, CharacterBox::kNone);
				if (box == CharacterBox::kPack) {
					return;  // the starter pack's box: OK
				}
				if (box == CharacterBox::kLocked) {
					REX::INFO("AltStart: a server character was loaded without the launcher: back to the main menu");
					QuitToMainMenu();
				} else if (*answer == 0) {
					REX::INFO("AltStart: the server refused this character: starting a new one");
					forceNew = true;
					menuDone = false;
					skipTries = 0;
					mainMenuSince = {};
					QuitToMainMenu();
				} else {
					REX::INFO("AltStart: the server refused this character: the player quits");
					Papyrus::CallStatic("Debug", "QuitGame", [](auto&) {});
				}
				return;
			}
			if (!InWorld() || !Hud::IsSettled()) {
				return;
			}
			// A character of the server's, loaded without the launcher (single player): not played here.
			if (std::exchange(lockCheck, false) && serverCharacter && !settings.onlineOnly) {
				REX::WARN("AltStart: this character belongs to the server and the game wasn't started by the launcher");
				ShowCharacterBox(CharacterBox::kLocked, {});
				return;
			}
			// Refused by the server: offer a new character (the launcher's game only; a join from the menu just says why).
			{
				std::string reason;
				{
					std::scoped_lock l{ pressLock };
					if (std::exchange(refusedPending, false)) {
						reason = refusedReason;
					}
				}
				if (!reason.empty() && settings.onlineOnly) {
					serverCharacter = false;  // the server's answer: not one of its characters
					joinedSince = {};
					ShowCharacterBox(CharacterBox::kRefused, reason);
					return;
				}
			}
			// The server gave this character its own starter pack: given once the start is done. A server that gives none (it
			// keeps no characters): after a minute in it, the player picks one of the five as before.
			if (!packTaken && settings.onlineOnly && settings.altStart && (phase == Phase::kOff || phase == Phase::kGrace || phase == Phase::kDone)) {
				std::optional<std::uint16_t> given;
				{
					std::scoped_lock l{ pressLock };
					given = serverPack;
				}
				if (given) {
					GivePack(*given);
					const auto pack = PackAt(*given);
					const auto body = std::format("The server gave this character its own starter pack, one no other player has:\n\n{}: {}\n\nEvery pack also has a leather chest piece, 3 stimpaks and 2 purified water.",
						pack.title, pack.about);
					if (const auto manager = RE::MessageMenuManager::GetSingleton()) {
						{
							std::scoped_lock l{ pressLock };
							characterPressed.reset();
						}
						characterBox = CharacterBox::kPack;
						manager->Create("Fallout 4 Online", body.c_str(), new CharacterBoxCallback(), RE::WARNING_TYPES::kDefault, "OK", nullptr, nullptr, nullptr);
					}
					return;
				}
				if (Session::GetStatus().link == Session::Status::Link::kJoined && joinedSince != Clock::time_point{} && a_now - joinedSince >= 60s &&
					phase != Phase::kGrace) {
					REX::INFO("AltStart: in the server a minute and it gave no starter pack: the player picks one");
					Set(Phase::kPack);
					boxPage = 0;
					ShowPackBox();
					return;
				}
			}
			// In the server for a while (a refused character goes within seconds): this character is the server's now.
			if (settings.onlineOnly) {
				if (Session::GetStatus().link != Session::Status::Link::kJoined) {
					joinedSince = {};
				} else if (joinedSince == Clock::time_point{}) {
					joinedSince = a_now;
				} else if (!serverCharacter && a_now - joinedSince >= 30s) {
					REX::INFO("AltStart: this character plays on the server: it is the server's from now on");
					serverCharacter = true;
				}
			}
		}
	}

	void OnStarterPack(std::uint16_t a_pack)
	{
		std::scoped_lock l{ pressLock };
		serverPack = a_pack;
	}

	void StartNewCharacter()
	{
		REX::INFO("AltStart: the player asked for a new character: back to the main menu, then a new game");
		serverCharacter = false;  // this game's saves keep their mark; the new game sets its own
		forceNew = true;
		menuDone = false;
		skipTries = 0;
		mainMenuSince = {};
		QuitToMainMenu();
	}

	void OnCharacterRefused(const std::string& a_reason)
	{
		std::scoped_lock l{ pressLock };
		refusedReason = a_reason;
		refusedPending = true;
	}

	void Frame()
	{
		SkipMainMenu();
		CharacterFrame(Clock::now());
		LaunchStateFrame();
		const auto now = Clock::now();
		// FadeWatch leaves the opening's fades to the game (an unnamed new character counts as in the opening), so our own
		// check: 5 s after the start is done the screen must be clear.
		if (!finishChecked && now - finishedAt >= 5s) {
			finishChecked = true;
			if (OpenMenus::Open(OpenMenus::Menu::kFader)) {
				REX::WARN("AltStart: the screen is still faded 5 s after the start: forcing the fade off");
				ClearIntro("fallback");
				FadeWatch::FadeIn();
			} else {
				REX::INFO("AltStart: the screen is clear");
			}
		}
		switch (phase) {
		case Phase::kWaitWorld:
			if (!InWorld()) {
				since = now;
			} else if (now - since >= SETTLE) {
				SkipOpening();
				tries = 0;
				lastMove = {};
				Set(Phase::kMove);
			}
			break;
		case Phase::kMove:
			if (!InWorld()) {
				break;  // a loading screen (the move's own, or the intro's): wait for it
			}
			if (AtDiamondCity()) {
				REX::INFO("AltStart: really in Diamond City after {} move(s): {}", tries, WhereIs());
				MarkNearestSettlement();
				ClearIntro("arrived");
				Set(Phase::kClear);
			} else if (tries == 0 || now - lastMove >= 6s) {
				if (tries >= 4) {
					REX::WARN("AltStart: still not in Diamond City after {} moves ({}): going on", tries, WhereIs());
					ClearIntro("gave up moving");
					Set(Phase::kClear);
				} else {
					MoveToDiamondCity();
				}
			}
			break;
		case Phase::kClear:
			if (now - since >= 1500ms) {
				if (!AtDiamondCity() && tries < 4) {
					REX::WARN("AltStart: pulled away from Diamond City ({}): moving again", WhereIs());
					Set(Phase::kMove);
					lastMove = {};
					break;
				}
				// 0.4.7: the looks menu showed an empty spot instead of the character (mic, 2026-12-10): it was opened 1.5 s
				// after a move's loading screen, in first person, the body's 3D maybe not back yet. The menu's camera turns
				// to the body the game draws in third person: third person first, the body loaded, then the menu.
				const auto player = RE::PlayerCharacter::GetSingleton();
				if ((!player || !player->Get3D()) && now - since < 10s) {
					break;  // the body isn't loaded yet
				}
				if (lookCameraAt == Clock::time_point{}) {
					if (OpenMenus::Open(OpenMenus::Menu::kFader)) {
						ClearIntro("still faded");  // once more, then on
					}
					REX::INFO("AltStart: third person for the looks menu (body {})", player && player->Get3D() ? "loaded" : "still not loaded after 10 s");
					GameCall("ForceThirdPerson", [](auto&) {});
					lookCameraAt = now;
					break;
				}
				if (now - lookCameraAt < 800ms) {
					break;  // the camera's switch
				}
				lookCameraAt = {};
				looksTurned = false;
				Set(Phase::kLooks);
				Run("showlooksmenu player 1");
			}
			break;
		case Phase::kLooks:
			if (MenuOpen(OpenMenus::Menu::kLooks)) {
				if (!menuSeen) {
					menuSeen = true;
					looksTurnAt = {};
					cursorHeld = false;
					since = now;  // the turn waits a moment for the menu's camera
				} else if (!looksTurned && now - since >= 500ms) {
					looksTurned = true;
					TurnToCamera();
				} else if (looksTurned) {
					LooksTurnFrame(now);
				}
			} else if (menuSeen || now - since > MENU_WAIT) {
				if (!menuSeen) {
					REX::WARN("AltStart: the looks menu never opened");
				}
				Set(Phase::kSpecial);
				GameCall("ShowSPECIALMenu", [](auto&) {});
			}
			break;
		case Phase::kSpecial:
			if (MenuOpen(OpenMenus::Menu::kSpecial)) {
				menuSeen = true;
			} else if (menuSeen || now - since > MENU_WAIT) {
				if (!menuSeen) {
					REX::WARN("AltStart: the S.P.E.C.I.A.L. menu never opened");
				}
				if (packTaken) {
					FinishCharacter();
				} else if (Config::Get().onlineOnly) {
					REX::INFO("AltStart: the starter pack comes from the server once we're in it");
					FinishCharacter();
				} else {
					Set(Phase::kPack);
					boxPage = 0;
					ShowPackBox();
				}
			}
			break;
		case Phase::kPack:
			{
				std::optional<std::uint8_t> press;
				{
					std::scoped_lock l{ pressLock };
					press = std::exchange(pressed, std::nullopt);
				}
				if (!press) {
					if (!MenuOpen(OpenMenus::Menu::kMessageBox) && now - since > 3s) {
						ShowPackBox();  // the box went away without an answer (another menu): again
						since = now;
					}
					break;
				}
				const int choice = boxPage == 0 ? (*press < 3 ? *press : -1) : (*press < 2 ? 3 + *press : -1);
				if (choice < 0) {
					boxPage = boxPage == 0 ? 1 : 0;
					ShowPackBox();
					since = now;
					break;
				}
				if (!packTaken) {
					GivePack(choice);
				}
				FinishCharacter();
			}
			break;
		case Phase::kGrace:
			if (now >= graceUntil) {
				Ghost(false);
				Hud::Notify(Text::Get("start.grace_over"));
				REX::INFO("AltStart: grace period over");
				Set(Phase::kDone);
			}
			[[fallthrough]];
		case Phase::kDone:
			KeepPipboy(now);
			if (hostToReach) {
				if (Party::TeleportedTo(hostToReach)) {
					REX::INFO("AltStart: next to the host");
					hostToReach = 0;
					StartGrace();
				} else if (now - hostSince > 3min) {
					REX::WARN("AltStart: couldn't reach the host: {}", Party::TeleportProblem());
					hostToReach = 0;
				} else if (now - hostTry > 5s && !Party::TeleportingTo(hostToReach)) {
					hostTry = now;
					Party::TeleportTo(hostToReach);
				}
			}
			break;
		case Phase::kOff:
			{
				const auto& settings = Config::Get();
				const bool  ours = packTaken || (settings.onlineOnly && settings.altStart);  // the launcher's game, or a starter pack's
				if (loadedCheck && ours) {
					if (!InWorld()) {
						loadedSince = {};
					} else if (loadedSince == Clock::time_point{}) {
						loadedSince = now;
						// Unhittable from the first frame in the world: mic's went down a second after a load, before any
						// grace period had begun (whatever stood at the spot had three seconds of the check below).
						if (settings.altStart) {
							REX::INFO("AltStart: a loaded character is in the world: unhittable from now, its grace period follows");
							Ghost(true);
						}
					} else if (now - loadedSince >= 3s) {
						loadedCheck = false;
						const auto state = Pipboy();
						const bool offer = false;  // 0.4.8: the launcher's characters get their pack from the server (CharacterFrame)
						const bool grace = !offer && settings.altStart;
						REX::INFO("AltStart: a loaded character: starter pack {}, Pip-Boy {}{}; the start's ghost is {}", packTaken ? "taken" : "not taken",
							state.carried ? "carried" : "missing", state.worn ? ", worn" : ", not worn",
							offer ? "kept on until the pack is picked" : grace ? "kept on for the grace period" : "taken off");
						// One a save made during the start left on. A character still to pick its pack stays unhittable while the
						// box is up (mic's went down under it the moment the ghost came off), and its grace period follows. Any
						// other loaded character of ours gets the grace period now: a load is a spawn like any other.
						if (!grace) {
							Ghost(offer);
						}
						GameCall("SetInCharGen", [](auto& a_out) { a_out = RE::BSScript::detail::PackVariables(false, false, false); });
						if (grace) {
							StartGrace();
							break;
						}
					}
				}
				if (ours) {
					KeepPipboy(now);  // a loaded character of our fast start
				}
			}
			break;
		default:
			break;
		}
	}

	std::vector<std::uint8_t> SaveRecord()
	{
		if (!packTaken && phase != Phase::kGrace && !serverCharacter) {
			return {};
		}
		// The third byte (0.4.8): the server's character. Older builds read the first two only.
		// Bytes 4 and 5 (0.4.8): the pack's whole number (a server's packs go past 254).
		const auto pack = static_cast<std::uint16_t>((std::max)(packChosen, 0));
		return { static_cast<std::uint8_t>(packTaken ? 1 + (std::min)(pack, std::uint16_t{ 254 }) : 0), static_cast<std::uint8_t>(phase == Phase::kGrace ? 1 : 0),
			static_cast<std::uint8_t>(serverCharacter ? 1 : 0), static_cast<std::uint8_t>(pack & 0xFF), static_cast<std::uint8_t>(pack >> 8) };
	}

	void LoadRecord(const std::vector<std::uint8_t>& a_bytes)
	{
		packTaken = !a_bytes.empty() && a_bytes[0] != 0;
		packChosen = packTaken ? a_bytes[0] - 1 : -1;
		graceSaved = a_bytes.size() > 1 && a_bytes[1] != 0;
		serverCharacter = a_bytes.size() > 2 && a_bytes[2] != 0;
		if (packTaken && a_bytes.size() > 4) {
			packChosen = a_bytes[3] | (a_bytes[4] << 8);
		}
		std::scoped_lock l{ pressLock };
		serverPack.reset();
	}

	void RevertRecord()
	{
		packTaken = false;
		packChosen = -1;
		graceSaved = false;
		serverCharacter = false;
		std::scoped_lock l{ pressLock };
		serverPack.reset();
	}
}

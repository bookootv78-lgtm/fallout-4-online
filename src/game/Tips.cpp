#include "game/Tips.h"

#include "Config.h"
#include "Text.h"
#include "game/AltStart.h"
#include "game/Companions.h"
#include "game/Downed.h"
#include "game/Hud.h"
#include "game/NoTravel.h"
#include "game/OpenMenus.h"
#include "game/RemotePlayers.h"
#include "game/TipRules.h"
#include "game/UiKeyNames.h"

// Fallout 4 Online: see Tips.h. Original code.
namespace Tips
{
	namespace
	{
		using TipRules::Clock;
		using TipRules::Tip;
		using namespace std::chrono_literals;

		constexpr float NEAR = 2800.0f;  // another player this close (about 40 m) is "near"

		TipRules::Book    book;
		Clock::time_point looked{};
		bool              boxUp = false;

		// The welcome box's answer, from whichever thread runs the box.
		std::mutex                  pressLock;
		std::optional<std::uint8_t> pressed;

		class BoxCallback final : public RE::IMessageBoxCallback
		{
		public:
			void operator()(std::uint8_t a_button) override
			{
				std::scoped_lock l{ pressLock };
				pressed = a_button;
			}
		};

		std::uint16_t Level()
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			return player ? static_cast<std::uint16_t>((std::max)(player->GetLevel(), std::int16_t{ 0 })) : 0;
		}

		std::string ChatKey()
		{
			const auto name = UiKeyNames::Name(Config::Get().keyChat);
			return UiKeyNames::IsId(name) ? Text::Get(name) : name;
		}

		bool InDiamondCity(const RE::PlayerCharacter* a_player)
		{
			if (AltStart::AtStart()) {
				return true;
			}
			// Inside the walls is a worldspace of its own, away from the market's map marker AtStart measures by.
			const auto cell = a_player->GetParentCell();
			const auto world = cell && !cell->IsInterior() ? cell->worldSpace : nullptr;
			if (world && std::string_view{ RE::TESFullName::GetFullName(*world) } == "Diamond City") {
				return true;
			}
			// Its shops and homes (Home Plate, the market's stalls) are interiors: their location sits under Diamond City's.
			int depth = 0;
			for (auto location = a_player->currentLocation; location && depth < 8; location = location->parentLoc, ++depth) {
				if (std::string_view{ RE::TESFullName::GetFullName(*location) } == "Diamond City") {
					return true;
				}
			}
			return false;
		}

		bool PlayerNear(const RE::PlayerCharacter* a_player)
		{
			if (!RemotePlayers::Any()) {
				return false;
			}
			for (const auto& info : RemotePlayers::List()) {
				if (info.actor && info.actor->GetParentCell() == a_player->GetParentCell() && info.actor->data.location.GetDistance(a_player->data.location) < NEAR) {
					return true;
				}
			}
			return false;
		}

		TipRules::Facts Read()
		{
			TipRules::Facts facts;
			const auto      player = RE::PlayerCharacter::GetSingleton();
			facts.onServer = NoTravel::Active();
			facts.settled = player && player->GetParentCell() && player->Get3D() && Hud::IsSettled() && !OpenMenus::MainMenuOpen() &&
			                !OpenMenus::Open(OpenMenus::Menu::kLoading);
			if (!facts.settled) {
				return facts;
			}
			facts.menuOpen = OpenMenus::AnyOpen({ OpenMenus::Menu::kPipboy, OpenMenus::Menu::kMessageBox, OpenMenus::Menu::kLooks, OpenMenus::Menu::kSpecial,
				OpenMenus::Menu::kConsole, OpenMenus::Menu::kDialogue, OpenMenus::Menu::kPause, OpenMenus::Menu::kWorkshop, OpenMenus::Menu::kBarter,
				OpenMenus::Menu::kContainer, OpenMenus::Menu::kTerminal, OpenMenus::Menu::kLevelUp, OpenMenus::Menu::kVats, OpenMenus::Menu::kMultiplayer,
				OpenMenus::Menu::kFader, OpenMenus::Menu::kLockpicking, OpenMenus::Menu::kExamine, OpenMenus::Menu::kSleepWait });
			facts.starting = AltStart::Busy();
			facts.down = Downed::IsDown() || player->IsDead(false);
			facts.inCombat = player->IsInCombat();
			if (const auto values = RE::ActorValue::GetSingleton(); values && values->health) {
				auto&       owner = static_cast<RE::ActorValueOwner&>(*player);
				const float most = owner.GetPermanentActorValue(*values->health);
				facts.hurt = most > 0.0f && owner.GetActorValue(*values->health) < most / 3.0f;
			}
			facts.atStart = InDiamondCity(player);
			facts.hasFollower = Companions::Following() != nullptr;
			facts.playerNear = PlayerNear(player);
			facts.leveledUp = Level() > book.startLevel;
			return facts;
		}

		void ShowWelcome()
		{
			const auto manager = RE::MessageMenuManager::GetSingleton();
			if (!manager || !Hud::IsSettled()) {
				return;  // asked again in a moment
			}
			{
				std::scoped_lock l{ pressLock };
				pressed.reset();
			}
			const auto title = Text::Get("tips.welcome_title");
			const auto body = Text::Format("tips.welcome_body", { { "key", ChatKey() } });
			const auto ok = Text::Get("tips.welcome_ok");
			const auto stop = Text::Get("tips.welcome_stop");
			manager->Create(title.c_str(), body.c_str(), new BoxCallback(), RE::WARNING_TYPES::kDefault, ok.c_str(), stop.c_str(), nullptr, nullptr);
			boxUp = true;
			REX::INFO("Tips: welcome box");
		}

		void Show(Tip a_tip)
		{
			if (a_tip == Tip::kWelcome) {
				ShowWelcome();
				return;
			}
			if (!Hud::IsSettled()) {
				return;
			}
			const auto key = std::string{ TipRules::Key(a_tip) };
			Hud::Notify(a_tip == Tip::kChat ? Text::Format(key, { { "key", ChatKey() } }) : Text::Get(key));
			TipRules::Shown(book, a_tip, Clock::now());
			REX::INFO("Tips: {}", key);
		}
	}

	void OnNewCharacter()
	{
		if (!Config::Get().tips) {
			return;
		}
		TipRules::Begin(book, Level());
		REX::INFO("Tips: on for this new character");
	}

	void Frame()
	{
		if (!Config::Get().tips || !book.active || book.off) {
			return;
		}
		const auto now = Clock::now();
		if (boxUp) {
			std::optional<std::uint8_t> press;
			{
				std::scoped_lock l{ pressLock };
				press = pressed;
			}
			if (press) {
				boxUp = false;
				TipRules::Shown(book, Tip::kWelcome, now);
				if (*press == 1) {
					TipRules::TurnOff(book);
					Hud::Notify(Text::Get("tips.off"));
					REX::INFO("Tips: turned off at the welcome");
				}
			} else if (now - looked > 5s && !OpenMenus::Open(OpenMenus::Menu::kMessageBox)) {
				boxUp = false;  // the box went away without an answer (another menu took its place): asked again
			}
			return;
		}
		if (now - looked < 1s) {
			return;
		}
		looked = now;
		if (const auto tip = TipRules::Next(book, Read(), now)) {
			Show(*tip);
		}
	}

	void Command(const std::string& a_arg)
	{
		if (a_arg == "off") {
			TipRules::TurnOff(book);
			Hud::Notify(Text::Get("tips.off"));
		} else if (!Config::Get().tips) {
			Hud::Notify(Text::Get("tips.disabled"));  // bTips = false: nothing would show
		} else {
			TipRules::Replay(book, Level());
			Hud::Notify(Text::Get("tips.on"));
		}
	}

	std::vector<std::uint8_t> SaveRecord()
	{
		return TipRules::Encode(book);
	}

	void LoadRecord(const std::vector<std::uint8_t>& a_bytes)
	{
		book = TipRules::Decode(a_bytes);
		boxUp = false;
	}

	void RevertRecord()
	{
		book = {};
		boxUp = false;
	}

}

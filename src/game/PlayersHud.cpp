#include "game/PlayersHud.h"

#include "Config.h"
#include "game/Hud.h"
#include "game/Party.h"
#include "game/PlayersHudRules.h"
#include "game/RemotePlayers.h"
#include "game/Story.h"
#include "net/Session.h"

// Fallout 4 Online: see PlayersHud.h. Original code.
namespace PlayersHud
{
	namespace
	{
		using GValue = Scaleform::GFx::Value;
		using Clock = std::chrono::steady_clock;
		using namespace std::chrono_literals;

		constexpr const char* FIELD_NAME = "f4mpPlayersOnline";
		constexpr std::uint32_t RED = 0xFF3B3B;
		constexpr double        SIZE = 16.0;
		constexpr double        LEFT = 24.0;  // the HUD's 1280x720 stage
		constexpr double        TOP = 14.0;

		std::mutex        textLock;
		std::string       latest;   // "" = hidden
		std::string       written;  // what the field shows (HUD's update only)
		Clock::time_point built{};

		std::mutex                 partyLock;
		std::vector<std::uint32_t> party;  // who is in our party, us too (SetParty)

		std::string Build()
		{
			if (Session::GetStatus().link != Session::Status::Link::kJoined) {
				std::scoped_lock l{ partyLock };
				party.clear();  // a party is the session's: the next one tells us anew
				return {};
			}
			if (!Config::Get().playersOnline) {
				return {};
			}
			std::vector<std::uint32_t> members;
			{
				std::scoped_lock l{ partyLock };
				members = party;
			}
			std::vector<PlayersHudRules::Player> players;
			if (const auto self = RE::PlayerCharacter::GetSingleton()) {
				const char* name = self->GetDisplayFullName();
				players.push_back({ name ? name : "", static_cast<std::uint16_t>((std::max)(self->GetLevel(), std::int16_t{ 0 })), true });
			}
			for (const auto& player : RemotePlayers::List()) {
				players.push_back({ player.name, Party::LevelOf(player.id), false, player.id, std::ranges::find(members, player.id) != members.end() });
			}
			// Parties are a server's where each player has their own story (the server has "!party" only then).
			return PlayersHudRules::Lines(std::move(players), !Story::Shared());
		}

		std::optional<GValue> FindField(GValue& a_root)
		{
			GValue arg{ FIELD_NAME };
			GValue field;
			if (!a_root.Invoke("getChildByName", &field, &arg, 1) || !field.IsDisplayObject()) {
				return std::nullopt;
			}
			return field;
		}

		std::optional<GValue> MakeField(Scaleform::GFx::Movie* a_movie, GValue& a_root)
		{
			GValue field;
			a_movie->CreateObject(&field, "flash.text.TextField");
			GValue format;
			a_movie->CreateObject(&format, "flash.text.TextFormat");
			if (!field.IsDisplayObject() || !format.IsObject()) {
				return std::nullopt;
			}
			format.SetMember("font", GValue("$MAIN_Font_Bold"));
			format.SetMember("size", GValue(SIZE));
			format.SetMember("color", GValue(RED));
			field.SetMember("name", GValue(FIELD_NAME));
			field.SetMember("defaultTextFormat", format);
			field.SetMember("embedFonts", GValue(true));
			field.SetMember("multiline", GValue(true));
			field.SetMember("wordWrap", GValue(false));
			field.SetMember("autoSize", GValue("left"));
			field.SetMember("selectable", GValue(false));
			field.SetMember("mouseEnabled", GValue(false));
			field.SetMember("x", GValue(LEFT));
			field.SetMember("y", GValue(TOP));
			// A dark edge, so red reads on any sky.
			const GValue glowArgs[]{ GValue(0x000000u), GValue(1.0), GValue(3.0), GValue(3.0), GValue(4.0) };
			GValue       glow;
			a_movie->CreateObject(&glow, "flash.filters.GlowFilter", glowArgs, static_cast<std::uint32_t>(std::size(glowArgs)));
			if (glow.IsObject()) {
				GValue filters;
				a_movie->CreateArray(&filters);
				filters.PushBack(glow);
				field.SetMember("filters", filters);
			}
			if (!a_root.Invoke("addChild", nullptr, &field, 1)) {
				return std::nullopt;
			}
			REX::INFO("PlayersHud: list added to the HUD");
			return field;
		}
	}

	void SetParty(std::vector<std::uint32_t> a_members)
	{
		std::scoped_lock l{ partyLock };
		party = std::move(a_members);
	}

	void Frame()
	{
		const auto now = Clock::now();
		if (now - built < 500ms) {
			return;
		}
		built = now;
		auto text = Build();
		std::scoped_lock l{ textLock };
		latest = std::move(text);
	}

	void OnHudAdvance(RE::IMenu* a_hud)
	{
		if (!a_hud || Hud::LoadingScreenUp() || !Hud::IsSettled()) {
			return;
		}
		std::string text;
		{
			std::scoped_lock l{ textLock };
			text = latest;
		}
		const auto movie = a_hud->uiMovie.get();
		GValue     root;
		if (!movie || !movie->GetVariable(&root, "root") || !root.IsDisplayObject()) {
			return;
		}
		auto field = FindField(root);
		if (!field) {
			if (text.empty()) {
				return;
			}
			written.clear();
			field = MakeField(movie, root);
			if (!field) {
				return;
			}
		}
		if (text == written) {
			return;
		}
		written = text;
		field->SetMember("visible", GValue(!text.empty()));
		field->SetMember("text", GValue(text.c_str()));
	}
}

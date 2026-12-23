#include "game/ChatBubbles.h"

#include "Config.h"
#include "game/ChatBubbleRules.h"
#include "game/Equipment.h"
#include "game/Hud.h"
#include "game/Online.h"
#include "game/PlayersHudRules.h"
#include "game/RemotePlayers.h"
#include "net/Session.h"

// Fallout 4 Online: see ChatBubbles.h. Original code.
namespace ChatBubbles
{
	namespace
	{
		using GValue = Scaleform::GFx::Value;
		using Clock = std::chrono::steady_clock;
		using namespace std::chrono_literals;
		using ChatBubbleRules::Bubble;

		constexpr const char*   PANEL_NAME = "f4mpChatBubbles";
		constexpr const char*   HEAD_BONE = "Head";
		constexpr std::uint32_t TEXT = 0xF2F2F2;
		constexpr std::uint32_t BACK = 0x0A0A0A;
		constexpr double        BACK_ALPHA = 0.6;

		// A bubble's spot as the frame found it: the engine's projection, placed on the stage inside the HUD's update
		// (the stage is the movie's to tell).
		struct Found
		{
			ChatBubbleRules::Said   said;
			MenuIconPlace::Screen   screen;
			float                   distance = 0.0f;
		};

		std::mutex                     foundLock;
		std::vector<Found>             found;      // main thread writes, the HUD's update reads
		std::vector<ChatBubbleRules::Said> said;   // main thread only
		Clock::time_point              saidAt{};
		Clock::time_point              saidRead{};

		// HUD's update only: what the HUD shows. Bubble i is the layer's child named "b<i>": looked up when it moves,
		// so nothing of the HUD's is kept here past one update.
		std::vector<Bubble> written;

		RE::NiPoint3 OverHead(RE::Actor* a_actor)
		{
			if (const auto head = Equipment::ChildNode(a_actor->Get3D(), HEAD_BONE)) {
				auto at = head->world.translate;
				at.z += MenuIconPlace::OVER_HEAD + ChatBubbleRules::OVER_ICON;
				return at;
			}
			auto at = a_actor->data.location;
			at.z += MenuIconPlace::OVER_FEET + ChatBubbleRules::OVER_ICON;
			return at;
		}

		bool Draw(GValue& a_graphics, const char* a_method, std::initializer_list<GValue> a_args)
		{
			return a_graphics.Invoke(a_method, nullptr, a_args.begin(), a_args.size());
		}

		std::optional<GValue> FindPanel(GValue& a_root)
		{
			GValue arg{ PANEL_NAME };
			GValue panel;
			if (!a_root.Invoke("getChildByName", &panel, &arg, 1) || !panel.IsDisplayObject()) {
				return std::nullopt;
			}
			return panel;
		}

		// One bubble: a dark plate with the words on it, its bottom middle at the sprite's own (0, 0).
		std::optional<GValue> MakeBubble(Scaleform::GFx::Movie* a_movie, GValue& a_panel, const Bubble& a_bubble, std::size_t a_index)
		{
			using namespace ChatBubbleRules;
			GValue sprite;
			a_movie->CreateObject(&sprite, "flash.display.Sprite");
			GValue plate;
			a_movie->CreateObject(&plate, "flash.display.Shape");
			GValue field;
			a_movie->CreateObject(&field, "flash.text.TextField");
			GValue format;
			a_movie->CreateObject(&format, "flash.text.TextFormat");
			GValue graphics;
			if (!sprite.IsDisplayObject() || !plate.IsDisplayObject() || !field.IsDisplayObject() || !format.IsObject() || !plate.GetMember("graphics", &graphics)) {
				return std::nullopt;
			}
			format.SetMember("font", GValue("$MAIN_Font_Bold"));
			format.SetMember("size", GValue(TEXT_SIZE));
			format.SetMember("color", GValue(TEXT));
			field.SetMember("defaultTextFormat", format);
			field.SetMember("embedFonts", GValue(true));
			field.SetMember("multiline", GValue(false));
			field.SetMember("wordWrap", GValue(false));
			field.SetMember("autoSize", GValue("left"));
			field.SetMember("selectable", GValue(false));
			field.SetMember("mouseEnabled", GValue(false));
			field.SetMember("text", GValue(a_bubble.text.c_str()));
			GValue                measured;
			std::optional<double> textWidth;
			if (field.GetMember("textWidth", &measured) && measured.IsNumber()) {
				textWidth = measured.GetNumber();
			}
			const auto width = PlayersHudRules::FieldWidth(textWidth, a_bubble.text, TEXT_SIZE);
			const auto height = TEXT_SIZE + 8.0;
			const auto left = -(width / 2.0 + PAD_X);
			const auto top = -(height + PAD_Y * 2.0);
			Draw(graphics, "beginFill", { GValue(BACK), GValue(BACK_ALPHA) });
			Draw(graphics, "drawRoundRect", { GValue(left), GValue(top), GValue(width + PAD_X * 2.0), GValue(height + PAD_Y * 2.0), GValue(8.0), GValue(8.0) });
			Draw(graphics, "endFill", {});
			sprite.Invoke("addChild", nullptr, &plate, 1);
			// The field's final place and size: fixed, so nothing the HUD does later can clip the text.
			field.SetMember("autoSize", GValue("none"));
			field.SetMember("width", GValue(width));
			field.SetMember("height", GValue(height));
			field.SetMember("x", GValue(-width / 2.0));
			field.SetMember("y", GValue(top + PAD_Y));
			sprite.Invoke("addChild", nullptr, &field, 1);
			sprite.SetMember("name", GValue(std::format("b{}", a_index).c_str()));
			sprite.SetMember("mouseEnabled", GValue(false));
			sprite.SetMember("mouseChildren", GValue(false));
			if (!a_panel.Invoke("addChild", nullptr, &sprite, 1)) {
				return std::nullopt;
			}
			return sprite;
		}

		void Put(GValue& a_sprite, const Bubble& a_bubble)
		{
			a_sprite.SetMember("x", GValue(a_bubble.x));
			a_sprite.SetMember("y", GValue(a_bubble.y));
			a_sprite.SetMember("scaleX", GValue(a_bubble.scale));
			a_sprite.SetMember("scaleY", GValue(a_bubble.scale));
			a_sprite.SetMember("alpha", GValue(a_bubble.alpha));
		}
	}

	void Frame()
	{
		const auto         now = Clock::now();
		std::vector<Found> next;
		const auto         player = RE::PlayerCharacter::GetSingleton();
		const bool         on = Config::Get().chatBubbles && Session::GetStatus().link == Session::Status::Link::kJoined && player && player->GetParentCell();
		if (on) {
			// The chat is read a few times a second; the ages run on between reads.
			if (now - saidRead >= 250ms) {
				saidRead = now;
				saidAt = now;
				std::vector<ChatBubbleRules::Heard> heard;
				for (auto& entry : Online::ChatEntries()) {
					heard.push_back({ entry.player, std::move(entry.text), entry.age, entry.self, entry.server });
				}
				said = ChatBubbleRules::Pick(heard);
			}
			if (!said.empty()) {
				const auto since = std::chrono::duration<double>(now - saidAt).count();
				for (const auto& info : RemotePlayers::List()) {
					const auto line = std::ranges::find(said, info.id, &ChatBubbleRules::Said::player);
					if (line == said.end() || !info.actor || !info.actor->Get3D() || info.actor->IsDisabled()) {
						continue;
					}
					const auto at = OverHead(info.actor);
					const auto screen = RE::HUDMenuUtils::WorldPtToScreenPt3(at);
					next.push_back({ { line->player, line->text, line->age + since }, { screen.x, screen.y, screen.z }, at.GetDistance(player->data.location) });
				}
			}
		} else {
			said.clear();
		}
		std::scoped_lock l{ foundLock };
		found = std::move(next);
	}

	void OnHudAdvance(RE::IMenu* a_hud)
	{
		if (!a_hud || Hud::LoadingScreenUp() || !Hud::IsSettled()) {
			return;
		}
		std::vector<Found> spots;
		{
			std::scoped_lock l{ foundLock };
			spots = found;
		}
		const auto movie = a_hud->uiMovie.get();
		GValue     root;
		if (!movie || !movie->GetVariable(&root, "root") || !root.IsDisplayObject()) {
			return;
		}
		auto shown = FindPanel(root);
		if (!shown) {
			// A rebuilt HUD (after a load) has no panel: what we kept of the old one is gone with it.
			written.clear();
		}
		const auto          frame = movie->GetVisibleFrameRect();
		std::vector<Bubble> bubbles;
		for (const auto& spot : spots) {
			if (auto bubble = ChatBubbleRules::Place(spot.said, spot.screen, spot.distance, { frame.x1, frame.y1, frame.x2, frame.y2 })) {
				bubbles.push_back(std::move(*bubble));
			}
		}
		bubbles = ChatBubbleRules::Order(std::move(bubbles));
		if (bubbles.empty() && !shown) {
			return;  // nothing said, nothing drawn: the HUD is left alone
		}
		if (shown && ChatBubbleRules::SameWords(written, bubbles)) {
			// The same bubbles: only the ones that moved are written.
			for (std::size_t i = 0; i < bubbles.size(); ++i) {
				if (!ChatBubbleRules::Moved(written[i], bubbles[i])) {
					continue;
				}
				const auto name = std::format("b{}", i);
				GValue     arg{ name.c_str() };
				GValue     sprite;
				if (shown->Invoke("getChildByName", &sprite, &arg, 1) && sprite.IsDisplayObject()) {
					Put(sprite, bubbles[i]);
					written[i] = bubbles[i];
				}
			}
			return;
		}
		// Other words, or another player's: the layer is made again.
		if (shown) {
			root.Invoke("removeChild", nullptr, &*shown, 1);
		}
		written.clear();
		if (bubbles.empty()) {
			return;
		}
		GValue panel;
		movie->CreateObject(&panel, "flash.display.Sprite");
		if (!panel.IsDisplayObject()) {
			return;
		}
		panel.SetMember("name", GValue(PANEL_NAME));
		panel.SetMember("mouseEnabled", GValue(false));
		panel.SetMember("mouseChildren", GValue(false));
		std::vector<Bubble> made;
		for (std::size_t i = 0; i < bubbles.size(); ++i) {
			auto sprite = MakeBubble(movie, panel, bubbles[i], i);
			if (!sprite) {
				return;  // the HUD would not make it: nothing is shown, and it is tried again at the next update
			}
			Put(*sprite, bubbles[i]);
			made.push_back(bubbles[i]);
		}
		if (root.Invoke("addChild", nullptr, &panel, 1)) {
			written = std::move(made);
		}
	}
}

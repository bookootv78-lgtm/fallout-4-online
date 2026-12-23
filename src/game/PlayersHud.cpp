#include "game/PlayersHud.h"

#include "Config.h"
#include "game/ChatHudRules.h"
#include "game/ChatSettings.h"
#include "game/Equipment.h"
#include "game/Hud.h"
#include "game/Online.h"
#include "game/Party.h"
#include "game/PlayersHudRules.h"
#include "game/RemotePlayers.h"
#include "net/Session.h"

// Fallout 4 Online: see PlayersHud.h. Original code.
namespace PlayersHud
{
	namespace
	{
		using GValue = Scaleform::GFx::Value;
		using Clock = std::chrono::steady_clock;
		using namespace std::chrono_literals;
		using PlayersHudRules::Panel;

		constexpr const char*   PANEL_NAME = "f4mpPlayersOnline";
		constexpr std::uint32_t RED = 0xFF3B3B;
		constexpr std::uint32_t RED_SOFT = 0xFF8F8F;  // levels and "+N more": there, not shouting
		constexpr std::uint32_t BACK = 0x0A0A0A;
		constexpr double        BACK_ALPHA = 0.55;

		std::mutex           textLock;
		std::optional<Panel> latest;   // none = hidden
		std::optional<Panel> written;  // what the HUD shows (HUD's update only)
		PlayersHudRules::Beside latestBeside;   // where the chat box is: the list sits beside it (with latest)
		PlayersHudRules::Beside writtenBeside;  // HUD's update only
		Clock::time_point    built{};

		std::optional<Panel> Build()
		{
			if (!Config::Get().playersOnline || Session::GetStatus().link != Session::Status::Link::kJoined) {
				return std::nullopt;
			}
			std::vector<PlayersHudRules::Player> players;
			if (const auto self = RE::PlayerCharacter::GetSingleton()) {
				const char* name = self->GetDisplayFullName();
				players.push_back({ name ? name : "", static_cast<std::uint16_t>((std::max)(self->GetLevel(), std::int16_t{ 0 })), true, Online::BadgeOf(Online::LocalId()).lfg });
			}
			for (const auto& player : RemotePlayers::List()) {
				players.push_back({ player.name, Party::LevelOf(player.id), false, Online::BadgeOf(player.id).lfg });
			}
			return PlayersHudRules::Build(std::move(players));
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

		// One line of text and how wide its field is. The field sizes itself to its text and the width is read back,
		// so the panel is drawn as wide as the names really are.
		struct Line
		{
			GValue field;
			double width = 0.0;
		};

		std::optional<Line> MakeLine(Scaleform::GFx::Movie* a_movie, const std::string& a_text, double a_size, std::uint32_t a_color)
		{
			GValue field;
			a_movie->CreateObject(&field, "flash.text.TextField");
			GValue format;
			a_movie->CreateObject(&format, "flash.text.TextFormat");
			if (!field.IsDisplayObject() || !format.IsObject()) {
				return std::nullopt;
			}
			format.SetMember("font", GValue("$MAIN_Font_Bold"));
			format.SetMember("size", GValue(a_size));
			format.SetMember("color", GValue(a_color));
			field.SetMember("defaultTextFormat", format);
			field.SetMember("embedFonts", GValue(true));
			field.SetMember("multiline", GValue(false));
			field.SetMember("wordWrap", GValue(false));
			field.SetMember("autoSize", GValue("left"));
			field.SetMember("selectable", GValue(false));
			field.SetMember("mouseEnabled", GValue(false));
			field.SetMember("text", GValue(a_text.c_str()));
			GValue                measured;
			std::optional<double> textWidth;
			if (field.GetMember("textWidth", &measured) && measured.IsNumber()) {
				textWidth = measured.GetNumber();
			}
			return Line{ field, PlayersHudRules::FieldWidth(textWidth, a_text, a_size) };
		}

		// The field's final place and size: fixed, so nothing the HUD does later can clip the text.
		void PutLine(GValue& a_panel, Line& a_line, double a_x, double a_y, double a_height)
		{
			a_line.field.SetMember("autoSize", GValue("none"));
			a_line.field.SetMember("width", GValue(a_line.width));
			a_line.field.SetMember("height", GValue(a_height));
			a_line.field.SetMember("x", GValue(a_x));
			a_line.field.SetMember("y", GValue(a_y));
			a_panel.Invoke("addChild", nullptr, &a_line.field, 1);
		}

		// The whole panel, built fresh: a dark plate with a red bar down its left edge, the header (title left, count
		// right) over a thin rule, then a row per player, names left and levels in a column of their own at the right.
		std::optional<GValue> MakePanel(Scaleform::GFx::Movie* a_movie, GValue& a_root, const Panel& a_panel, const PlayersHudRules::Beside& a_beside)
		{
			using namespace PlayersHudRules;
			GValue panel;
			a_movie->CreateObject(&panel, "flash.display.Sprite");
			GValue plate;
			a_movie->CreateObject(&plate, "flash.display.Shape");
			GValue graphics;
			if (!panel.IsDisplayObject() || !plate.IsDisplayObject() || !plate.GetMember("graphics", &graphics)) {
				return std::nullopt;
			}
			panel.SetMember("name", GValue(PANEL_NAME));
			panel.SetMember("mouseEnabled", GValue(false));
			panel.SetMember("mouseChildren", GValue(false));

			auto title = MakeLine(a_movie, a_panel.title, TITLE_SIZE, RED);
			auto count = MakeLine(a_movie, a_panel.count, TITLE_SIZE, RED);
			if (!title || !count) {
				return std::nullopt;
			}
			struct RowLines
			{
				std::optional<Line> name;
				std::optional<Line> level;
			};
			std::vector<RowLines> rows;
			Widths                widths{ title->width, count->width, 0.0, 0.0 };
			for (const auto& row : a_panel.rows) {
				RowLines lines;
				lines.name = MakeLine(a_movie, row.name, ROW_SIZE, RED);
				if (!row.level.empty()) {
					lines.level = MakeLine(a_movie, row.level, ROW_SIZE, RED_SOFT);
				}
				if (lines.name) {
					widths.name = (std::max)(widths.name, lines.name->width);
				}
				if (lines.level) {
					widths.level = (std::max)(widths.level, lines.level->width);
				}
				rows.push_back(std::move(lines));
			}
			std::optional<Line> more;
			if (!a_panel.more.empty()) {
				more = MakeLine(a_movie, a_panel.more, ROW_SIZE, RED_SOFT);
				if (more) {
					widths.name = (std::max)(widths.name, more->width);
				}
			}
			const auto size = SizeOf(a_panel, widths);

			Draw(graphics, "beginFill", { GValue(BACK), GValue(BACK_ALPHA) });
			Draw(graphics, "drawRect", { GValue(0.0), GValue(0.0), GValue(size.width), GValue(size.height) });
			Draw(graphics, "endFill", {});
			Draw(graphics, "beginFill", { GValue(RED), GValue(0.95) });
			Draw(graphics, "drawRect", { GValue(0.0), GValue(0.0), GValue(ACCENT), GValue(size.height) });
			Draw(graphics, "endFill", {});
			if (!a_panel.rows.empty()) {
				Draw(graphics, "beginFill", { GValue(RED), GValue(0.45) });
				Draw(graphics, "drawRect", { GValue(ACCENT + PAD_X), GValue(PAD_Y + HEADER_HEIGHT + 1.0), GValue(size.width - ACCENT - PAD_X * 2.0), GValue(1.0) });
				Draw(graphics, "endFill", {});
			}
			panel.Invoke("addChild", nullptr, &plate, 1);

			const auto left = ACCENT + PAD_X;
			const auto right = size.width - PAD_X;
			PutLine(panel, *title, left, PAD_Y, HEADER_HEIGHT);
			PutLine(panel, *count, right - count->width, PAD_Y, HEADER_HEIGHT);
			for (std::size_t i = 0; i < rows.size(); ++i) {
				if (rows[i].name) {
					PutLine(panel, *rows[i].name, left, RowTop(i), ROW_HEIGHT + 3.0);
				}
				if (rows[i].level) {
					PutLine(panel, *rows[i].level, right - rows[i].level->width, RowTop(i), ROW_HEIGHT + 3.0);
				}
			}
			if (more) {
				PutLine(panel, *more, left, RowTop(rows.size()), ROW_HEIGHT + 3.0);
			}

			const auto frame = a_movie->GetVisibleFrameRect();
			const auto placed = PlaceBeside({ frame.x1, frame.y1, frame.x2, frame.y2 }, size, a_beside);
			panel.SetMember("x", GValue(placed.x));
			panel.SetMember("y", GValue(placed.y));
			panel.SetMember("scaleX", GValue(placed.scale));
			panel.SetMember("scaleY", GValue(placed.scale));
			if (!a_root.Invoke("addChild", nullptr, &panel, 1)) {
				return std::nullopt;
			}
			// Its measures a few times a run, never the names: the widest name as the HUD measured it and as it was
			// given room for, since a list drawn with names cut off is found by those two.
			static int logged = 0;
			const double widestField = widths.name;  // a width in pixels, not anyone's name
			if (logged < 8) {
				++logged;
				REX::INFO("PlayersHud: list drawn, {} rows, {:.0f} x {:.0f} at {:.0f}, {:.0f} (screen {:.0f}, {:.0f} to {:.0f}, {:.0f}), scale {:.2f}, widest name field {:.0f}, level field {:.0f}", a_panel.rows.size(), size.width,
					size.height, placed.x, placed.y, static_cast<double>(frame.x1), static_cast<double>(frame.y1), static_cast<double>(frame.x2), static_cast<double>(frame.y2), placed.scale, widestField, widths.level);
			}
			return panel;
		}
	}

	void Frame()
	{
		const auto now = Clock::now();
		if (now - built < 500ms) {
			return;
		}
		built = now;
		auto panel = Build();
		// Where the chat box is now (its corner and size are the player's, and it sits higher in power armor).
		PlayersHudRules::Beside beside;
		{
			const auto look = ChatSettings::LookOf(Config::Get());
			const auto player = RE::PlayerCharacter::GetSingleton();
			beside.right = look.corner == ChatHudRules::Corner::kTopRight || look.corner == ChatHudRules::Corner::kBottomRight;
			beside.top = look.corner == ChatHudRules::Corner::kTopLeft || look.corner == ChatHudRules::Corner::kTopRight;
			beside.chatWidth = ChatHudRules::Measure(look).width;
			// The same gaps the chat box takes (ChatHudRules::Place), so the two stay level.
			beside.edgeGap = beside.top ? (beside.right ? PlayersHudRules::MARGIN_Y : ChatHudRules::TOP_GAP) : player && Equipment::InPowerArmor(player) ? ChatHudRules::POWER_ARMOR_GAP : ChatHudRules::BOTTOM_GAP;
		}
		std::scoped_lock l{ textLock };
		latest = std::move(panel);
		latestBeside = beside;
	}

	void OnHudAdvance(RE::IMenu* a_hud)
	{
		if (!a_hud || Hud::LoadingScreenUp() || !Hud::IsSettled()) {
			return;
		}
		std::optional<Panel>    panel;
		PlayersHudRules::Beside beside;
		{
			std::scoped_lock l{ textLock };
			panel = latest;
			beside = latestBeside;
		}
		const auto movie = a_hud->uiMovie.get();
		GValue     root;
		if (!movie || !movie->GetVariable(&root, "root") || !root.IsDisplayObject()) {
			return;
		}
		auto shown = FindPanel(root);
		if (!shown) {
			written.reset();  // a rebuilt HUD (after a load) has no panel: draw it again
		}
		if (panel == written && beside == writtenBeside) {
			return;
		}
		// A change (someone joined, left or leveled up, or the chat box moved): the old panel goes and a fresh one is
		// drawn at its new size and place.
		if (shown) {
			root.Invoke("removeChild", nullptr, &*shown, 1);
		}
		written.reset();
		if (!panel || MakePanel(movie, root, *panel, beside)) {
			written = std::move(panel);
			writtenBeside = beside;
		}
	}
}

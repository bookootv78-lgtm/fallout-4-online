#include "game/ChatHud.h"

#include "Config.h"
#include "game/ChatHudRules.h"
#include "game/Hud.h"
#include "game/Online.h"
#include "game/UiKeyNames.h"
#include "net/Session.h"

// Fallout 4 Online: see ChatHud.h. Original code.
namespace ChatHud
{
	namespace
	{
		using GValue = Scaleform::GFx::Value;
		using Clock = std::chrono::steady_clock;
		using namespace std::chrono_literals;
		using ChatHudRules::Panel;

		constexpr const char*   PANEL_NAME = "f4mpChatBox";
		// The players list's colors (PlayersHud), so the two panels look like one set.
		constexpr std::uint32_t RED = 0xFF3B3B;
		constexpr std::uint32_t RED_SOFT = 0xFF8F8F;
		constexpr std::uint32_t WHITE = 0xF2F2F2;
		constexpr std::uint32_t BACK = 0x0A0A0A;
		constexpr double        BACK_ALPHA = 0.55;
		constexpr double        BACK_ALPHA_TYPING = 0.78;  // darker while typing: the line being typed must read on any ground
		constexpr int           FAILURES_TO_GIVE_UP = 5;

		std::mutex                 textLock;
		std::optional<Panel>       latest;   // none = hidden
		std::optional<Panel>       written;  // what the HUD shows (HUD's update only)
		std::optional<ChatHudRules::Typing> typed;  // main thread
		bool                       typedChanged = false;
		std::uint32_t              builtSerial = 0;
		Clock::time_point          built{};
		std::atomic<int>           failures{ 0 };  // draws the HUD refused, in a row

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

		// What the HUD drew last, for clicks (the HUD's update writes, the main thread reads).
		struct Drawn
		{
			std::vector<ChatHudRules::Target> targets;
			PlayersHudRules::Stage            stage;
			PlayersHudRules::Spot             spot;
		};
		std::mutex drawnLock;
		Drawn      drawn;

		void SetDrawn(Drawn a_drawn)
		{
			std::scoped_lock l{ drawnLock };
			drawn = std::move(a_drawn);
		}

		// A block of text and how big the HUD made it: wrapped to the box's width, or (a button, a name being
		// measured) on one line.
		struct Block
		{
			GValue field;
			double width = 0.0;
			double height = 0.0;
		};

		std::optional<Block> MakeBlock(Scaleform::GFx::Movie* a_movie, const std::string& a_text, std::uint32_t a_color, bool a_wrap = true)
		{
			GValue field;
			a_movie->CreateObject(&field, "flash.text.TextField");
			GValue format;
			a_movie->CreateObject(&format, "flash.text.TextFormat");
			if (!field.IsDisplayObject() || !format.IsObject()) {
				return std::nullopt;
			}
			format.SetMember("font", GValue("$MAIN_Font_Bold"));
			format.SetMember("size", GValue(ChatHudRules::TEXT_SIZE));
			format.SetMember("color", GValue(a_color));
			field.SetMember("defaultTextFormat", format);
			field.SetMember("embedFonts", GValue(true));
			field.SetMember("multiline", GValue(a_wrap));
			field.SetMember("wordWrap", GValue(a_wrap));
			if (a_wrap) {
				field.SetMember("width", GValue(ChatHudRules::TEXT_WIDTH));
			}
			field.SetMember("autoSize", GValue("left"));
			field.SetMember("selectable", GValue(false));
			field.SetMember("mouseEnabled", GValue(false));
			field.SetMember("text", GValue(a_text.c_str()));
			GValue                measured;
			std::optional<double> textHeight;
			std::optional<double> textWidth;
			if (field.GetMember("textHeight", &measured) && measured.IsNumber()) {
				textHeight = measured.GetNumber();
			}
			if (field.GetMember("textWidth", &measured) && measured.IsNumber()) {
				textWidth = measured.GetNumber();
			}
			return Block{ field, a_wrap ? ChatHudRules::TEXT_WIDTH : PlayersHudRules::FieldWidth(textWidth, a_text, ChatHudRules::TEXT_SIZE), ChatHudRules::FieldHeight(textHeight, a_text) };
		}

		// A line's name gets its color. A HUD that won't do it leaves it in the text's own: still read.
		void ColorName(Scaleform::GFx::Movie* a_movie, GValue& a_field, const ChatHudRules::Line& a_line)
		{
			GValue format;
			a_movie->CreateObject(&format, "flash.text.TextFormat");
			if (!format.IsObject()) {
				return;
			}
			format.SetMember("color", GValue(a_line.server ? RED_SOFT : RED));
			const std::array<GValue, 3> args{ format, GValue(0.0), GValue(static_cast<double>(ChatHudRules::Utf16Length(a_line.name))) };
			a_field.Invoke("setTextFormat", nullptr, args.data(), args.size());
		}

		// The field's final place and size: fixed, so nothing the HUD does later can clip the text.
		void PutBlock(GValue& a_panel, Block& a_block, double a_x, double a_y)
		{
			a_block.field.SetMember("autoSize", GValue("none"));
			a_block.field.SetMember("width", GValue(a_block.width));
			a_block.field.SetMember("height", GValue(a_block.height));
			a_block.field.SetMember("x", GValue(a_x));
			a_block.field.SetMember("y", GValue(a_y));
			a_panel.Invoke("addChild", nullptr, &a_block.field, 1);
		}

		void Rect(GValue& a_graphics, std::uint32_t a_color, double a_alpha, double a_x, double a_y, double a_width, double a_height)
		{
			Draw(a_graphics, "beginFill", { GValue(a_color), GValue(a_alpha) });
			Draw(a_graphics, "drawRect", { GValue(a_x), GValue(a_y), GValue(a_width), GValue(a_height) });
			Draw(a_graphics, "endFill", {});
		}

		// The whole box, built fresh: a dark plate with a red bar down its left edge; a trade request with its
		// buttons at the top; the talk with each name in red; and while typing a thin rule and the line being typed.
		bool MakePanel(Scaleform::GFx::Movie* a_movie, GValue& a_root, const Panel& a_panel)
		{
			using namespace ChatHudRules;
			GValue panel;
			a_movie->CreateObject(&panel, "flash.display.Sprite");
			GValue plate;
			a_movie->CreateObject(&plate, "flash.display.Shape");
			GValue graphics;
			if (!panel.IsDisplayObject() || !plate.IsDisplayObject() || !plate.GetMember("graphics", &graphics)) {
				return false;
			}
			panel.SetMember("name", GValue(PANEL_NAME));
			panel.SetMember("mouseEnabled", GValue(false));
			panel.SetMember("mouseChildren", GValue(false));

			std::optional<Block> ask;
			std::optional<Block> askHint;
			std::vector<Block>   buttons;
			std::vector<double>  buttonWidths;
			if (a_panel.ask) {
				ask = MakeBlock(a_movie, a_panel.ask->text, WHITE);
				if (!ask) {
					return false;
				}
				for (const auto& label : a_panel.ask->buttons) {
					auto button = MakeBlock(a_movie, label, WHITE, false);
					if (!button) {
						return false;
					}
					buttonWidths.push_back(button->width);
					buttons.push_back(std::move(*button));
				}
				if (!a_panel.ask->hint.empty()) {
					askHint = MakeBlock(a_movie, a_panel.ask->hint, RED_SOFT);
				}
			}
			std::vector<Block>  lines;
			std::vector<double> lineHeights;
			std::vector<double> nameWidths;
			for (const auto& line : a_panel.lines) {
				auto block = MakeBlock(a_movie, line.Whole(), WHITE);
				if (!block) {
					return false;
				}
				ColorName(a_movie, block->field, line);
				// How wide the name is, for a click on it: measured in a field of its own, never shown.
				double nameWidth = 0.0;
				if (line.trade != 0 && a_panel.typing) {
					const auto name = MakeBlock(a_movie, line.name, WHITE, false);
					nameWidth = name ? name->width : PlayersHudRules::FieldWidth(std::nullopt, line.name, TEXT_SIZE);
				}
				nameWidths.push_back(nameWidth);
				lineHeights.push_back(block->height);
				lines.push_back(std::move(*block));
			}
			std::optional<Block> input;
			std::optional<Block> hint;
			if (a_panel.typing) {
				input = MakeBlock(a_movie, a_panel.input, WHITE);
				if (!input) {
					return false;
				}
				if (!a_panel.hint.empty()) {
					hint = MakeBlock(a_movie, a_panel.hint, RED_SOFT);
				}
			}
			const auto askRow = !buttons.empty() ? BUTTON_HEIGHT : askHint ? askHint->height : 0.0;
			const auto layout = LayOut(a_panel, ask ? ask->height : 0.0, askRow, lineHeights, input ? input->height : 0.0, hint ? hint->height : 0.0);
			auto       targets = ButtonTargets(layout.buttonsTop, buttonWidths);

			const auto left = ACCENT + PAD_X;
			Rect(graphics, BACK, a_panel.typing || a_panel.ask ? BACK_ALPHA_TYPING : BACK_ALPHA, 0.0, 0.0, layout.width, layout.height);
			Rect(graphics, RED, 0.95, 0.0, 0.0, ACCENT, layout.height);
			if (layout.askRule) {
				Rect(graphics, RED, 0.45, left, layout.askRuleTop, layout.width - ACCENT - PAD_X * 2.0, 1.0);
			}
			if (layout.rule) {
				Rect(graphics, RED, 0.45, left, layout.ruleTop, layout.width - ACCENT - PAD_X * 2.0, 1.0);
			}
			// The buttons: Accept filled red, the others outlined by a darker plate.
			for (std::size_t i = 0; i < targets.size(); ++i) {
				const auto& target = targets[i];
				Rect(graphics, RED, i == 0 ? 0.80 : 0.30, target.left, target.top, target.right - target.left, target.bottom - target.top);
			}
			panel.Invoke("addChild", nullptr, &plate, 1);
			if (ask) {
				PutBlock(panel, *ask, left, layout.askTop);
			}
			for (std::size_t i = 0; i < buttons.size() && i < targets.size(); ++i) {
				PutBlock(panel, buttons[i], targets[i].left + BUTTON_PAD, targets[i].top + (BUTTON_HEIGHT - buttons[i].height) / 2.0);
			}
			if (askHint && buttons.empty()) {
				PutBlock(panel, *askHint, left, layout.buttonsTop);
			}
			for (std::size_t i = 0; i < lines.size(); ++i) {
				PutBlock(panel, lines[i], left, layout.lineTops[i]);
				if (nameWidths[i] > 0.0) {
					targets.push_back(NameTarget(layout.lineTops[i], nameWidths[i], a_panel.lines[i].trade));
				}
			}
			if (input) {
				PutBlock(panel, *input, left, layout.inputTop);
			}
			if (hint) {
				PutBlock(panel, *hint, left, layout.hintTop);
			}

			const auto                   frame = a_movie->GetVisibleFrameRect();
			const PlayersHudRules::Stage stage{ frame.x1, frame.y1, frame.x2, frame.y2 };
			const auto                   placed = Place(stage, layout);
			panel.SetMember("x", GValue(placed.x));
			panel.SetMember("y", GValue(placed.y));
			panel.SetMember("scaleX", GValue(placed.scale));
			panel.SetMember("scaleY", GValue(placed.scale));
			if (!a_root.Invoke("addChild", nullptr, &panel, 1)) {
				return false;
			}
			SetDrawn({ std::move(targets), stage, placed });
			// Never what was said or typed: only the box's measures.
			static int logged = 0;
			if (logged < 5) {
				++logged;
				REX::INFO("ChatHud: box drawn, {:.0f} x {:.0f} at {:.0f}, {:.0f} (screen {:.0f}, {:.0f} to {:.0f}, {:.0f}), scale {:.2f}, typing {}, request {}", layout.width, layout.height,
					placed.x, placed.y, stage.left, stage.top, stage.right, stage.bottom, placed.scale, a_panel.typing, a_panel.ask.has_value());
			}
			return true;
		}

		bool Cursor()
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count() / 500 % 2 == 0;
		}
	}

	bool Working()
	{
		return failures.load() < FAILURES_TO_GIVE_UP;
	}

	bool Click(double a_u, double a_v)
	{
		ChatHudRules::Hit hit;
		{
			std::scoped_lock l{ drawnLock };
			hit = ChatHudRules::HitTest(drawn.targets, drawn.stage, drawn.spot, a_u, a_v);
		}
		const auto asked = Online::Asked();
		switch (hit.click) {
		case ChatHudRules::Click::kTrade:
			Online::RequestTrade(hit.player);
			break;
		case ChatHudRules::Click::kAccept:
			if (asked) {
				Online::AnswerAsked(true);
				return true;
			}
			break;
		case ChatHudRules::Click::kDecline:
			Online::AnswerAsked(false);
			break;
		case ChatHudRules::Click::kBlock:
			if (asked) {
				Online::BlockTrades(asked->second);
			}
			break;
		case ChatHudRules::Click::kNone:
			return false;
		}
		RE::UIUtils::PlayMenuSound("UIMenuOK");
		return false;
	}

	void SetTyping(const std::optional<ChatHudRules::Typing>& a_typed)
	{
		if (typed != a_typed) {
			typed = a_typed;
			typedChanged = true;
		}
	}

	void Frame()
	{
		// At once for a new line or a key typed, else four times a second: lines run out of time and the cursor blinks.
		const auto now = Clock::now();
		const auto serial = Online::Serial();
		if (!std::exchange(typedChanged, false) && serial == builtSerial && now - built < 250ms) {
			return;
		}
		built = now;
		builtSerial = serial;
		std::optional<Panel> panel;
		if (Working() && Session::GetStatus().link == Session::Status::Link::kJoined) {
			std::vector<ChatHudRules::Entry> entries;
			for (auto& entry : Online::ChatEntries()) {
				entries.push_back({ std::move(entry.who), std::move(entry.text), entry.server, entry.age, entry.player, entry.self });
			}
			const auto asked = Online::Asked();
			panel = ChatHudRules::BuildTyping(entries, typed, Cursor(), asked ? Online::PlayerName(asked->second) : std::string{}, UiKeyNames::Display(Config::Get().keyChat));
		}
		std::scoped_lock l{ textLock };
		latest = std::move(panel);
	}

	void OnHudAdvance(RE::IMenu* a_hud)
	{
		if (!a_hud || Hud::LoadingScreenUp() || !Hud::IsSettled()) {
			return;
		}
		std::optional<Panel> panel;
		{
			std::scoped_lock l{ textLock };
			panel = latest;
		}
		const auto movie = a_hud->uiMovie.get();
		GValue     root;
		if (!movie || !movie->GetVariable(&root, "root") || !root.IsDisplayObject()) {
			return;
		}
		auto shown = FindPanel(root);
		if (!shown) {
			written.reset();  // a rebuilt HUD (after a load) has no box: draw it again
		}
		if (panel == written) {
			return;
		}
		// A change (a line came or ran out of time, a key was typed): the old box goes and a fresh one is drawn.
		if (shown) {
			root.Invoke("removeChild", nullptr, &*shown, 1);
		}
		written.reset();
		SetDrawn({});  // nothing to click until the next box is up
		if (!panel) {
			return;
		}
		if (MakePanel(movie, root, *panel)) {
			failures = 0;
			written = std::move(panel);
		} else if (++failures == FAILURES_TO_GIVE_UP) {
			REX::WARN("ChatHud: the HUD would not draw the chat box; chat goes to the HUD's messages and the menu's dialog instead");
		}
	}
}

#include "game/ChatHud.h"

#include "game/ChatHudRules.h"
#include "game/Hud.h"
#include "game/Online.h"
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
		std::optional<std::string> typed;    // main thread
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

		// A block of text, wrapped to the box's width, and how tall the HUD made it.
		struct Block
		{
			GValue field;
			double height = 0.0;
		};

		std::optional<Block> MakeBlock(Scaleform::GFx::Movie* a_movie, const std::string& a_text, std::uint32_t a_color)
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
			field.SetMember("multiline", GValue(true));
			field.SetMember("wordWrap", GValue(true));
			field.SetMember("width", GValue(ChatHudRules::TEXT_WIDTH));
			field.SetMember("autoSize", GValue("left"));
			field.SetMember("selectable", GValue(false));
			field.SetMember("mouseEnabled", GValue(false));
			field.SetMember("text", GValue(a_text.c_str()));
			GValue                measured;
			std::optional<double> textHeight;
			if (field.GetMember("textHeight", &measured) && measured.IsNumber()) {
				textHeight = measured.GetNumber();
			}
			return Block{ field, ChatHudRules::FieldHeight(textHeight, a_text) };
		}

		// The names in the talk get their color. A HUD that won't do it leaves them in the text's own: still read.
		void ColorNames(Scaleform::GFx::Movie* a_movie, GValue& a_field, const std::vector<ChatHudRules::NameSpan>& a_names)
		{
			for (const auto& name : a_names) {
				GValue format;
				a_movie->CreateObject(&format, "flash.text.TextFormat");
				if (!format.IsObject()) {
					return;
				}
				format.SetMember("color", GValue(name.server ? RED_SOFT : RED));
				const std::array<GValue, 3> args{ format, GValue(static_cast<double>(name.begin)), GValue(static_cast<double>(name.end)) };
				a_field.Invoke("setTextFormat", nullptr, args.data(), args.size());
			}
		}

		// The field's final place and size: fixed, so nothing the HUD does later can clip the text.
		void PutBlock(GValue& a_panel, Block& a_block, double a_y)
		{
			a_block.field.SetMember("autoSize", GValue("none"));
			a_block.field.SetMember("width", GValue(ChatHudRules::TEXT_WIDTH));
			a_block.field.SetMember("height", GValue(a_block.height));
			a_block.field.SetMember("x", GValue(ChatHudRules::ACCENT + ChatHudRules::PAD_X));
			a_block.field.SetMember("y", GValue(a_y));
			a_panel.Invoke("addChild", nullptr, &a_block.field, 1);
		}

		// The whole box, built fresh: a dark plate with a red bar down its left edge, the talk with each name in red,
		// and while typing a thin rule and the line being typed under it.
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

			std::optional<Block> log;
			std::optional<Block> input;
			std::optional<Block> hint;
			if (!a_panel.log.empty()) {
				log = MakeBlock(a_movie, a_panel.log, WHITE);
				if (!log) {
					return false;
				}
				ColorNames(a_movie, log->field, a_panel.names);
			}
			if (a_panel.typing) {
				input = MakeBlock(a_movie, a_panel.input, WHITE);
				if (!input) {
					return false;
				}
				if (!a_panel.hint.empty()) {
					hint = MakeBlock(a_movie, a_panel.hint, RED_SOFT);
				}
			}
			const auto layout = LayOut(a_panel, log ? log->height : 0.0, input ? input->height : 0.0, hint ? hint->height : 0.0);

			Draw(graphics, "beginFill", { GValue(BACK), GValue(a_panel.typing ? BACK_ALPHA_TYPING : BACK_ALPHA) });
			Draw(graphics, "drawRect", { GValue(0.0), GValue(0.0), GValue(layout.width), GValue(layout.height) });
			Draw(graphics, "endFill", {});
			Draw(graphics, "beginFill", { GValue(RED), GValue(0.95) });
			Draw(graphics, "drawRect", { GValue(0.0), GValue(0.0), GValue(ACCENT), GValue(layout.height) });
			Draw(graphics, "endFill", {});
			if (layout.rule) {
				Draw(graphics, "beginFill", { GValue(RED), GValue(0.45) });
				Draw(graphics, "drawRect", { GValue(ACCENT + PAD_X), GValue(layout.ruleTop), GValue(layout.width - ACCENT - PAD_X * 2.0), GValue(1.0) });
				Draw(graphics, "endFill", {});
			}
			panel.Invoke("addChild", nullptr, &plate, 1);
			if (log) {
				PutBlock(panel, *log, layout.logTop);
			}
			if (input) {
				PutBlock(panel, *input, layout.inputTop);
			}
			if (hint) {
				PutBlock(panel, *hint, layout.hintTop);
			}

			const auto frame = a_movie->GetVisibleFrameRect();
			const auto placed = Place({ frame.x1, frame.y1, frame.x2, frame.y2 }, layout);
			panel.SetMember("x", GValue(placed.x));
			panel.SetMember("y", GValue(placed.y));
			panel.SetMember("scaleX", GValue(placed.scale));
			panel.SetMember("scaleY", GValue(placed.scale));
			if (!a_root.Invoke("addChild", nullptr, &panel, 1)) {
				return false;
			}
			// Never what was said or typed: only the box's measures.
			static int logged = 0;
			if (logged < 5) {
				++logged;
				REX::INFO("ChatHud: box drawn, {:.0f} x {:.0f} at {:.0f}, {:.0f} (screen {:.0f}, {:.0f} to {:.0f}, {:.0f}), scale {:.2f}, typing {}", layout.width, layout.height, placed.x,
					placed.y, static_cast<double>(frame.x1), static_cast<double>(frame.y1), static_cast<double>(frame.x2), static_cast<double>(frame.y2), placed.scale, a_panel.typing);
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

	void SetTyping(const std::optional<std::string>& a_typed)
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
				entries.push_back({ std::move(entry.who), std::move(entry.text), entry.server, entry.age });
			}
			panel = ChatHudRules::Build(entries, typed, Cursor());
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

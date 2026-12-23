#include "game/ChatWheel.h"

#include "Config.h"
#include "game/ChatHudRules.h"
#include "game/ChatWheelRules.h"
#include "game/Hotkeys.h"
#include "game/Hud.h"
#include "game/Online.h"
#include "game/OpenMenus.h"
#include "game/PlayersHudRules.h"
#include "game/UiPanel.h"
#include "net/Session.h"

// Fallout 4 Online: see ChatWheel.h. Original code.
namespace ChatWheel
{
	namespace
	{
		using GValue = Scaleform::GFx::Value;
		using Clock = std::chrono::steady_clock;
		using namespace std::chrono_literals;
		using ChatWheelRules::Wheel;

		constexpr const char*   PANEL_NAME = "f4mpChatWheel";
		constexpr std::uint32_t RED = 0xFF3B3B;
		constexpr std::uint32_t LIT = 0xFFFFFF;
		constexpr std::uint32_t BACK = 0x0A0A0A;
		constexpr double        TEXT_SIZE = 18.0;
		constexpr double        TITLE_SIZE = 16.0;
		constexpr double        PAD_X = 10.0;
		constexpr double        PAD_Y = 5.0;

		// XINPUT_STATE, as the game's own XInput library fills it.
		struct PadState
		{
			std::uint32_t packet = 0;
			std::uint16_t buttons = 0;
			std::uint8_t  leftTrigger = 0;
			std::uint8_t  rightTrigger = 0;
			std::int16_t  leftX = 0;
			std::int16_t  leftY = 0;
			std::int16_t  rightX = 0;
			std::int16_t  rightY = 0;
		};
		static_assert(sizeof(PadState) == 16);
		using GetState = std::uint32_t(__stdcall*)(std::uint32_t, PadState*);

		GetState                 getState = nullptr;
		bool                     looked = false;
		Clock::time_point        padTried{};
		bool                     padThere = false;
		ChatWheelRules::Hold     hold;
		std::atomic<bool>        mouse{ false };

		std::mutex           wheelLock;
		std::optional<Wheel> latest;   // none = hidden
		std::optional<Wheel> written;  // what the HUD shows (HUD's update only)
		// Where the wheel's middle was drawn, as fractions of the screen, and how many of the screen's widths a stage
		// unit is: what a click is measured against.
		std::atomic<double> unitsWide{ 1280.0 };
		std::atomic<double> unitsHigh{ 720.0 };

		// The first controller, read from the library the game itself loaded (no library: no controller's wheel). One
		// that is not plugged in is asked for again only once a second: asking is slow while there is none.
		ChatWheelRules::Pad ReadPad(Clock::time_point a_now)
		{
			if (!looked) {
				looked = true;
				for (const wchar_t* name : { L"XINPUT1_3.dll", L"XINPUT1_4.dll", L"XINPUT9_1_0.dll" }) {
					if (const auto library = REX::W32::GetModuleHandleW(name)) {
						getState = reinterpret_cast<GetState>(REX::W32::GetProcAddress(library, "XInputGetState"));
						if (getState) {
							break;
						}
					}
				}
				REX::INFO("ChatWheel: the controller is {}", getState ? "read from the game's XInput library" : "not read: the game loaded no XInput library");
			}
			if (!getState || (!padThere && a_now - padTried < 1s)) {
				return {};
			}
			padTried = a_now;
			PadState state;
			padThere = getState(0, &state) == 0;
			return padThere ? ChatWheelRules::Pad{ true, state.buttons, state.rightX, state.rightY } : ChatWheelRules::Pad{};
		}

		Wheel Build(std::optional<std::size_t> a_pointed, bool a_mouse)
		{
			Wheel wheel;
			wheel.title = Text::Get("chat.quick_title");
			for (std::size_t i = 0; i < ChatWheelRules::SLOTS; ++i) {
				wheel.lines.push_back(ChatHudRules::QuickLine(i));
			}
			wheel.pointed = a_pointed;
			wheel.hint = Text::Get(a_mouse ? "chat.wheel_mouse" : "chat.wheel_pad");
			return wheel;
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

		// A line of text on a dark plate, its middle at (a_x, a_y) of the panel.
		bool PutLabel(Scaleform::GFx::Movie* a_movie, GValue& a_panel, const std::string& a_text, double a_size, std::uint32_t a_color, double a_x, double a_y, bool a_plate)
		{
			GValue field;
			a_movie->CreateObject(&field, "flash.text.TextField");
			GValue format;
			a_movie->CreateObject(&format, "flash.text.TextFormat");
			if (!field.IsDisplayObject() || !format.IsObject()) {
				return false;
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
			const auto width = PlayersHudRules::FieldWidth(textWidth, a_text, a_size);
			const auto height = a_size + 8.0;
			if (a_plate) {
				GValue plate;
				a_movie->CreateObject(&plate, "flash.display.Shape");
				GValue graphics;
				if (!plate.IsDisplayObject() || !plate.GetMember("graphics", &graphics)) {
					return false;
				}
				Draw(graphics, "beginFill", { GValue(BACK), GValue(0.7) });
				Draw(graphics, "drawRoundRect", { GValue(a_x - width / 2.0 - PAD_X), GValue(a_y - height / 2.0 - PAD_Y), GValue(width + PAD_X * 2.0), GValue(height + PAD_Y * 2.0), GValue(8.0), GValue(8.0) });
				Draw(graphics, "endFill", {});
				if (a_color == LIT) {
					// The line pointed at: a red edge around its plate.
					Draw(graphics, "lineStyle", { GValue(2.0), GValue(RED), GValue(1.0) });
					Draw(graphics, "drawRoundRect", { GValue(a_x - width / 2.0 - PAD_X), GValue(a_y - height / 2.0 - PAD_Y), GValue(width + PAD_X * 2.0), GValue(height + PAD_Y * 2.0), GValue(8.0), GValue(8.0) });
				}
				a_panel.Invoke("addChild", nullptr, &plate, 1);
			}
			field.SetMember("autoSize", GValue("none"));
			field.SetMember("width", GValue(width));
			field.SetMember("height", GValue(height));
			field.SetMember("x", GValue(a_x - width / 2.0));
			field.SetMember("y", GValue(a_y - height / 2.0));
			a_panel.Invoke("addChild", nullptr, &field, 1);
			return true;
		}

		bool MakePanel(Scaleform::GFx::Movie* a_movie, GValue& a_root, const Wheel& a_wheel)
		{
			GValue panel;
			a_movie->CreateObject(&panel, "flash.display.Sprite");
			if (!panel.IsDisplayObject()) {
				return false;
			}
			panel.SetMember("name", GValue(PANEL_NAME));
			panel.SetMember("mouseEnabled", GValue(false));
			panel.SetMember("mouseChildren", GValue(false));
			if (!PutLabel(a_movie, panel, a_wheel.title, TITLE_SIZE, RED, 0.0, -12.0, false) || (!a_wheel.hint.empty() && !PutLabel(a_movie, panel, a_wheel.hint, TITLE_SIZE - 3.0, RED, 0.0, 12.0, false))) {
				return false;
			}
			for (std::size_t i = 0; i < a_wheel.lines.size() && i < ChatWheelRules::SLOTS; ++i) {
				const auto [x, y] = ChatWheelRules::Middle(i);
				if (!PutLabel(a_movie, panel, a_wheel.lines[i], TEXT_SIZE, a_wheel.pointed == i ? LIT : RED, x, y, true)) {
					return false;
				}
			}
			// In the middle of the part of the stage that is on the screen.
			const auto frame = a_movie->GetVisibleFrameRect();
			const auto wide = static_cast<double>(frame.x2) - frame.x1;
			const auto high = static_cast<double>(frame.y2) - frame.y1;
			if (wide >= 100.0 && high >= 100.0) {
				unitsWide = wide;
				unitsHigh = high;
			}
			panel.SetMember("x", GValue(frame.x1 + wide / 2.0));
			panel.SetMember("y", GValue(frame.y1 + high / 2.0));
			return a_root.Invoke("addChild", nullptr, &panel, 1);
		}
	}

	void SetMouse(bool a_open)
	{
		mouse = a_open;
	}

	bool MouseOpen()
	{
		return mouse.load();
	}

	void Click(double a_u, double a_v)
	{
		if (!mouse.exchange(false)) {
			return;
		}
		const auto clicked = ChatWheelRules::ClickAt((a_u - 0.5) * unitsWide.load(), (a_v - 0.5) * unitsHigh.load());
		if (const auto line = clicked.say ? ChatHudRules::QuickLine(*clicked.say) : std::string{}; !line.empty()) {
			Online::SendChat(line);
		}
	}

	void Frame()
	{
		const auto now = Clock::now();
		const auto buttons = static_cast<std::uint16_t>(Config::Get().padChatButtons & 0xFFFF);
		const bool joined = Session::GetStatus().link == Session::Status::Link::kJoined;
		// The controller's wheel: in play only. A menu of the game's or ours has the controller to itself.
		const bool play = joined && Hotkeys::GameInFront() && !UiPanel::Showing() && !Hud::LoadingScreenUp() && OpenMenus::MainMenus() == 0 &&
						  !OpenMenus::AnyOpen({ OpenMenus::Menu::kConsole, OpenMenus::Menu::kMultiplayer, OpenMenus::Menu::kPipboy, OpenMenus::Menu::kPause });
		const auto step = hold.Update(buttons != 0 && joined ? ReadPad(now) : ChatWheelRules::Pad{}, buttons, play);
		if (const auto line = step.say ? ChatHudRules::QuickLine(*step.say) : std::string{}; !line.empty()) {
			Online::SendChat(line);
		}
		if (!joined) {
			mouse = false;
		}
		std::optional<Wheel> wheel;
		if (step.open) {
			wheel = Build(step.pointed, false);
		} else if (mouse.load()) {
			wheel = Build(std::nullopt, true);
		}
		std::scoped_lock l{ wheelLock };
		latest = std::move(wheel);
	}

	void OnHudAdvance(RE::IMenu* a_hud)
	{
		if (!a_hud || Hud::LoadingScreenUp() || !Hud::IsSettled()) {
			return;
		}
		std::optional<Wheel> wheel;
		{
			std::scoped_lock l{ wheelLock };
			wheel = latest;
		}
		const auto movie = a_hud->uiMovie.get();
		GValue     root;
		if (!movie || !movie->GetVariable(&root, "root") || !root.IsDisplayObject()) {
			return;
		}
		auto shown = FindPanel(root);
		if (!shown) {
			written.reset();  // a rebuilt HUD (after a load) has no panel
		}
		if (wheel == written) {
			return;
		}
		if (shown) {
			root.Invoke("removeChild", nullptr, &*shown, 1);
		}
		written.reset();
		if (!wheel || MakePanel(movie, root, *wheel)) {
			written = std::move(wheel);
		}
	}
}

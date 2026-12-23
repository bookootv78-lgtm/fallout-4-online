#include "game/ChatHud.h"

#include "Config.h"
#include "game/ChatHudRules.h"
#include "game/ChatNotices.h"
#include "game/ChatSettings.h"
#include "game/ChatWheel.h"
#include "game/ClickWatch.h"
#include "game/Downed.h"
#include "game/Equipment.h"
#include "game/Hud.h"
#include "game/Online.h"
#include "game/OpenMenus.h"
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
		// With the players list's red (ChatHudRules::RED) the two panels look like one set; bChatHudColor takes the HUD's.
		constexpr std::uint32_t WHITE = 0xF2F2F2;
		constexpr std::uint32_t GREY = 0xA8A8A8;  // a line's time
		constexpr std::uint32_t BACK = 0x0A0A0A;
		constexpr int           FAILURES_TO_GIVE_UP = 5;

		std::mutex                 textLock;
		std::optional<Panel>       latest;   // none = hidden
		std::optional<Panel>       written;  // what the HUD shows (HUD's update only)
		std::optional<ChatHudRules::Typing> typed;  // main thread
		bool                       typedChanged = false;
		std::uint32_t              builtSerial = 0;
		Clock::time_point          built{};
		std::atomic<int>           failures{ 0 };  // draws the HUD refused, in a row
		bool                       hidden = false;      // the player hid the talk; main thread
		bool                       animating = false;   // a line is fading or sliding: looked at more often; main thread
		bool                       lookChanged = false; // main thread
		Clock::time_point          hiddenAt{};          // when the talk was hidden; main thread
		ChatNotices::Sounds        sounds;              // main thread
		std::optional<Clock::time_point> joinedAt;      // since when we are in the session, for the one-time tip; main thread
		constexpr auto             TIP_AFTER = 8s;      // into the session: the welcome lines have had their moment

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
			double                            width = 0.0;
			double                            height = 0.0;
		};
		std::mutex drawnLock;
		Drawn      drawn;
		bool       dragging = false;  // the box was pressed where nothing is to click; main thread
		// What a right click opened over the talk: a player's menu (menuPlayer's) or the ready lines.
		enum class Menu : std::uint8_t { kNone, kName, kQuick, kHelp };
		std::atomic<std::uint32_t> helpPage{ 0 };
		Clock::time_point          helpAt{};  // when /help was typed: the panel goes after HELP_SHOWN if the box is not opened
		constexpr auto             HELP_SHOWN = std::chrono::seconds(30);
		std::atomic<Menu>          menu{ Menu::kNone };
		std::atomic<std::uint32_t> menuPlayer{ 0 };
		std::atomic<std::uint32_t> menuLine{ 0 };  // the number of the line whose name opened it
		std::atomic<ChatChannels::Channel> tab{ ChatChannels::Channel::kAll };  // the open tab: kept while the game runs
		std::optional<std::string>         prefill;  // what a click wants typed ("/w amy "); main thread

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

		std::optional<Block> MakeBlock(Scaleform::GFx::Movie* a_movie, const ChatHudRules::Measures& a_measures, const std::string& a_text, std::uint32_t a_color, bool a_wrap = true)
		{
			GValue field;
			a_movie->CreateObject(&field, "flash.text.TextField");
			GValue format;
			a_movie->CreateObject(&format, "flash.text.TextFormat");
			if (!field.IsDisplayObject() || !format.IsObject()) {
				return std::nullopt;
			}
			format.SetMember("font", GValue("$MAIN_Font_Bold"));
			format.SetMember("size", GValue(a_measures.textSize));
			format.SetMember("color", GValue(a_color));
			field.SetMember("defaultTextFormat", format);
			field.SetMember("embedFonts", GValue(true));
			field.SetMember("multiline", GValue(a_wrap));
			field.SetMember("wordWrap", GValue(a_wrap));
			if (a_wrap) {
				field.SetMember("width", GValue(a_measures.textWidth));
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
			return Block{ field, a_wrap ? a_measures.textWidth : PlayersHudRules::FieldWidth(textWidth, a_text, a_measures.textSize), ChatHudRules::FieldHeight(textHeight, a_text, a_measures) };
		}

		// Part of a field's text gets a color of its own. A HUD that won't do it leaves it in the text's own: still read.
		void ColorPart(Scaleform::GFx::Movie* a_movie, GValue& a_field, std::uint32_t a_color, std::size_t a_from, std::size_t a_to)
		{
			GValue format;
			a_movie->CreateObject(&format, "flash.text.TextFormat");
			if (!format.IsObject() || a_to <= a_from) {
				return;
			}
			format.SetMember("color", GValue(a_color));
			const std::array<GValue, 3> args{ format, GValue(static_cast<double>(a_from)), GValue(static_cast<double>(a_to)) };
			a_field.Invoke("setTextFormat", nullptr, args.data(), args.size());
		}

		// A line's time in grey and its name in the box's color.
		void ColorLine(Scaleform::GFx::Movie* a_movie, GValue& a_field, const ChatHudRules::Line& a_line, std::uint32_t a_accent)
		{
			const auto before = ChatHudRules::Utf16Length(a_line.Before());
			ColorPart(a_movie, a_field, GREY, 0, before);
			// The name in the box's color, or its channel's; a whisper and the server's word are their color all through.
			const auto color = a_line.color != 0 ? a_line.color : a_line.server ? ChatHudRules::Soften(a_accent) : a_accent;
			ColorPart(a_movie, a_field, color, before, a_line.whole ? ChatHudRules::Utf16Length(a_line.Whole()) : before + ChatHudRules::Utf16Length(a_line.name));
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
			const auto          measures = Measure(a_panel.look);
			const std::uint32_t RED = a_panel.look.accent;  // the box's color: red, or the HUD's own
			const std::uint32_t RED_SOFT = Soften(RED);
			const auto          MakeBlock = [&](Scaleform::GFx::Movie* a_into, const std::string& a_text, std::uint32_t a_color, bool a_wrap = true) {
				return ChatHud::MakeBlock(a_into, measures, a_text, a_color, a_wrap);
			};

			// The tabs along the top (the open box only).
			std::vector<Block>  tabs;
			std::vector<double> tabWidths;
			for (const auto& label : a_panel.tabs) {
				auto block = MakeBlock(a_movie, label, WHITE, false);
				if (!block) {
					return false;
				}
				tabWidths.push_back(block->width);
				tabs.push_back(std::move(*block));
			}
			const std::vector<ChatHudRules::Click> tabClicks(tabs.size(), ChatHudRules::Click::kTab);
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
				ColorLine(a_movie, block->field, line, RED);
				if (line.alpha < 1.0) {
					block->field.SetMember("alpha", GValue(line.alpha));
				}
				// How wide the name is (with the time before it), for a click on it: measured in a field of its own, never shown.
				double nameWidth = 0.0;
				if (line.trade != 0 && a_panel.typing) {
					const auto shown = line.Before() + line.name;
					const auto name = MakeBlock(a_movie, shown, WHITE, false);
					nameWidth = name ? name->width : PlayersHudRules::FieldWidth(std::nullopt, shown, measures.textSize);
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
			std::optional<Block> badge;
			if (!a_panel.badge.empty()) {
				badge = MakeBlock(a_movie, a_panel.badge, RED_SOFT);
			}
			const std::vector<ChatHudRules::Click> noClicks;  // spelled out: Click alone is this file's own function
			const auto&              clicks = a_panel.ask ? a_panel.ask->clicks : noClicks;
			const auto               askRow = !buttons.empty() ? ButtonsHeight(buttonWidths, clicks, measures.width) : askHint ? askHint->height : 0.0;
			const auto layout = LayOut(a_panel, ask ? ask->height : 0.0, askRow, lineHeights, input ? input->height : 0.0, hint ? hint->height : 0.0, badge ? badge->height : 0.0,
				tabs.empty() ? 0.0 : ButtonsHeight(tabWidths, tabClicks, measures.width));
			auto       targets = ButtonTargets(layout.buttonsTop, buttonWidths, clicks, a_panel.ask ? a_panel.ask->player : 0, measures.width);
			const auto tabTargets = tabs.empty() ? std::vector<Target>{} : ButtonTargets(layout.tabsTop, tabWidths, tabClicks, 0, measures.width);

			const auto left = ACCENT + PAD_X;
			if (a_panel.plate > 0.0) {
				Rect(graphics, BACK, a_panel.plate, 0.0, 0.0, layout.width, layout.height);
			}
			if (a_panel.flash) {
				Rect(graphics, ChannelColor(ChatChannels::Channel::kWhisper), 1.0, 0.0, 0.0, ACCENT * 2.5, layout.height);  // a whisper just came
			} else if (!a_panel.bare) {
				Rect(graphics, RED, 0.95, 0.0, 0.0, ACCENT, layout.height);
			}
			// The tabs: the open one filled, the others a darker plate.
			for (std::size_t i = 0; i < tabTargets.size(); ++i) {
				const auto& target = tabTargets[i];
				Rect(graphics, RED, i == a_panel.tab ? 0.80 : 0.22, target.left, target.top, target.right - target.left, target.bottom - target.top);
			}
			if (layout.askRule) {
				Rect(graphics, RED, 0.45, left, layout.askRuleTop, layout.width - ACCENT - PAD_X * 2.0, 1.0);
			}
			if (layout.rule) {
				Rect(graphics, RED, 0.45, left, layout.ruleTop, layout.width - ACCENT - PAD_X * 2.0, 1.0);
			}
			// A line that names us: a band of the box's color behind it.
			for (std::size_t i = 0; i < a_panel.lines.size(); ++i) {
				if (a_panel.lines[i].mention) {
					Rect(graphics, RED, 0.22 * a_panel.lines[i].alpha, ACCENT, layout.lineTops[i], layout.width - ACCENT, lineHeights[i]);
				}
			}
			// The buttons: the first (Accept, Trade) filled red, the others outlined by a darker plate.
			for (std::size_t i = 0; i < targets.size(); ++i) {
				const auto& target = targets[i];
				Rect(graphics, RED, i == 0 ? 0.80 : 0.30, target.left, target.top, target.right - target.left, target.bottom - target.top);
			}
			panel.Invoke("addChild", nullptr, &plate, 1);
			for (std::size_t i = 0; i < tabs.size() && i < tabTargets.size(); ++i) {
				PutBlock(panel, tabs[i], tabTargets[i].left + BUTTON_PAD, tabTargets[i].top + (BUTTON_HEIGHT - tabs[i].height) / 2.0);
				targets.push_back(tabTargets[i]);
			}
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
				PutBlock(panel, lines[i], left - a_panel.lines[i].shift, layout.lineTops[i]);
				if (nameWidths[i] > 0.0) {
					targets.push_back(NameTarget(layout.lineTops[i], nameWidths[i], a_panel.lines[i].trade, measures.rowHeight, a_panel.lines[i].key));
				}
			}
			if (input) {
				PutBlock(panel, *input, left, layout.inputTop);
			}
			if (hint) {
				PutBlock(panel, *hint, left, layout.hintTop);
			}
			if (badge) {
				PutBlock(panel, *badge, left, layout.badgeTop);
			}

			const auto                   frame = a_movie->GetVisibleFrameRect();
			const PlayersHudRules::Stage stage{ frame.x1, frame.y1, frame.x2, frame.y2 };
			const auto                   placed = Place(stage, layout);
			panel.SetMember("x", GValue(placed.x));
			panel.SetMember("y", GValue(placed.y));
			panel.SetMember("scaleX", GValue(placed.scale));
			panel.SetMember("scaleY", GValue(placed.scale));
			if (a_panel.alpha < 1.0) {
				panel.SetMember("alpha", GValue(a_panel.alpha));
			}
			if (!a_root.Invoke("addChild", nullptr, &panel, 1)) {
				return false;
			}
			SetDrawn({ std::move(targets), stage, placed, layout.width, layout.height });
			// Never what was said or typed: only the box's measures.
			// The first draws, and after them each time the box opens or closes for typing (at most 40 lines a run): a
			// box the log says was drawn and a player says was not there is found by these numbers.
			static int  logged = 0;
			static bool wasTyping = false;
			if (logged < 5 || (a_panel.typing != wasTyping && logged < 40)) {
				++logged;
				wasTyping = a_panel.typing;
				REX::INFO("ChatHud: box drawn, {:.0f} x {:.0f} at {:.0f}, {:.0f} (screen {:.0f}, {:.0f} to {:.0f}, {:.0f}), scale {:.2f}, typing {}, request {}, {} line(s), plate {:.2f}, alpha {:.2f}, bare {}", layout.width, layout.height,
					placed.x, placed.y, stage.left, stage.top, stage.right, stage.bottom, placed.scale, a_panel.typing, a_panel.ask.has_value(), a_panel.lines.size(), a_panel.plate, a_panel.alpha, a_panel.bare);
			}
			return true;
		}

		bool Cursor()
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count() / 500 % 2 == 0;
		}

		// The game's HUD color, or the power armor HUD's: the player's own choice in the game's display settings.
		// None where the game's settings can't be found (the box stays red).
		std::optional<std::uint32_t> HudColor(bool a_powerArmor)
		{
			const auto prefs = RE::INIPrefSettingCollection::GetSingleton();
			const auto find = [&](const char* a_name) {
				const auto inPrefs = prefs ? prefs->GetSetting(a_name) : nullptr;
				return inPrefs ? inPrefs : RE::GetINISetting(a_name);
			};
			std::uint32_t color = 0;
			if (a_powerArmor) {
				for (const auto name : { "fPAEffectColorR:Pipboy", "fPAEffectColorG:Pipboy", "fPAEffectColorB:Pipboy" }) {
					const auto setting = find(name);
					if (!setting || setting->GetType() != RE::Setting::SETTING_TYPE::kFloat) {
						return std::nullopt;
					}
					color = color << 8 | static_cast<std::uint32_t>(std::clamp(setting->GetFloat(), 0.0F, 1.0F) * 255.0F);
				}
				return color;
			}
			for (const auto name : { "iHUDColorR:Interface", "iHUDColorG:Interface", "iHUDColorB:Interface" }) {
				const auto setting = find(name);
				if (!setting || setting->GetType() != RE::Setting::SETTING_TYPE::kInt) {
					return std::nullopt;
				}
				color = color << 8 | static_cast<std::uint32_t>(std::clamp(setting->GetInt(), 0, 255));
			}
			return color;
		}

		// When a line came, by the player's own clock: "14:05".
		std::string Stamp(double a_age)
		{
			const auto at = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now() - std::chrono::seconds{ std::llround(a_age) });
			std::tm    local{};
			if (localtime_s(&local, &at) != 0) {
				return {};
			}
			return std::format("{:02}:{:02}", local.tm_hour, local.tm_min);
		}

		// A setting changed: kept in the ini for next time, and the box drawn again.
		void Keep(const std::pair<std::string, std::string>& a_write)
		{
			Config::Write(a_write.first, a_write.second);
			lookChanged = true;
		}
	}

	bool Command(const std::string& a_line)
	{
		const auto result = ChatSettings::Command(a_line, Config::Mutable());
		if (!result.handled) {
			return false;
		}
		for (const auto& write : result.writes) {
			Keep(write);
		}
		if (result.hide) {
			hidden = *result.hide;
			hiddenAt = Clock::now();
			lookChanged = true;
		}
		if (!result.say.empty()) {
			Online::Note(result.say);
		}
		return true;
	}

	void ShowHelp()
	{
		helpPage = 0;
		helpAt = Clock::now();
		menu = Menu::kHelp;
		ChatWheel::SetMouse(false);
		lookChanged = true;
	}

	void ToggleHidden()
	{
		hidden = !hidden;
		hiddenAt = Clock::now();
		lookChanged = true;
		Online::Note(Text::Get(hidden ? "chat.hidden" : "chat.shown"));
	}

	bool Working()
	{
		return failures.load() < FAILURES_TO_GIVE_UP;
	}

	bool Click(double a_u, double a_v)
	{
		// The quick-chat wheel is open: the click is its own (a line said, or the wheel put away).
		if (menu.load() == Menu::kQuick) {
			menu = Menu::kNone;
			lookChanged = true;
			ChatWheel::Click(a_u, a_v);
			return false;
		}
		ChatHudRules::Hit hit;
		{
			std::scoped_lock l{ drawnLock };
			hit = ChatHudRules::HitTest(drawn.targets, drawn.stage, drawn.spot, a_u, a_v);
		}
		const auto asked = Online::Asked();
		// Any click answers an open menu, or closes it.
		if (menu.exchange(Menu::kNone) != Menu::kNone) {
			lookChanged = true;
		}
		switch (hit.click) {
		case ChatHudRules::Click::kTrade:
			Online::RequestTrade(hit.player);
			break;
		case ChatHudRules::Click::kInvite:
			Online::SendChat(std::format("!party invite {}", hit.player));
			break;
		case ChatHudRules::Click::kMute:
			if (const auto name = Online::PlayerName(hit.player); !name.empty()) {
				Online::SendChat("/mute " + name);
			}
			break;
		case ChatHudRules::Click::kBlockTrades:
			Online::BlockTrades(hit.player);
			break;
		case ChatHudRules::Click::kHelp:
			// Another page: the panel stays.
			helpPage = hit.player < ChatHudRules::HELP_PAGES ? hit.player : 0;
			helpAt = Clock::now();
			menu = Menu::kHelp;
			lookChanged = true;
			break;
		case ChatHudRules::Click::kReport:
			Online::SendChat(std::format("!report {}", hit.player));
			break;
		case ChatHudRules::Click::kDelete:
			Online::SendChat(std::format("!del {}", hit.player));
			break;
		case ChatHudRules::Click::kDeleteLine:
			if (const auto line = menuLine.load(); line != 0) {
				Online::SendChat(std::format("!del {} {:08x}", hit.player, line));
			}
			break;
		case ChatHudRules::Click::kClose:
			break;
		case ChatHudRules::Click::kTab:
			if (hit.player < ChatHudRules::TABS.size()) {
				tab = ChatHudRules::TABS[hit.player];
				Online::SetChannel(tab.load());
				lookChanged = true;
			}
			break;
		case ChatHudRules::Click::kWhisper:
			// The line being typed starts a whisper to them: UiPages takes it from here (TakePrefill).
			if (const auto name = Online::PlayerName(hit.player); !name.empty()) {
				prefill = "/w " + name + " ";
			}
			break;
		case ChatHudRules::Click::kPartyAccept:
			Online::AnswerInvite(true);
			break;
		case ChatHudRules::Click::kPartyDecline:
			Online::AnswerInvite(false);
			break;
		case ChatHudRules::Click::kQuick:
			if (const auto line = ChatHudRules::QuickLine(hit.player); !line.empty()) {
				Online::SendChat(line);
			}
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
		case ChatHudRules::Click::kNone: {
			// On the box but on nothing to click: the start of a drag to another corner (Release).
			std::scoped_lock l{ drawnLock };
			dragging = ChatHudRules::OnBox(drawn.stage, drawn.spot, drawn.width, drawn.height, a_u, a_v);
			return false;
		}
		}
		RE::UIUtils::PlayMenuSound("UIMenuOK");
		return false;
	}

	std::optional<std::string> TakePrefill()
	{
		return std::exchange(prefill, std::nullopt);
	}

	void RightClick(double a_u, double a_v)
	{
		ChatHudRules::Hit hit;
		bool              onBox = false;
		{
			std::scoped_lock l{ drawnLock };
			hit = ChatHudRules::HitTest(drawn.targets, drawn.stage, drawn.spot, a_u, a_v);
			onBox = ChatHudRules::OnBox(drawn.stage, drawn.spot, drawn.width, drawn.height, a_u, a_v);
		}
		// On a name in the talk: that player's menu. Elsewhere on the box: the ready lines. Off it: an open menu goes.
		const bool name = hit.click == ChatHudRules::Click::kTrade && menu.load() == Menu::kNone && hit.player != 0;
		menuPlayer = name ? hit.player : 0;
		menuLine = name ? hit.line : 0;
		menu = name ? Menu::kName : onBox && menu.load() == Menu::kNone ? Menu::kQuick : Menu::kNone;
		ChatWheel::SetMouse(menu.load() == Menu::kQuick);  // the ready lines are the wheel in the middle of the screen
		lookChanged = true;
	}

	void Release(double a_u, double a_v)
	{
		if (!std::exchange(dragging, false) || !(a_u >= 0.0 && a_u <= 1.0 && a_v >= 0.0 && a_v <= 1.0)) {
			return;
		}
		// Let go in another quarter of the screen: the box moves to that corner, and stays there.
		const auto corner = ChatHudRules::CornerAt(a_u, a_v);
		auto&      settings = Config::Mutable();
		if (static_cast<std::uint8_t>(corner) != settings.chatCorner) {
			settings.chatCorner = static_cast<std::uint8_t>(corner);
			Keep(ChatSettings::CornerWrite(corner));
			RE::UIUtils::PlayMenuSound("UIMenuOK");
		}
	}

	void Heard(bool a_server, bool a_self, bool a_mention, bool a_whisper)
	{
		const auto sound = sounds.Pick(Config::Get().chatSound && Working(), a_server, a_self, a_mention, Clock::now(), a_whisper);
		if (const auto name = ChatNotices::SoundName(sound)) {
			ClickWatch::Note(ClickRates::Source::kChatSound);
			RE::UIUtils::PlayMenuSound(name);
		}
	}

	void SetTyping(const std::optional<ChatHudRules::Typing>& a_typed)
	{
		if (a_typed && hidden) {
			hiddenAt = Clock::now();  // the box is open: what came is seen
		}
		if (!a_typed) {
			dragging = false;
			menu = Menu::kNone;  // a menu is only there to click, and there is a cursor only while the box is open
			ChatWheel::SetMouse(false);
		}
		if (typed != a_typed) {
			typed = a_typed;
			typedChanged = true;
		}
	}

	void Frame()
	{
		// At once for a new line, a key typed or a setting changed, else four times a second: lines run out of time and
		// the cursor blinks. Twenty times a second while a line fades out or slides in.
		const auto now = Clock::now();
		const auto serial = Online::Serial();
		const bool changed = std::exchange(typedChanged, false) | std::exchange(lookChanged, false);
		if (!changed && serial == builtSerial && now - built < (animating ? 50ms : 250ms)) {
			return;
		}
		built = now;
		builtSerial = serial;
		std::optional<Panel> panel;
		if (Working() && Session::GetStatus().link == Session::Status::Link::kJoined) {
			const auto&            settings = Config::Get();
			const auto             player = RE::PlayerCharacter::GetSingleton();
			ChatHudRules::Scene    scene;
			scene.combat = player && player->IsInCombat();
			scene.powerArmor = player && Equipment::InPowerArmor(player);
			// Down and waiting for help, the talk stays, whatever the screen does: that is when a player calls for a friend.
			scene.busy = !Downed::IsDown() && OpenMenus::AnyOpen({ OpenMenus::Menu::kDialogue, OpenMenus::Menu::kVats, OpenMenus::Menu::kFader });
			scene.hidden = hidden;
			scene.tab = tab.load();
			scene.typingNow = Online::TypingNow();
			// The one-time tip, a few seconds into the first session the box shows in.
			if (!joinedAt) {
				joinedAt = now;
			}
			if (settings.chatTip && now - *joinedAt >= TIP_AFTER && Hud::IsSettled()) {
				Config::Mutable().chatTip = false;
				Config::Write("bChatTip", "false");
				Online::Note(Text::Format("chat.first_tip", { { "key", UiKeyNames::Display(settings.keyChat) } }));
			}
			const auto look = ChatSettings::LookOf(settings, settings.chatHudColor ? HudColor(scene.powerArmor) : std::nullopt);
			std::vector<ChatHudRules::Entry> entries;
			for (auto& entry : Online::ChatEntries()) {
				entries.push_back({ std::move(entry.who), std::move(entry.text), entry.server, entry.age, entry.player, entry.self, look.timestamps ? Stamp(entry.age) : std::string{}, entry.mention, entry.action, entry.channel, std::move(entry.to), std::move(entry.badge), entry.key });
			}
			scene.unread = hidden ? ChatHudRules::Unread(entries, std::chrono::duration<double>(now - hiddenAt).count()) : 0;
			const auto asked = Online::Asked();
			// Over the talk: a menu the player opened, else a trade request (BuildTyping's own), else a party invite.
			std::optional<ChatHudRules::Ask> over;
			const auto                       chatKey = UiKeyNames::Display(settings.keyChat);
			if (const auto open = menu.load(); open == Menu::kName && typed) {
				over = ChatHudRules::MenuAsk(Online::PlayerName(menuPlayer), menuPlayer, Online::IsAdmin(), menuLine != 0);
			} else if (open == Menu::kHelp && (typed || now - helpAt < HELP_SHOWN)) {
				over = ChatHudRules::HelpAsk(helpPage.load(), typed.has_value(), chatKey);
			} else if (const auto inviter = Online::Invited(); inviter && !asked) {
				over = ChatHudRules::InviteAsk(*inviter, typed.has_value(), chatKey);
			}
			panel = ChatHudRules::BuildTyping(entries, typed, Cursor(), asked ? Online::PlayerName(asked->second) : std::string{}, chatKey, look, scene, over);
			animating = panel && ChatHudRules::Animating(entries, typed.has_value(), look);
		} else {
			animating = false;
			joinedAt.reset();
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

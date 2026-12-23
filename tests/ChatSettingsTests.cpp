// Fallout 4 Online: how the chat box looks and how the player sets it (src/game/ChatSettings.h, ChatHudRules.h).

#include "Test.h"

#include "ConfigRead.h"
#include "game/ChatHudRules.h"
#include "game/ChatSettings.h"

namespace
{
	using ChatHudRules::Corner;
	using ChatHudRules::Entry;
	using ChatHudRules::Look;
	using ChatHudRules::Scene;

	std::optional<ChatHudRules::Panel> Idle(const std::vector<Entry>& a_talk, const Look& a_look = {}, const Scene& a_scene = {}, const std::string& a_asking = {})
	{
		return ChatHudRules::BuildTyping(a_talk, std::nullopt, false, a_asking, "Y", a_look, a_scene);
	}

	std::optional<ChatHudRules::Panel> Open(const std::vector<Entry>& a_talk, const Look& a_look = {}, const Scene& a_scene = {})
	{
		return ChatHudRules::BuildTyping(a_talk, ChatHudRules::Typing{}, false, {}, "Y", a_look, a_scene);
	}

	std::vector<Entry> Talk(std::size_t a_lines, double a_age = 1.0)
	{
		std::vector<Entry> talk;
		for (std::size_t i = 0; i < a_lines; ++i) {
			talk.push_back({ "amy", std::format("line {}", i), false, a_age, 7, false, "14:05" });
		}
		return talk;
	}
}

TEST("chat settings: /chat sets each part of the look, keeps it in the ini and says so")
{
	Config::Settings settings;
	const auto       set = [&](std::string_view a_line) { return ChatSettings::Command(a_line, settings); };
	using Writes = std::vector<std::pair<std::string, std::string>>;

	CHECK(set("/chat size small").writes.size() == 1);  // the older word for it
	auto result = set("/chat box large");
	CHECK(result.handled);
	CHECK(settings.chatSize == 2);
	CHECK((result.writes == Writes{ { "iChatSize", "2" } }));
	CHECK(result.say == "Chat box: large");
	CHECK((set("/CHAT Text SMALL").writes == Writes{ { "iChatTextSize", "0" } }));
	CHECK(settings.chatTextSize == 0);
	CHECK((set("/chat opacity 80").writes == Writes{ { "iChatOpacity", "80" } }));
	CHECK(settings.chatOpacity == 80);
	CHECK((set("/chat time 45").writes == Writes{ { "iChatSeconds", "45" } }));
	CHECK(settings.chatSeconds == 45);
	CHECK((set("/chat corner tr").writes == Writes{ { "iChatCorner", "2" } }));
	CHECK((set("/chat corner bottom-right").writes == Writes{ { "iChatCorner", "3" } }));
	CHECK(settings.chatCorner == 3);
	CHECK((set("/chat color hud").writes == Writes{ { "bChatHudColor", "true" } }));
	CHECK(settings.chatHudColor);
	CHECK((set("/chat color red").writes == Writes{ { "bChatHudColor", "false" } }));
	CHECK((set("/chat colour hud").writes == Writes{ { "bChatHudColor", "true" } }));
	CHECK((set("/chat colour red").writes == Writes{ { "bChatHudColor", "false" } }));
	CHECK((set("/chat timestamps on").writes == Writes{ { "bChatTimestamps", "true" } }));
	CHECK(settings.chatTimestamps);
	CHECK((set("/chat compact on").writes == Writes{ { "bChatCompact", "true" } }));
	CHECK((set("/chat compact off").writes == Writes{ { "bChatCompact", "false" } }));
	CHECK(!settings.chatCompact);

	// Hide and show are for now, not for the ini.
	result = set("/chat hide");
	CHECK(result.hide == true);
	CHECK(result.writes.empty());
	CHECK(set("/chat show").hide == false);
}

TEST("chat settings: what /chat doesn't know changes nothing and says how it goes; other lines are not its own")
{
	Config::Settings settings;
	const auto       before = ChatSettings::LookOf(settings);
	for (const auto line : { "/chat", "/chat size", "/chat size huge", "/chat opacity 101", "/chat opacity -1", "/chat time 4", "/chat time 121", "/chat time soon", "/chat corner middle",
			 "/chat color blue", "/chat timestamps maybe", "/chat nonsense on" }) {
		const auto result = ChatSettings::Command(line, settings);
		CHECK(result.handled);
		CHECK(result.writes.empty());
		CHECK(!result.hide);
		CHECK(result.say == Text::Get("chat.set_usage"));
	}
	CHECK(ChatSettings::LookOf(settings) == before);
	for (const auto line : { "", "hello", "/chatter", "/stats", "!help", "chat size large", " " }) {
		CHECK(!ChatSettings::Command(line, settings).handled);
	}
}

TEST("chat settings: every value /chat writes reads back from the ini as the same look, and a bad ini value is brought in range")
{
	Config::Settings typed;
	Config::Settings read;
	for (const auto line : { "/chat size small", "/chat text large", "/chat opacity 30", "/chat time 90", "/chat corner tl", "/chat color hud", "/chat timestamps on", "/chat compact on" }) {
		for (const auto& [key, value] : ChatSettings::Command(line, typed).writes) {
			Config::Read(std::format("{} = {}\n", key, value), read, [](bool, const std::string&) {});
		}
	}
	CHECK(ChatSettings::LookOf(read, 0x12FF15) == ChatSettings::LookOf(typed, 0x12FF15));
	CHECK(ChatSettings::LookOf(read, 0x12FF15).accent == 0x12FF15);
	CHECK(ChatSettings::LookOf(read).accent == ChatHudRules::RED);  // a HUD color that can't be read: red
	CHECK(ChatSettings::LookOf(Config::Settings{}, 0x12FF15).accent == ChatHudRules::RED);  // not asked for

	Config::Settings odd;
	Config::Read("iChatSize = 9\niChatTextSize = 7\niChatOpacity = 250\niChatSeconds = 1\niChatCorner = 12\n", odd, [](bool, const std::string&) {});
	CHECK(odd.chatSize == 2);
	CHECK(odd.chatTextSize == 2);
	CHECK(odd.chatOpacity == 100);
	CHECK(odd.chatSeconds == 5);
	CHECK(odd.chatCorner == 3);
	Config::Read("iChatSeconds = 999\niChatSize = big\n", odd, [](bool, const std::string&) {});
	CHECK(odd.chatSeconds == 120);
	CHECK(odd.chatSize == 2);  // not a number: as it was
	CHECK((ChatSettings::CornerWrite(Corner::kTopRight) == std::pair<std::string, std::string>{ "iChatCorner", "2" }));
	// The defaults are the box as it was before there were settings.
	CHECK(ChatSettings::LookOf(Config::Settings{}) == Look{});
	const auto measures = ChatHudRules::Measure(Look{});
	CHECK(measures.width == ChatHudRules::WIDTH);
	CHECK(measures.textSize == ChatHudRules::TEXT_SIZE);
	CHECK(measures.idleLines == ChatHudRules::IDLE_LINES);
	CHECK(measures.showFor == ChatHudRules::SHOW_FOR);
}

TEST("chat looks: a bigger box holds more lines and wider text, bigger letters take more rows")
{
	const auto talk = Talk(20);
	CHECK(Idle(talk, Look{ .size = 0 })->lines.size() == 4);
	CHECK(Idle(talk)->lines.size() == 6);
	CHECK(Idle(talk, Look{ .size = 2 })->lines.size() == 8);
	CHECK(Open(talk, Look{ .size = 0 })->lines.size() == 7);
	CHECK(Open(talk, Look{ .size = 2 })->lines.size() == 14);
	const auto small = ChatHudRules::Measure(Look{ .size = 0, .text = 0 });
	const auto large = ChatHudRules::Measure(Look{ .size = 2, .text = 2 });
	CHECK(small.width < ChatHudRules::WIDTH);
	CHECK(large.width > ChatHudRules::WIDTH);
	CHECK(small.rowHeight < large.rowHeight);
	const std::string line(90, 'm');
	CHECK(ChatHudRules::EstimateRows(line, ChatHudRules::Measure(Look{ .text = 2 })) > ChatHudRules::EstimateRows(line, ChatHudRules::Measure(Look{ .text = 0 })));
	CHECK(ChatHudRules::EstimateRows(line, ChatHudRules::Measure(Look{ .size = 0 })) > ChatHudRules::EstimateRows(line, ChatHudRules::Measure(Look{ .size = 2 })));
	const auto panel = *Idle(talk, Look{ .size = 2 });
	CHECK(ChatHudRules::LayOut(panel, 0, 0, std::vector<double>(panel.lines.size(), 20.0), 0, 0).width == large.width);
}

TEST("chat looks: a line stays as long as the player set, fades out at the end and slides in as it comes")
{
	CHECK(Idle(Talk(1, 19.0)));
	CHECK(!Idle(Talk(1, 21.0)));
	CHECK(Idle(Talk(1, 21.0), Look{ .seconds = 60 }));
	CHECK(!Idle(Talk(1, 6.0), Look{ .seconds = 5 }));
	// The fade: whole until two seconds before the end, then down in tenths, never to nothing while it still shows.
	CHECK(Idle(Talk(1, 17.9))->lines[0].alpha == 1.0);
	CHECK(Idle(Talk(1, 19.0))->lines[0].alpha == 0.5);
	CHECK(Idle(Talk(1, 19.99))->lines[0].alpha == 0.1);
	CHECK(*Idle(Talk(1, 19.01)) == *Idle(Talk(1, 19.19)));  // the same step: not drawn again
	CHECK(Open(Talk(1, 19.5))->lines[0].alpha == 1.0);      // never while the box is open
	// The slide: from the left, in four steps over a quarter of a second.
	CHECK(Idle(Talk(1, 0.0))->lines[0].shift == ChatHudRules::SLIDE_DISTANCE);
	CHECK(Idle(Talk(1, 0.13))->lines[0].shift == ChatHudRules::SLIDE_DISTANCE / 2.0);
	CHECK(Idle(Talk(1, 0.25))->lines[0].shift == 0.0);
	CHECK(Idle(Talk(1, 5.0))->lines[0].shift == 0.0);
	// The box is looked at more often only while either goes on.
	CHECK(ChatHudRules::Animating(Talk(1, 0.1), false));
	CHECK(!ChatHudRules::Animating(Talk(1, 5.0), false));
	CHECK(ChatHudRules::Animating(Talk(1, 19.0), false));
	CHECK(!ChatHudRules::Animating(Talk(1, 19.0), true));
	CHECK(!ChatHudRules::Animating(Talk(1, 25.0), false));
	CHECK(!ChatHudRules::Animating(Talk(1, 19.0), false, Look{ .seconds = 60 }));
	CHECK(!ChatHudRules::Animating({}, false));
}

TEST("chat looks: timestamps go before the name, compact keeps one line on a faint plate, the plate is as dark as set")
{
	const auto talk = Talk(8);
	CHECK(Idle(talk)->lines[0].stamp.empty());
	const auto stamped = Idle(talk, Look{ .timestamps = true });
	CHECK(stamped->lines[0].stamp == "14:05");
	CHECK(stamped->lines[0].Whole() == "14:05 amy: line 2");
	CHECK(Idle(talk, Look{ .compact = true })->lines[0].text == "line 7");  // the newest
	CHECK(stamped->lines[0].Before() == "14:05 ");
	const auto compact = Idle(talk, Look{ .compact = true });
	CHECK(compact->lines.size() == ChatHudRules::COMPACT_LINES);
	CHECK(compact->bare);
	CHECK(compact->plate == 0.25);
	CHECK(Idle(talk, Look{ .opacity = 10, .compact = true })->plate == 0.10);
	const auto open = Open(talk, Look{ .compact = true });  // typing: the whole box
	CHECK(!open->bare);
	CHECK(open->lines.size() == 8);
	CHECK(Idle(talk)->plate == 0.55);
	CHECK(Idle(talk, Look{ .opacity = 0 })->plate == 0.0);
	CHECK(Idle(talk, Look{ .opacity = 100 })->plate == 1.0);
	CHECK(Open(talk, Look{ .opacity = 0 })->plate == 0.78);   // the line being typed must read on any ground
	CHECK(Open(talk, Look{ .opacity = 100 })->plate == 1.0);
	// A compact box is shorter than the same lines in a whole one.
	const std::vector<double> heights(1, 20.0);
	CHECK(ChatHudRules::LayOut(*compact, 0, 0, heights, 0, 0).height < ChatHudRules::LayOut(*Idle(Talk(1)), 0, 0, heights, 0, 0).height);
	// The softer color is the same one, nearer white.
	CHECK(ChatHudRules::Soften(0x000000) == 0x727272);
	CHECK(ChatHudRules::Soften(0xFFFFFF) == 0xFFFFFF);
	CHECK(ChatHudRules::Soften(ChatHudRules::RED) == 0xFF9393);
}

TEST("chat looks: an idle box hides in a conversation, dims in a fight and shows no talk once hidden; typing shows it all")
{
	const auto talk = Talk(3);
	CHECK(!Idle(talk, {}, Scene{ .busy = true }));
	CHECK(!Idle(talk, {}, Scene{ .busy = true }, "zed"));
	CHECK(Open(talk, {}, Scene{ .busy = true })->lines.size() == 3);
	CHECK(Idle(talk, {}, Scene{ .combat = true })->alpha == 0.5);
	CHECK(Idle(talk)->alpha == 1.0);
	CHECK(Open(talk, {}, Scene{ .combat = true })->alpha == 1.0);
	CHECK(Idle(talk, {}, Scene{ .combat = true }, "zed")->alpha == 1.0);  // a trade request is not to be missed
	CHECK(!Idle(talk, {}, Scene{ .hidden = true }));
	const auto asked = Idle(talk, {}, Scene{ .hidden = true }, "zed");
	CHECK(asked.has_value());
	CHECK(asked->lines.empty());
	CHECK(asked->ask.has_value());
	CHECK(Open(talk, {}, Scene{ .hidden = true })->lines.size() == 3);
}

TEST("chat looks: the box sits in the corner chosen, higher in power armor, and a drag lets it go in the nearest corner")
{
	using PlayersHudRules::Stage;
	const Stage stage{ 0.0, 0.0, 1280.0, 720.0 };
	ChatHudRules::Layout layout;
	layout.height = 100.0;
	const auto at = [&](Corner a_corner, bool a_powerArmor = false) {
		layout.corner = a_corner;
		layout.powerArmor = a_powerArmor;
		return ChatHudRules::Place(stage, layout);
	};
	const auto bottomLeft = at(Corner::kBottomLeft);
	CHECK(bottomLeft.x == ChatHudRules::MARGIN_X);
	CHECK(bottomLeft.y == 720.0 - ChatHudRules::BOTTOM_GAP - 100.0);
	const auto bottomRight = at(Corner::kBottomRight);
	CHECK(bottomRight.x == 1280.0 - ChatHudRules::MARGIN_X - ChatHudRules::WIDTH);
	CHECK(bottomRight.y == bottomLeft.y);
	const auto topLeft = at(Corner::kTopLeft);
	CHECK(topLeft.x == ChatHudRules::MARGIN_X);
	CHECK(topLeft.y == ChatHudRules::TOP_GAP);  // under the players list
	const auto topRight = at(Corner::kTopRight);
	CHECK(topRight.x == bottomRight.x);
	CHECK(topRight.y == PlayersHudRules::MARGIN_Y);
	CHECK(at(Corner::kBottomLeft, true).y == 720.0 - ChatHudRules::POWER_ARMOR_GAP - 100.0);
	CHECK(at(Corner::kTopRight, true).y == topRight.y);
	// On an ultrawide screen the right corners follow the screen's edge.
	layout.corner = Corner::kBottomRight;
	layout.powerArmor = false;
	CHECK(ChatHudRules::Place(Stage{ -220.0, 0.0, 1500.0, 720.0 }, layout).x == 1500.0 - ChatHudRules::MARGIN_X - ChatHudRules::WIDTH);
	// A box too tall for its corner is drawn smaller and still ends inside the screen.
	layout.height = 900.0;
	for (const auto corner : { Corner::kBottomLeft, Corner::kTopLeft, Corner::kTopRight, Corner::kBottomRight }) {
		layout.corner = corner;
		const auto spot = ChatHudRules::Place(stage, layout);
		CHECK(spot.scale < 1.0);
		CHECK(spot.y >= 0.0);
		CHECK(spot.y + layout.height * spot.scale <= 720.0);
		CHECK(spot.x >= 0.0);
		CHECK(spot.x + layout.width * spot.scale <= 1280.0);
	}

	CHECK(ChatHudRules::CornerAt(0.1, 0.9) == Corner::kBottomLeft);
	CHECK(ChatHudRules::CornerAt(0.1, 0.1) == Corner::kTopLeft);
	CHECK(ChatHudRules::CornerAt(0.9, 0.1) == Corner::kTopRight);
	CHECK(ChatHudRules::CornerAt(0.9, 0.9) == Corner::kBottomRight);
	// A drag starts on the box, not beside it.
	const PlayersHudRules::Spot spot{ 28.0, 488.0, 1.0 };
	CHECK(ChatHudRules::OnBox(stage, spot, 400.0, 100.0, 100.0 / 1280.0, 500.0 / 720.0));
	CHECK(!ChatHudRules::OnBox(stage, spot, 400.0, 100.0, 500.0 / 1280.0, 500.0 / 720.0));
	CHECK(!ChatHudRules::OnBox(stage, spot, 400.0, 100.0, 100.0 / 1280.0, 400.0 / 720.0));
	CHECK(!ChatHudRules::OnBox(stage, spot, 400.0, 100.0, 1.5, 0.5));
	CHECK(!ChatHudRules::OnBox(stage, PlayersHudRules::Spot{ 28.0, 488.0, 0.0 }, 400.0, 100.0, 0.1, 0.7));
}

TEST("chat settings: /chat details and /chat tint turn the names' extras off and on")
{
	Config::Settings settings;
	CHECK(settings.chatDetails);
	CHECK(settings.chatNameTint);
	CHECK(ChatSettings::LookOf(settings).details);
	CHECK(ChatSettings::LookOf(settings).nameTint);
	const auto details = ChatSettings::Command("/chat details off", settings);
	CHECK(details.handled);
	CHECK((details.writes == std::vector<std::pair<std::string, std::string>>{ { "bChatDetails", "false" } }));
	CHECK(!settings.chatDetails);
	CHECK(!ChatSettings::LookOf(settings).details);
	const auto tint = ChatSettings::Command("/chat tint off", settings);
	CHECK((tint.writes == std::vector<std::pair<std::string, std::string>>{ { "bChatNameTint", "false" } }));
	CHECK(!ChatSettings::LookOf(settings).nameTint);
	CHECK(ChatSettings::Command("/chat tint on", settings).handled);
	CHECK(settings.chatNameTint);
	// The ini keeps them.
	Config::Settings read;
	Config::Read("bChatDetails = false\nbChatNameTint = false\n", read, [](bool, const std::string&) {});
	CHECK(!read.chatDetails);
	CHECK(!read.chatNameTint);
}

TEST("chat settings: /chat events turns kinds of world news off and on, one or all, and alone says which are off")
{
	Config::Settings settings;
	using Writes = std::vector<std::pair<std::string, std::string>>;
	auto result = ChatSettings::Command("/chat events deaths off", settings);
	CHECK(result.handled);
	CHECK(settings.chatEventsOff == 16);
	CHECK((result.writes == Writes{ { "iChatEventsOff", "16" } }));
	CHECK(result.say == "Chat deaths: off");
	CHECK((ChatSettings::Command("/chat events joins off", settings).writes == Writes{ { "iChatEventsOff", "18" } }));
	const auto list = ChatSettings::Command("/chat events", settings);
	CHECK(list.writes.empty());
	CHECK(list.say.ends_with("off now: joins deaths"));
	CHECK((ChatSettings::Command("/chat events deaths on", settings).writes == Writes{ { "iChatEventsOff", "2" } }));
	CHECK((ChatSettings::Command("/chat events all off", settings).writes == Writes{ { "iChatEventsOff", std::to_string(ChatEvents::AllBits()) } }));
	CHECK((ChatSettings::Command("/chat events all on", settings).writes == Writes{ { "iChatEventsOff", "0" } }));
	CHECK(ChatSettings::Command("/chat events", settings).say.ends_with("off now: -"));
	// A kind that is none, or no on or off: nothing changes and the kinds are said.
	for (const auto line : { "/chat events restart off", "/chat events deaths", "/chat events deaths maybe" }) {
		const auto odd = ChatSettings::Command(line, settings);
		CHECK(odd.handled);
		CHECK(odd.writes.empty());
		CHECK(odd.say.starts_with("/chat events"));
	}
	CHECK(settings.chatEventsOff == 0);
	Config::Settings read;
	Config::Read("iChatEventsOff = 18\n", read, [](bool, const std::string&) {});
	CHECK(read.chatEventsOff == 18);
}

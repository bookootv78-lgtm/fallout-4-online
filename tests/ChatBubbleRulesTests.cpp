// Fallout 4 Online: speech bubbles (src/game/ChatBubbleRules.h): which lines get one, the words shown, how a bubble
// fades, where it goes on the HUD and which are drawn.

#include "Test.h"

#include "ConfigRead.h"
#include "game/ChatBubbleRules.h"
#include "game/ChatSettings.h"

using namespace ChatBubbleRules;

TEST("chat bubbles: the newest young line of each other player gets one; ours, the server's and old ones do not")
{
	const std::vector<Heard> heard{
		{ 2, "first", 4.0 },
		{ 3, "an old one", 9.0 },
		{ 0, "Server restarts soon", 1.0, false, true },
		{ 1, "my own line", 1.0, true },
		{ 2, "second", 2.0 },
		{ 4, "", 1.0 },
	};
	const auto said = Pick(heard);
	CHECK((said == std::vector<Said>{ { 2, "second", 2.0 } }));
	CHECK(Pick({}).empty());
	CHECK(Pick({ { 5, "x", -1.0 } }).empty());
}

TEST("chat bubbles: a long line is cut with dots, never inside a character, and stays on one row")
{
	CHECK(Cut("hello") == "hello");
	const std::string sixty(60, 'a');
	CHECK(Cut(sixty) == sixty);
	const auto cut = Cut(std::string(80, 'a'));
	CHECK(cut.size() == MAX_TEXT);
	CHECK(cut.ends_with("..."));
	CHECK(Cut("one\ntwo\tthree") == "one two three");
	// 56 letters, then two-byte characters: the cut falls before a whole one.
	const auto wide = Cut(std::string(56, 'a') + "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9");
	CHECK(wide == std::string(56, 'a') + "...");
	CHECK(Cut(std::string(54, 'a') + "   " + std::string(20, 'b')) == std::string(54, 'a') + "...");
}

TEST("chat bubbles: whole for five seconds, then fading in tenths, gone at six")
{
	CHECK(Alpha(0.0) == 1.0);
	CHECK(Alpha(5.0) == 1.0);
	CHECK(Alpha(5.5) == 0.5);
	CHECK(Alpha(5.95) == 0.1);
	CHECK(Alpha(6.0) == 0.0);
	CHECK(Alpha(-1.0) == 0.0);
	CHECK(Alpha(std::numeric_limits<double>::quiet_NaN()) == 0.0);
}

TEST("chat bubbles: a bubble goes where the head is on the screen, smaller far off, and not at all too far, off the screen or behind us")
{
	const MenuIconPlace::Stage stage{ 0.0f, 0.0f, 1280.0f, 720.0f };
	const Said                 said{ 2, "hi", 1.0 };
	const auto                 near = Place(said, { 0.5f, 0.75f, 0.5f }, 300.0f, stage);
	REQUIRE(near);
	CHECK(near->x == 640.0);
	CHECK(near->y == 180.0);  // the engine counts y from the bottom
	CHECK(near->scale == 1.0);
	CHECK(near->alpha == 1.0);
	CHECK(near->text == "hi");
	const auto far = Place(said, { 0.5f, 0.5f, 0.5f }, 1200.0f, stage);
	REQUIRE(far);
	CHECK(far->scale == 0.5);
	CHECK(!Place(said, { 0.5f, 0.5f, 0.5f }, MAX_DISTANCE + 1.0f, stage));
	CHECK(!Place(said, { 1.2f, 0.5f, 0.5f }, 300.0f, stage));
	CHECK(!Place(said, { 0.5f, 0.5f, 1.5f }, 300.0f, stage));
	CHECK(!Place({ 2, "hi", 6.5 }, { 0.5f, 0.5f, 0.5f }, 300.0f, stage));
	CHECK(!Place(said, { std::numeric_limits<float>::quiet_NaN(), 0.5f, 0.5f }, 300.0f, stage));
}

TEST("chat bubbles: the nearest eight are drawn, far ones first; the same words only move")
{
	std::vector<Bubble> bubbles;
	for (std::uint32_t i = 1; i <= 10; ++i) {
		bubbles.push_back({ i, "hi", 0.0, 0.0, 1.0, 1.0, 100.0f * static_cast<float>(11 - i) });
	}
	const auto drawn = Order(bubbles);
	REQUIRE(drawn.size() == MOST);
	CHECK(drawn.front().player == 3);  // the eighth nearest
	CHECK(drawn.back().player == 10);  // the nearest, drawn last and so on top
	CHECK(SameWords(drawn, drawn));
	auto moved = drawn;
	moved[0].x += 5.0;
	CHECK(SameWords(drawn, moved));
	CHECK(Moved(drawn[0], moved[0]));
	CHECK(!Moved(drawn[1], moved[1]));
	moved[1].alpha = 0.5;
	CHECK(Moved(drawn[1], moved[1]));
	moved[2].text = "bye";
	CHECK(!SameWords(drawn, moved));
	CHECK(!SameWords(drawn, {}));
}

TEST("chat bubbles: on unless the ini or /chat bubbles off says otherwise")
{
	Config::Settings settings;
	CHECK(settings.chatBubbles);
	const auto off = ChatSettings::Command("/chat bubbles off", settings);
	CHECK(off.handled);
	CHECK((off.writes == std::vector<std::pair<std::string, std::string>>{ { "bChatBubbles", "false" } }));
	CHECK(!settings.chatBubbles);
	Config::Settings read;
	Config::Read("bChatBubbles = false\n", read, [](bool, const std::string&) {});
	CHECK(!read.chatBubbles);
}

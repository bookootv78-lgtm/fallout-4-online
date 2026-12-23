// Fallout 4 Online: the quick-chat wheel (src/game/ChatWheelRules.h): which line a direction points at, what a click
// does, where the lines sit, and the controller's hold.

#include "Test.h"

#include "ConfigRead.h"
#include "game/ChatHudRules.h"
#include "game/ChatWheelRules.h"

using namespace ChatWheelRules;

TEST("chat wheel: line 0 is up and they go clockwise, each 45 degrees wide; near the middle points at none")
{
	CHECK((SlotAt(0.0, 1.0, 0.5) == std::optional<std::size_t>{ 0 }));
	CHECK((SlotAt(1.0, 1.0, 0.5) == std::optional<std::size_t>{ 1 }));
	CHECK((SlotAt(1.0, 0.0, 0.5) == std::optional<std::size_t>{ 2 }));
	CHECK((SlotAt(1.0, -1.0, 0.5) == std::optional<std::size_t>{ 3 }));
	CHECK((SlotAt(0.0, -1.0, 0.5) == std::optional<std::size_t>{ 4 }));
	CHECK((SlotAt(-1.0, -1.0, 0.5) == std::optional<std::size_t>{ 5 }));
	CHECK((SlotAt(-1.0, 0.0, 0.5) == std::optional<std::size_t>{ 6 }));
	CHECK((SlotAt(-1.0, 1.0, 0.5) == std::optional<std::size_t>{ 7 }));
	// 20 degrees off straight up is still up; 25 is the next line.
	CHECK((SlotAt(std::sin(0.349), std::cos(0.349), 0.5) == std::optional<std::size_t>{ 0 }));
	CHECK((SlotAt(std::sin(0.436), std::cos(0.436), 0.5) == std::optional<std::size_t>{ 1 }));
	CHECK(!SlotAt(0.1, 0.1, 0.5));
	CHECK(!SlotAt(0.0, 0.0, 0.0));
	CHECK(!SlotAt(std::numeric_limits<double>::quiet_NaN(), 1.0, 0.5));
	static_assert(SLOTS == ChatHudRules::QUICK_LINES);
}

TEST("chat wheel: each line sits where its direction points, and a click on it says it; the middle and far off say nothing")
{
	for (std::size_t slot = 0; slot < SLOTS; ++slot) {
		const auto [x, y] = Middle(slot);
		CHECK(std::abs(std::sqrt(x * x + y * y) - RADIUS) < 0.001);
		const auto clicked = ClickAt(x, y);
		CHECK(clicked.close);
		CHECK((clicked.say == std::optional{ slot }));
	}
	CHECK(Middle(0).second < 0.0);  // the top of the stage is y's small end
	CHECK(Middle(2).first > 0.0);
	CHECK(!ClickAt(10.0, -20.0).say);
	CHECK(ClickAt(10.0, -20.0).close);
	CHECK(!ClickAt(0.0, -(OUTER + 1.0)).say);
	CHECK(!ClickAt(std::numeric_limits<double>::infinity(), 0.0).say);
}

TEST("chat wheel: both buttons held open it, the stick points, letting go says the line; none pointed says nothing")
{
	Hold                hold;
	const std::uint16_t both = DEFAULT_BUTTONS;
	const auto          pad = [&](std::uint16_t a_buttons, std::int16_t a_x = 0, std::int16_t a_y = 0) { return Pad{ true, a_buttons, a_x, a_y }; };
	CHECK(!hold.Update(pad(0), both, true).open);
	CHECK(!hold.Update(pad(0x0040), both, true).open);  // one stick alone is the game's
	auto step = hold.Update(pad(0x00C0), both, true);
	CHECK(step.open);
	CHECK(!step.pointed);
	step = hold.Update(pad(0x00C0, 30000, 0), both, true);
	CHECK((step.pointed == std::optional<std::size_t>{ 2 }));
	step = hold.Update(pad(0x00C0, 0, -30000), both, true);
	CHECK((step.pointed == std::optional<std::size_t>{ 4 }));
	step = hold.Update(pad(0x0080, 0, -30000), both, true);  // one let go
	CHECK(!step.open);
	CHECK((step.say == std::optional<std::size_t>{ 4 }));
	CHECK(!hold.Update(pad(0, 0, -30000), both, true).say);  // said once

	// Other buttons held as well are no matter; a stick inside its dead zone points at nothing, and nothing is said.
	CHECK(hold.Update(pad(0x10C0, 5000, 5000), both, true).open);
	step = hold.Update(pad(0x1000, 5000, 5000), both, true);
	CHECK(!step.open);
	CHECK(!step.say);
}

TEST("chat wheel: a menu closes it saying nothing, buttons held through a menu open none, and no controller or no buttons is no wheel")
{
	Hold                hold;
	const std::uint16_t both = DEFAULT_BUTTONS;
	CHECK(hold.Update({ true, 0x00C0, 30000, 0 }, both, true).open);
	auto step = hold.Update({ true, 0x00C0, 30000, 0 }, both, false);  // a menu opened
	CHECK(!step.open);
	CHECK(!step.say);
	CHECK(!hold.Update({ true, 0x00C0, 30000, 0 }, both, true).open);  // still held as it closes: not until let go
	CHECK(!hold.Update({ true, 0, 0, 0 }, both, true).open);
	CHECK(hold.Update({ true, 0x00C0, 0, 0 }, both, true).open);
	CHECK(!hold.Update({ false, 0x00C0, 0, 0 }, both, true).open);     // unplugged
	CHECK(!hold.Update({ true, 0x00C0, 0, 0 }, 0, true).open);         // turned off in the ini
	CHECK(!hold.Open());

	Config::Settings settings;
	CHECK(settings.padChatButtons == DEFAULT_BUTTONS);
	Config::Read("iPadChatButtons = 300\n", settings, [](bool, const std::string&) {});
	CHECK(settings.padChatButtons == 0x300);
	Config::Read("iPadChatButtons = 0\n", settings, [](bool, const std::string&) {});
	CHECK(settings.padChatButtons == 0);
}

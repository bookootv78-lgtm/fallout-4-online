// A bot player staying with a player (common/BotFollow.h).

#include "Test.h"

#include "BotFollow.h"

#include <limits>

using namespace std::chrono_literals;

namespace
{
	bool Near(float a_value, float a_expected, float a_within = 0.5f)
	{
		return a_value > a_expected - a_within && a_value < a_expected + a_within;
	}

	Protocol::PlayerState At(float a_x, float a_y, float a_z = 0.0f, std::uint32_t a_cell = 0, std::uint32_t a_worldspace = 0x3C)
	{
		Protocol::PlayerState state;
		state.cell = a_cell;
		state.worldspace = a_worldspace;
		state.x = a_x;
		state.y = a_y;
		state.z = a_z;
		return state;
	}

	BotFollow::Mover Bot(float a_x, float a_y, float a_z = 0.0f)
	{
		BotFollow::Mover mover;
		mover.worldspace = 0x3C;
		mover.x = a_x;
		mover.y = a_y;
		mover.z = a_z;
		return mover;
	}
}

TEST("bot follow: beside them it stands still, at their height")
{
	auto       bot = Bot(100.0f, 0.0f, 50.0f);
	const auto step = BotFollow::Advance(bot, At(0.0f, 0.0f, 80.0f), 33ms, 150.0f);
	CHECK(step.speed == 0.0f);
	CHECK(!step.moved);
	CHECK(Near(bot.x, 100.0f));
	CHECK(Near(bot.y, 0.0f));
	CHECK(Near(bot.z, 80.0f));
}

TEST("bot follow: it walks towards them when near and runs when far, facing the way it goes")
{
	auto walker = Bot(0.0f, 0.0f);
	auto step = BotFollow::Advance(walker, At(0.0f, 500.0f), 100ms, 150.0f);
	CHECK(Near(step.speed, 150.0f));
	CHECK(Near(walker.y, 15.0f));
	CHECK(Near(walker.x, 0.0f));
	CHECK(Near(walker.heading, 0.0f, 0.001f));  // north: +y

	auto runner = Bot(0.0f, 0.0f);
	step = BotFollow::Advance(runner, At(2000.0f, 0.0f), 100ms, 150.0f);
	CHECK(Near(step.speed, BotFollow::RUN_SPEED));
	CHECK(Near(runner.x, 37.0f));
	CHECK(Near(runner.heading, 1.5708f, 0.001f));  // east: +x
}

TEST("bot follow: it stops a little way from them, never past them, and reaches their height as it arrives")
{
	auto       bot = Bot(0.0f, 0.0f, 0.0f);
	const auto them = At(0.0f, 1000.0f, 300.0f);
	float      last = 1000.0f;
	for (int i = 0; i < 600; ++i) {
		const auto step = BotFollow::Advance(bot, them, 33ms, 150.0f);
		CHECK(step.distance <= last + 0.01f);
		last = step.distance;
	}
	CHECK(Near(1000.0f - bot.y, BotFollow::STAND_WITHIN, 1.0f));
	CHECK(Near(bot.z, 300.0f, 1.0f));
	CHECK(BotFollow::Advance(bot, them, 33ms, 150.0f).speed == 0.0f);
}

TEST("bot follow: a late send moves it no further than a quarter of a second would")
{
	auto bot = Bot(0.0f, 0.0f);
	BotFollow::Advance(bot, At(0.0f, 100000.0f), 10s, 150.0f);
	CHECK(Near(bot.y, BotFollow::RUN_SPEED * BotFollow::MAX_STEP_SECONDS));
}

TEST("bot follow: it goes through a load door after them once they have been inside a moment, and comes out behind them")
{
	auto bot = Bot(0.0f, 0.0f);
	auto inside = At(5000.0f, 5000.0f, 10.0f, 0x1E2A0, 0);
	inside.heading = 0.0f;  // they face north
	CHECK(!BotFollow::Advance(bot, inside, 1000ms, 150.0f).moved);
	CHECK(bot.cell == 0u);
	CHECK(Near(bot.x, 0.0f));
	const auto step = BotFollow::Advance(bot, inside, 500ms, 150.0f);
	CHECK(step.moved);
	CHECK(bot.cell == 0x1E2A0u);
	CHECK(bot.worldspace == 0u);
	CHECK(Near(bot.x, 5000.0f));
	CHECK(Near(bot.y, 5000.0f - 0.5f * BotFollow::STAND_WITHIN));
	CHECK(Near(bot.z, 10.0f));

	// Back in the bot's place before the wait is over: it never left, and the wait starts again.
	auto other = Bot(0.0f, 0.0f);
	BotFollow::Advance(other, inside, 1000ms, 150.0f);
	BotFollow::Advance(other, At(0.0f, 100.0f), 33ms, 150.0f);
	CHECK(!BotFollow::Advance(other, inside, 1000ms, 150.0f).moved);
}

TEST("bot follow: a state that isn't a place moves nothing")
{
	auto bot = Bot(1.0f, 2.0f, 3.0f);
	auto bad = At(0.0f, 1000.0f);
	bad.x = std::numeric_limits<float>::quiet_NaN();
	const auto step = BotFollow::Advance(bot, bad, 33ms, 150.0f);
	CHECK(step.speed == 0.0f);
	CHECK(Near(bot.x, 1.0f));
	CHECK(Near(bot.y, 2.0f));
}

TEST("bot follow: a bot with no place of its own starts behind them, in their cell")
{
	BotFollow::Mover bot;
	auto             them = At(1000.0f, 2000.0f, 30.0f, 0x1E2A0, 0);
	them.heading = 1.5708f;  // they face east
	BotFollow::Arrive(bot, them);
	CHECK(bot.cell == 0x1E2A0u);
	CHECK(bot.worldspace == 0u);
	CHECK(Near(bot.x, 1000.0f - 0.5f * BotFollow::STAND_WITHIN));
	CHECK(Near(bot.y, 2000.0f));
	CHECK(Near(bot.z, 30.0f));
	CHECK(BotFollow::Advance(bot, them, 33ms, 150.0f).speed == 0.0f);
}

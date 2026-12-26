#pragma once

#include "Protocol.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>

// A bot player staying with a player (bot/main.cpp --follow): where it stands and how it moves each time it sends its
// state. It walks when they are near and runs when they are far, stands still within STAND_WITHIN of them, and goes through a
// load door after them a moment later, as a follower in the game would. Straight lines only: a bot has no game, so it
// knows no walls and no ground, and takes their height as its own by the time it is beside them. Kept free of the net
// so it can be tested (tests/BotFollowTests.cpp).
namespace BotFollow
{
	inline constexpr float STAND_WITHIN = 220.0f;       // stands still this close to them (units; a person is about 128 tall)
	inline constexpr float RUN_BEYOND = 600.0f;  // runs when they are further than this
	inline constexpr float RUN_SPEED = 370.0f;   // units a second, the game's run
	inline constexpr float MAX_STEP_SECONDS = 0.25f;  // a late send moves it no further than this much time would
	// After them through a load door once they have been in the other place this long.
	inline constexpr std::chrono::milliseconds DOOR_WAIT{ 1500 };

	struct Mover
	{
		std::uint32_t cell = 0;        // as PlayerState's: the interior cell, or 0 outside
		std::uint32_t worldspace = 0;  // the worldspace, or 0 inside
		float         x = 0, y = 0, z = 0;
		float         heading = 0;  // radians
		// How long they have been in another cell or worldspace than the bot (none while they are in its own).
		std::chrono::milliseconds elsewhere{ 0 };
	};

	struct Step
	{
		float speed = 0;       // units a second this step: 0 standing
		bool  moved = false;   // it went through a load door after them
		float distance = 0;    // how far they were before the step (0 when they are elsewhere)
	};

	// Beside them at once, behind them and half of STAND_WITHIN away: where a follower comes out of a load door, and where a bot
	// that was given no place of its own starts.
	inline void Arrive(Mover& a_mover, const Protocol::PlayerState& a_them)
	{
		a_mover.cell = a_them.cell;
		a_mover.worldspace = a_them.worldspace;
		a_mover.x = a_them.x - 0.5f * STAND_WITHIN * std::sin(a_them.heading);
		a_mover.y = a_them.y - 0.5f * STAND_WITHIN * std::cos(a_them.heading);
		a_mover.z = a_them.z;
		a_mover.heading = a_them.heading;
		a_mover.elsewhere = {};
	}

	// One step of a_dt towards a_them, at a_walkSpeed when near and RUN_SPEED when far.
	inline Step Advance(Mover& a_mover, const Protocol::PlayerState& a_them, std::chrono::milliseconds a_dt, float a_walkSpeed)
	{
		Step step;
		if (!a_them.IsFinite()) {
			return step;
		}
		if (a_them.cell != a_mover.cell || a_them.worldspace != a_mover.worldspace) {
			a_mover.elsewhere += a_dt;
			if (a_mover.elsewhere >= DOOR_WAIT) {
				Arrive(a_mover, a_them);
				step.moved = true;
			}
			return step;
		}
		a_mover.elsewhere = {};
		const float dx = a_them.x - a_mover.x;
		const float dy = a_them.y - a_mover.y;
		step.distance = std::hypot(dx, dy);
		if (step.distance <= STAND_WITHIN) {
			a_mover.z = a_them.z;
			return step;
		}
		const float left = step.distance - STAND_WITHIN;
		const float seconds = (std::min)(std::chrono::duration<float>(a_dt).count(), MAX_STEP_SECONDS);
		step.speed = step.distance > RUN_BEYOND ? RUN_SPEED : a_walkSpeed;
		const float length = (std::min)(step.speed * seconds, left);
		a_mover.x += dx / step.distance * length;
		a_mover.y += dy / step.distance * length;
		a_mover.z += (a_them.z - a_mover.z) * (length / left);  // their height by the time it is beside them
		a_mover.heading = std::atan2(dx, dy);  // x is sin(heading), y is cos(heading)
		return step;
	}
}

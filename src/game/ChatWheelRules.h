#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Fallout 4 Online: the quick-chat wheel. Eight ready lines in a ring in the middle of the screen: a right click on
// the chat box opens it for the mouse (a click on a line says it), and on a controller holding two buttons opens it,
// the right stick points at a line, and letting go says it. This is the part with no game in it (which line a
// direction means, the controller's hold, where the lines sit); ChatWheel.cpp reads the pad and writes the HUD.
// Original code.
namespace ChatWheelRules
{
	inline constexpr std::size_t SLOTS = 8;
	// The ring, in the HUD's stage units: the lines' middles are RADIUS from the wheel's own, and a click (or the
	// stick) nearer the middle than INNER points at none.
	inline constexpr double RADIUS = 190.0;
	inline constexpr double INNER = 70.0;
	inline constexpr double OUTER = 330.0;  // a click further out than this is off the wheel: it closes
	// The right stick, of 32767: under this it points at nothing (a little over XInput's own dead zone).
	inline constexpr double STICK_DEAD = 14000.0;
	// The controller's buttons that open it, held together (XINPUT_GAMEPAD_LEFT_THUMB | _RIGHT_THUMB: both sticks
	// pressed in). iPadChatButtons; 0 turns the controller's wheel off.
	inline constexpr std::uint16_t DEFAULT_BUTTONS = 0x0040 | 0x0080;

	// The line a direction points at (x to the right, y up): line 0 is at the top and they go clockwise, each 45
	// degrees wide. None nearer the middle than a_dead, or for a direction that is no number.
	[[nodiscard]] inline std::optional<std::size_t> SlotAt(double a_x, double a_y, double a_dead)
	{
		if (!std::isfinite(a_x) || !std::isfinite(a_y) || !(a_x * a_x + a_y * a_y >= a_dead * a_dead) || (a_x == 0.0 && a_y == 0.0)) {
			return std::nullopt;
		}
		// Clockwise from the top: atan2 of (x, y).
		const auto turn = std::atan2(a_x, a_y) / (3.14159265358979323846 / 4.0);
		return static_cast<std::size_t>((std::llround(turn) % 8 + 8) % 8);
	}

	// Where a line's middle is from the wheel's, on the stage (y down).
	[[nodiscard]] inline std::pair<double, double> Middle(std::size_t a_slot)
	{
		const auto angle = static_cast<double>(a_slot % SLOTS) * (3.14159265358979323846 / 4.0);
		return { std::sin(angle) * RADIUS, -std::cos(angle) * RADIUS };
	}

	// What a click does, a_dx to the right of the wheel's middle and a_dy below it (stage units).
	struct Clicked
	{
		bool                       close = true;  // every click closes the wheel
		std::optional<std::size_t> say;           // ... and one on a line says it
	};

	[[nodiscard]] inline Clicked ClickAt(double a_dx, double a_dy)
	{
		Clicked out;
		if (std::isfinite(a_dx) && std::isfinite(a_dy) && a_dx * a_dx + a_dy * a_dy <= OUTER * OUTER) {
			out.say = SlotAt(a_dx, -a_dy, INNER);
		}
		return out;
	}

	// A controller as XInput reads it, as far as the wheel cares.
	struct Pad
	{
		bool          connected = false;
		std::uint16_t buttons = 0;
		std::int16_t  rightX = 0;
		std::int16_t  rightY = 0;
	};

	// The controller's hold: both buttons down opens the wheel, the stick points, and letting either go says the line
	// pointed at then (none: nothing is said). a_allowed is false while the game is not being played (a menu is open,
	// the window is not in front): a wheel open then closes saying nothing, and none opens.
	class Hold
	{
	public:
		struct Step
		{
			bool                       open = false;  // the wheel shows
			std::optional<std::size_t> pointed;       // the line the stick is on
			std::optional<std::size_t> say;           // let go on this line: say it, once
		};

		[[nodiscard]] Step Update(const Pad& a_pad, std::uint16_t a_buttons, bool a_allowed)
		{
			Step       step;
			const bool held = a_pad.connected && a_buttons != 0 && (a_pad.buttons & a_buttons) == a_buttons;
			if (!a_allowed || !a_pad.connected || a_buttons == 0) {
				open = false;
				armed = false;  // held through a menu: let go first
				return step;
			}
			if (!open) {
				// Opens as the buttons go down together, not while they stay down after a wheel closed.
				if (held && armed) {
					open = true;
					armed = false;
				} else if (!held) {
					armed = true;
				}
			}
			if (open) {
				const auto pointed = SlotAt(a_pad.rightX, a_pad.rightY, STICK_DEAD);
				if (!held) {
					open = false;
					armed = true;
					step.say = pointed;
					return step;
				}
				step.open = true;
				step.pointed = pointed;
			}
			return step;
		}

		[[nodiscard]] bool Open() const noexcept { return open; }

	private:
		bool open = false;
		bool armed = true;
	};

	// The wheel as the HUD shows it.
	struct Wheel
	{
		std::string                title;
		std::vector<std::string>   lines;    // SLOTS of them, line 0 at the top, clockwise
		std::optional<std::size_t> pointed;  // the one lit
		std::string                hint;     // how to pick, under the title

		bool operator==(const Wheel&) const = default;
	};
}

#pragma once

#include "game/MenuIconPlace.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Fallout 4 Online: speech bubbles. What another player said shows over their stand-in's head for a few seconds, as
// well as in the chat box: only the newest line of each, cut short, only near enough to read, fading at its end.
// This is the part with no game in it (which lines, the words shown, where on the HUD); ChatBubbles.cpp reads the
// chat and writes the HUD. Original code.
namespace ChatBubbleRules
{
	inline constexpr double      SHOWN = 6.0;         // seconds a bubble stays
	inline constexpr double      FADE = 1.0;          // ... the last of which it fades over
	inline constexpr std::size_t MAX_TEXT = 60;       // characters of the line shown
	inline constexpr float       MAX_DISTANCE = 2500.0f;  // game units (about 35 m): further off, nobody reads it
	inline constexpr float       OVER_ICON = 14.0f;   // game units above where a menu's icon hangs, so both can show
	inline constexpr double      TEXT_SIZE = 16.0;
	inline constexpr double      PAD_X = 7.0;
	inline constexpr double      PAD_Y = 3.0;
	inline constexpr std::size_t MOST = 8;            // bubbles on the screen at once: the nearest

	// A chat line as the chat box keeps it, as far as a bubble cares.
	struct Heard
	{
		std::uint32_t player = 0;   // who said it (0: the server)
		std::string   text;
		double        age = 0.0;    // seconds since it came
		bool          self = false;
		bool          server = false;
	};

	// What a player's bubble says.
	struct Said
	{
		std::uint32_t player = 0;
		std::string   text;
		double        age = 0.0;

		bool operator==(const Said&) const = default;
	};

	// The words in the bubble: the line on one row, cut at MAX_TEXT with "..." (never in the middle of a UTF-8
	// character).
	[[nodiscard]] inline std::string Cut(std::string_view a_text)
	{
		std::string out;
		for (const char c : a_text) {
			out.push_back(c == '\n' || c == '\r' || c == '\t' ? ' ' : c);
		}
		if (out.size() <= MAX_TEXT) {
			return out;
		}
		auto end = MAX_TEXT - 3;
		while (end > 0 && (static_cast<unsigned char>(out[end]) & 0xC0) == 0x80) {
			--end;
		}
		out.resize(end);
		while (!out.empty() && out.back() == ' ') {
			out.pop_back();
		}
		return out + "...";
	}

	// The newest line of each other player that is still young enough (a_heard is oldest first, as the chat is kept).
	[[nodiscard]] inline std::vector<Said> Pick(const std::vector<Heard>& a_heard)
	{
		std::vector<Said> out;
		for (auto line = a_heard.rbegin(); line != a_heard.rend(); ++line) {
			if (line->server || line->self || line->player == 0 || !(line->age >= 0.0 && line->age < SHOWN) || line->text.empty()) {
				continue;
			}
			if (std::ranges::none_of(out, [&](const Said& a_said) { return a_said.player == line->player; })) {
				out.push_back({ line->player, Cut(line->text), line->age });
			}
		}
		return out;
	}

	// How solid a bubble of that age is: whole, then fading out in tenths over the last second.
	[[nodiscard]] inline double Alpha(double a_age)
	{
		if (!(a_age >= 0.0) || a_age >= SHOWN) {
			return 0.0;
		}
		return a_age <= SHOWN - FADE ? 1.0 : (std::max)(1.0, std::ceil((SHOWN - a_age) / FADE * 10.0)) / 10.0;
	}

	// A bubble on the HUD: its words, and where its bottom middle goes on the stage.
	struct Bubble
	{
		std::uint32_t player = 0;
		std::string   text;
		double        x = 0.0;
		double        y = 0.0;
		double        scale = 1.0;
		double        alpha = 1.0;
		float         distance = 0.0f;
	};

	// Where the bubble of a player a_distance away goes, whose spot over the head the engine projected to a_screen;
	// none when that is off the screen, behind us or too far to read.
	[[nodiscard]] inline std::optional<Bubble> Place(const Said& a_said, const MenuIconPlace::Screen& a_screen, float a_distance, const MenuIconPlace::Stage& a_stage)
	{
		const auto spot = MenuIconPlace::Place(a_screen, a_distance, a_stage);
		const auto alpha = Alpha(a_said.age);
		if (!spot.shown || a_distance > MAX_DISTANCE || alpha <= 0.0 || a_said.text.empty()) {
			return std::nullopt;
		}
		return Bubble{ a_said.player, a_said.text, spot.x, spot.y, spot.scale, alpha, a_distance };
	}

	// The bubbles drawn: the nearest MOST, the furthest first so a near one lies over a far one.
	[[nodiscard]] inline std::vector<Bubble> Order(std::vector<Bubble> a_bubbles)
	{
		std::ranges::sort(a_bubbles, [](const Bubble& a_l, const Bubble& a_r) { return a_l.distance != a_r.distance ? a_l.distance < a_r.distance : a_l.player < a_r.player; });
		if (a_bubbles.size() > MOST) {
			a_bubbles.resize(MOST);
		}
		std::ranges::reverse(a_bubbles);
		return a_bubbles;
	}

	// Whether the bubbles are the same ones saying the same things, in the same order: then only their places are
	// written, not the HUD's objects made again.
	[[nodiscard]] inline bool SameWords(const std::vector<Bubble>& a_l, const std::vector<Bubble>& a_r)
	{
		return std::ranges::equal(a_l, a_r, [](const Bubble& a_x, const Bubble& a_y) { return a_x.player == a_y.player && a_x.text == a_y.text; });
	}

	// A bubble's place is written again only when it moved this much (stage units), or its size or fade changed.
	[[nodiscard]] inline bool Moved(const Bubble& a_was, const Bubble& a_now)
	{
		return std::abs(a_was.x - a_now.x) >= 0.5 || std::abs(a_was.y - a_now.y) >= 0.5 || std::abs(a_was.scale - a_now.scale) >= 0.02 || a_was.alpha != a_now.alpha;
	}
}

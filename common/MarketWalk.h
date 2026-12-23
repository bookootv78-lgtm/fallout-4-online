#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

// Fallout 4 Online: a bot player in Diamond City's market (bot/main.cpp --start diamond-city). It starts where every
// player starts (src/game/AltStart.cpp: `coc DiamondCityOrigin`) and strolls: stands a while, looks about, walks to a
// place next to the one it is at, and never leaves the market. A bot has no game, so it knows no walls and no ground:
// the places and the straight walks between them come from the game's own navmesh, read once by tools/marketwalk.py
// (common/MarketWalkTable.h). Kept free of the net and the clock so it can be tested (tests/MarketWalkTests.cpp).
namespace MarketWalk
{
	struct Place
	{
		float x = 0, y = 0, z = 0;
	};

	struct Walk
	{
		std::uint8_t from = 0, to = 0;  // either way
	};

	struct Table
	{
		std::uint32_t          worldspace = 0;  // the market's own worldspace (it is outdoors: no cell)
		float                  heading = 0;     // a player faces this way at the start, radians
		std::span<const Place> places;          // places[0] is the start
		std::span<const Walk>  walks;
	};

	inline constexpr auto  STAND_LEAST = std::chrono::milliseconds(4000);
	inline constexpr auto  STAND_MOST = std::chrono::milliseconds(22000);
	inline constexpr auto  LOOK_EVERY = std::chrono::milliseconds(5000);  // while standing: now and then it turns
	inline constexpr float MAX_STEP_SECONDS = 0.25f;  // a late send moves it no further than this much time would
	inline constexpr float CROWDED_WITHIN = 150.0f;   // it would rather not walk to a place someone stands this near to
	inline constexpr float LOOKS_AT_WITHIN = 700.0f;  // standing, it turns to someone this near

	// Its own small generator: the same seed strolls the same way on every compiler (the tests count on it).
	class Dice
	{
	public:
		explicit Dice(std::uint64_t a_seed) :
			state_(a_seed)
		{}

		std::uint64_t Next()
		{
			std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ull);
			z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
			z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
			return z ^ (z >> 31);
		}

		// 0 to a_below - 1 (0 when a_below is 0).
		std::uint32_t Below(std::uint32_t a_below) { return a_below ? static_cast<std::uint32_t>(Next() % a_below) : 0; }

	private:
		std::uint64_t state_;
	};

	struct Pose
	{
		float x = 0, y = 0, z = 0;
		float heading = 0;  // radians: x is sin(heading), y is cos(heading)
		float speed = 0;    // units a second: 0 standing
	};

	class Stroller
	{
	public:
		// a_seed: a different one for each bot player (its identity), so no two stroll alike.
		Stroller(const Table& a_table, std::uint64_t a_seed) :
			table_(a_table), dice_(a_seed)
		{
			if (!table_.places.empty()) {
				pose_ = { table_.places[0].x, table_.places[0].y, table_.places[0].z, table_.heading, 0.0f };
			}
			// It moves off the start soon: the next to arrive stands there.
			standFor_ = std::chrono::milliseconds(1500 + dice_.Below(3000));
		}

		[[nodiscard]] const Pose&   Where() const { return pose_; }
		[[nodiscard]] std::uint8_t  At() const { return at_; }
		[[nodiscard]] bool          Walking() const { return walking_; }
		[[nodiscard]] std::uint8_t  Towards() const { return to_; }

		// One step of a_dt. a_others: where the other players are now (in the market or not: only the near ones count).
		const Pose& Step(std::chrono::milliseconds a_dt, float a_walkSpeed, std::span<const Place> a_others = {})
		{
			if (table_.places.empty()) {
				return pose_;
			}
			if (!walking_) {
				pose_.speed = 0.0f;
				stood_ += a_dt;
				sinceLook_ += a_dt;
				if (sinceLook_ >= LOOK_EVERY) {
					sinceLook_ = {};
					LookAbout(a_others);
				}
				if (stood_ >= standFor_) {
					SetOff(a_others);
				}
				return pose_;
			}
			const auto& goal = table_.places[to_];
			const float dx = goal.x - pose_.x;
			const float dy = goal.y - pose_.y;
			const float left = std::hypot(dx, dy);
			const float seconds = (std::min)(std::chrono::duration<float>(a_dt).count(), MAX_STEP_SECONDS);
			const float length = a_walkSpeed * seconds;
			if (left <= length || left < 1.0f) {
				pose_.x = goal.x;
				pose_.y = goal.y;
				pose_.z = goal.z;
				pose_.speed = 0.0f;
				from_ = at_;
				at_ = to_;
				walking_ = false;
				stood_ = {};
				sinceLook_ = {};
				const auto span = static_cast<std::uint32_t>((STAND_MOST - STAND_LEAST).count());
				standFor_ = STAND_LEAST + std::chrono::milliseconds(dice_.Below(span));
				return pose_;
			}
			pose_.x += dx / left * length;
			pose_.y += dy / left * length;
			pose_.z += (goal.z - pose_.z) * (length / left);  // the walk's ground is the straight line between its ends
			pose_.heading = std::atan2(dx, dy);
			pose_.speed = a_walkSpeed;
			return pose_;
		}

	private:
		[[nodiscard]] std::vector<std::uint8_t> Neighbours() const
		{
			std::vector<std::uint8_t> out;
			for (const auto& walk : table_.walks) {
				if (walk.from == at_ && walk.to < table_.places.size()) {
					out.push_back(walk.to);
				} else if (walk.to == at_ && walk.from < table_.places.size()) {
					out.push_back(walk.from);
				}
			}
			return out;
		}

		[[nodiscard]] static bool Crowded(const Place& a_place, std::span<const Place> a_others)
		{
			return std::ranges::any_of(a_others, [&](const Place& a_other) {
				return std::abs(a_other.z - a_place.z) < 200.0f && std::hypot(a_other.x - a_place.x, a_other.y - a_place.y) < CROWDED_WITHIN;
			});
		}

		void SetOff(std::span<const Place> a_others)
		{
			auto next = Neighbours();
			if (next.empty()) {
				stood_ = {};
				return;
			}
			// Not to where someone stands when there is anywhere else, and seldom straight back where it came from.
			std::vector<std::uint8_t> free;
			for (const auto place : next) {
				if (!Crowded(table_.places[place], a_others)) {
					free.push_back(place);
				}
			}
			if (!free.empty()) {
				next = std::move(free);
			}
			if (next.size() > 1 && dice_.Below(4) != 0) {
				std::erase(next, from_);
			}
			to_ = next[dice_.Below(static_cast<std::uint32_t>(next.size()))];
			walking_ = true;
		}

		void LookAbout(std::span<const Place> a_others)
		{
			// At the nearest player when one is near, else along one of the walks from here.
			const Place* nearest = nullptr;
			float        best = LOOKS_AT_WITHIN;
			for (const auto& other : a_others) {
				const float d = std::hypot(other.x - pose_.x, other.y - pose_.y);
				if (d > 1.0f && d < best && std::abs(other.z - pose_.z) < 200.0f) {
					best = d;
					nearest = &other;
				}
			}
			if (nearest && dice_.Below(3) != 0) {
				pose_.heading = std::atan2(nearest->x - pose_.x, nearest->y - pose_.y);
			} else if (const auto next = Neighbours(); !next.empty()) {
				const auto& place = table_.places[next[dice_.Below(static_cast<std::uint32_t>(next.size()))]];
				pose_.heading = std::atan2(place.x - pose_.x, place.y - pose_.y);
			}
		}

		Table                     table_;
		Dice                      dice_;
		Pose                      pose_;
		std::uint8_t              at_ = 0;    // the place it stands at, or left last
		std::uint8_t              from_ = 0;  // the place before that
		std::uint8_t              to_ = 0;
		bool                      walking_ = false;
		std::chrono::milliseconds stood_{ 0 };
		std::chrono::milliseconds standFor_{ 0 };
		std::chrono::milliseconds sinceLook_{ 0 };
	};
}

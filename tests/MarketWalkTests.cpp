// A bot player strolling in Diamond City's market (common/MarketWalk.h, common/MarketWalkTable.h).

#include "Test.h"

#include "MarketWalk.h"
#include "MarketWalkTable.h"

#include <array>
#include <cmath>
#include <set>
#include <vector>

using namespace std::chrono_literals;

namespace
{
	// A square with one corner cut off: 0 - 1 - 2 - 3, and 0 - 3.
	constexpr std::array<MarketWalk::Place, 4> PLACES{ { { 0, 0, 0 }, { 400, 0, 0 }, { 400, 400, 40 }, { 0, 400, 0 } } };
	constexpr std::array<MarketWalk::Walk, 4>  WALKS{ { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 } } };

	MarketWalk::Table Square()
	{
		return { 0x99, 1.0f, PLACES, WALKS };
	}

	bool Linked(const MarketWalk::Table& a_table, std::uint8_t a_from, std::uint8_t a_to)
	{
		for (const auto& walk : a_table.walks) {
			if ((walk.from == a_from && walk.to == a_to) || (walk.from == a_to && walk.to == a_from)) {
				return true;
			}
		}
		return false;
	}

	// How far the point is from the straight line between two places, and whether it lies between them.
	bool OnWalk(const MarketWalk::Pose& a_pose, const MarketWalk::Place& a_from, const MarketWalk::Place& a_to)
	{
		const float dx = a_to.x - a_from.x;
		const float dy = a_to.y - a_from.y;
		const float length = std::hypot(dx, dy);
		const float along = ((a_pose.x - a_from.x) * dx + (a_pose.y - a_from.y) * dy) / length;
		const float off = std::abs((a_pose.x - a_from.x) * dy - (a_pose.y - a_from.y) * dx) / length;
		return off < 1.0f && along > -1.0f && along < length + 1.0f;
	}
}

TEST("market walk: a bot player starts at the players' start, facing as they do, standing")
{
	MarketWalk::Stroller stroller{ Square(), 7 };
	CHECK(stroller.Where().x == 0.0f && stroller.Where().y == 0.0f && stroller.Where().z == 0.0f);
	CHECK(stroller.Where().heading == 1.0f);
	CHECK(stroller.Where().speed == 0.0f);
	CHECK(!stroller.Walking());
}

TEST("market walk: it leaves the start within five seconds, for the next to arrive")
{
	for (std::uint64_t seed = 1; seed <= 20; ++seed) {
		MarketWalk::Stroller stroller{ Square(), seed };
		for (int i = 0; i < 150 && !stroller.Walking(); ++i) {
			stroller.Step(33ms, 150.0f);
		}
		CHECK(stroller.Walking());
	}
}

TEST("market walk: it only ever walks between two places that are joined, in a straight line at the speed given")
{
	const auto               table = Square();
	MarketWalk::Stroller     stroller{ table, 42 };
	std::set<std::uint8_t>   stoodAt;
	auto                     last = stroller.Where();
	for (int i = 0; i < 30 * 60 * 20; ++i) {  // twenty minutes
		const auto before = stroller.At();
		const auto pose = stroller.Step(33ms, 150.0f);
		const float moved = std::hypot(pose.x - last.x, pose.y - last.y);
		CHECK(moved <= 150.0f * 0.033f + 0.01f);
		if (stroller.Walking()) {
			CHECK(Linked(table, stroller.At(), stroller.Towards()));
			CHECK(OnWalk(pose, table.places[stroller.At()], table.places[stroller.Towards()]));
			CHECK(moved == 0.0f || pose.speed == 150.0f);
		} else {
			CHECK(pose.speed == 0.0f);
			CHECK(pose.x == table.places[stroller.At()].x && pose.y == table.places[stroller.At()].y && pose.z == table.places[stroller.At()].z);
			CHECK(stroller.At() == before || Linked(table, before, stroller.At()));
			stoodAt.insert(stroller.At());
		}
		last = pose;
	}
	CHECK(stoodAt.size() == 4);  // it gets about
}

TEST("market walk: its height follows the walk's ground")
{
	const auto           table = Square();
	MarketWalk::Stroller stroller{ table, 3 };
	for (int i = 0; i < 30 * 60 * 10; ++i) {
		const auto pose = stroller.Step(33ms, 150.0f);
		if (stroller.Walking()) {
			const auto& from = table.places[stroller.At()];
			const auto& to = table.places[stroller.Towards()];
			const float done = std::hypot(pose.x - from.x, pose.y - from.y) / std::hypot(to.x - from.x, to.y - from.y);
			CHECK(std::abs(pose.z - (from.z + (to.z - from.z) * done)) < 0.5f);
		}
	}
}

TEST("market walk: a late step moves it no further than a quarter second would")
{
	MarketWalk::Stroller stroller{ Square(), 5 };
	while (!stroller.Walking()) {
		stroller.Step(33ms, 150.0f);
	}
	const auto before = stroller.Where();
	const auto after = stroller.Step(10s, 150.0f);
	CHECK(std::hypot(after.x - before.x, after.y - before.y) <= 150.0f * MarketWalk::MAX_STEP_SECONDS + 0.01f);
}

TEST("market walk: it does not walk to a place someone stands at when another is free")
{
	const auto table = Square();
	// Someone stands at place 1: from the start, every stroller goes to place 3.
	const std::array<MarketWalk::Place, 1> others{ { { 410, 5, 0 } } };
	for (std::uint64_t seed = 1; seed <= 30; ++seed) {
		MarketWalk::Stroller stroller{ table, seed };
		while (!stroller.Walking()) {
			stroller.Step(33ms, 150.0f, others);
		}
		CHECK(stroller.Towards() == 3);
	}
}

TEST("market walk: two bot players with different seeds stroll differently, the same seed the same")
{
	const auto run = [](std::uint64_t a_seed) {
		MarketWalk::Stroller      stroller{ Square(), a_seed };
		std::vector<std::uint8_t> path;
		for (int i = 0; i < 30 * 60 * 10; ++i) {
			const auto before = stroller.At();
			stroller.Step(33ms, 150.0f);
			if (stroller.At() != before) {
				path.push_back(stroller.At());
			}
		}
		return path;
	};
	CHECK(run(0xB0700000000000A1ull) == run(0xB0700000000000A1ull));
	CHECK(run(0xB0700000000000A1ull) != run(0xB0700000000000A2ull));
}

TEST("market walk: with no places it stays where it is")
{
	MarketWalk::Stroller stroller{ MarketWalk::Table{}, 1 };
	const auto           pose = stroller.Step(1s, 150.0f);
	CHECK(pose.x == 0.0f && pose.y == 0.0f && pose.speed == 0.0f);
}

TEST("market walk: Diamond City's table is one market, every place reached from the start")
{
	const auto& table = MarketWalk::DiamondCity();
	CHECK(table.worldspace != 0);
	CHECK(table.worldspace != 0x3C);  // inside the walls, not the Commonwealth outside the gate
	REQUIRE(table.places.size() >= 8);
	CHECK(table.places.size() <= 255);
	for (const auto& walk : table.walks) {
		CHECK(walk.from < table.places.size());
		CHECK(walk.to < table.places.size());
		CHECK(walk.from != walk.to);
		const auto& a = table.places[walk.from];
		const auto& b = table.places[walk.to];
		const float length = std::hypot(a.x - b.x, a.y - b.y);
		CHECK(length > 100.0f);
		CHECK(length <= 900.0f);
		CHECK(std::abs(a.z - b.z) <= length);  // a walk, not a climb
	}
	std::set<std::size_t> reached{ 0 };
	for (bool grew = true; grew;) {
		grew = false;
		for (const auto& walk : table.walks) {
			if (reached.contains(walk.from) != reached.contains(walk.to)) {
				reached.insert(walk.from);
				reached.insert(walk.to);
				grew = true;
			}
		}
	}
	CHECK(reached.size() == table.places.size());
	// Around the market: no place far from the start.
	for (const auto& place : table.places) {
		CHECK(std::hypot(place.x - table.places[0].x, place.y - table.places[0].y) <= 2600.0f);
	}
}

TEST("market walk: an hour of five bot players in Diamond City's market never leaves its walks")
{
	const auto& table = MarketWalk::DiamondCity();
	std::vector<MarketWalk::Stroller> five;
	for (std::uint64_t i = 1; i <= 5; ++i) {
		five.emplace_back(table, 0xB0700000000000A0ull + i);
	}
	std::set<std::uint8_t> stoodAt;
	for (int i = 0; i < 10 * 60 * 60; ++i) {
		std::vector<MarketWalk::Place> where;
		for (const auto& one : five) {
			where.push_back({ one.Where().x, one.Where().y, one.Where().z });
		}
		for (std::size_t n = 0; n < five.size(); ++n) {
			auto others = where;
			others.erase(others.begin() + static_cast<std::ptrdiff_t>(n));
			const auto pose = five[n].Step(100ms, 150.0f, others);
			if (five[n].Walking()) {
				CHECK(Linked(table, five[n].At(), five[n].Towards()));
				CHECK(OnWalk(pose, table.places[five[n].At()], table.places[five[n].Towards()]));
			} else {
				stoodAt.insert(five[n].At());
			}
		}
	}
	CHECK(stoodAt.size() >= table.places.size() / 2);
}

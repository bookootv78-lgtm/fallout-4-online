// Fallout 4 Online: new players' tips (src/game/TipRules.h, which Tips.cpp follows): when each shows, and the co-save.

#include "Test.h"

#include "Text.h"
#include "game/TipRules.h"

namespace
{
	using TipRules::Book;
	using TipRules::Facts;
	using TipRules::Tip;
	using namespace std::chrono_literals;

	const auto START = TipRules::Clock::time_point{} + 1h;

	Facts Calm()
	{
		return Facts{ .onServer = true, .settled = true };
	}

	Book Welcomed()
	{
		Book book;
		TipRules::Begin(book, 1);
		TipRules::Shown(book, Tip::kWelcome, START);
		return book;
	}
}

TEST("tips: only a new character of ours gets them, on a server, out of menus, the start and a down")
{
	Book older;
	CHECK(!TipRules::Next(older, Calm(), START));  // a character from before (no record): never
	Book fresh;
	TipRules::Begin(fresh, 1);
	CHECK(TipRules::Next(fresh, Calm(), START) == Tip::kWelcome);
	const auto with = [](auto a_change) {
		auto facts = Calm();
		a_change(facts);
		return facts;
	};
	CHECK(!TipRules::Next(fresh, with([](Facts& f) { f.onServer = false; }), START));  // single player or a friend's game: not the server's rules
	CHECK(!TipRules::Next(fresh, with([](Facts& f) { f.settled = false; }), START));   // loading
	CHECK(!TipRules::Next(fresh, with([](Facts& f) { f.menuOpen = true; }), START));   // the Pip-Boy, a box
	CHECK(!TipRules::Next(fresh, with([](Facts& f) { f.starting = true; }), START));   // still picking looks or the pack
	CHECK(!TipRules::Next(fresh, with([](Facts& f) { f.down = true; }), START));       // bleeding out
	auto fight = Calm();
	fight.inCombat = true;
	CHECK(!TipRules::Next(fresh, fight, START));  // no box in a fight
	TipRules::TurnOff(fresh);
	CHECK(!TipRules::Next(fresh, Calm(), START));
}

TEST("tips: after the welcome, a pause, then the queue one at a time, well spaced")
{
	auto book = Welcomed();
	CHECK(!TipRules::Next(book, Calm(), START + 5s));
	auto now = START + TipRules::FIRST_WAIT;
	CHECK(TipRules::Next(book, Calm(), now) == Tip::kMarket);
	TipRules::Shown(book, Tip::kMarket, now);
	CHECK(!TipRules::Next(book, Calm(), now + 30s));
	now += TipRules::GAP;
	CHECK(TipRules::Next(book, Calm(), now) == Tip::kStory);
	TipRules::Shown(book, Tip::kStory, now);
	now += TipRules::GAP;
	CHECK(TipRules::Next(book, Calm(), now) == Tip::kChat);
	TipRules::Shown(book, Tip::kChat, now);
	now += TipRules::GAP;
	CHECK(TipRules::Next(book, Calm(), now) == Tip::kWitnesses);
	TipRules::Shown(book, Tip::kWitnesses, now);
	now += TipRules::GAP;
	CHECK(TipRules::Next(book, Calm(), now) == Tip::kLast);
	TipRules::Shown(book, Tip::kLast, now);
	CHECK(!TipRules::Next(book, Calm(), now + 1h));  // the rest wait for their moment
}

TEST("tips: what just happened comes first, each once, and a fight shows only the fight's tips")
{
	auto book = Welcomed();
	auto now = START + TipRules::FIRST_WAIT;
	auto facts = Calm();
	facts.inCombat = true;
	CHECK(TipRules::Next(book, facts, now) == Tip::kFight);
	TipRules::Shown(book, Tip::kFight, now);
	now += TipRules::EVENT_GAP;
	CHECK(!TipRules::Next(book, facts, now));  // still fighting: not the market
	facts.hurt = true;
	CHECK(TipRules::Next(book, facts, now) == Tip::kHurt);
	TipRules::Shown(book, Tip::kHurt, now);
	facts = Calm();
	facts.playerNear = true;
	facts.hasFollower = true;
	facts.atStart = false;
	facts.leveledUp = true;
	CHECK(!TipRules::Next(book, facts, now + 10s));  // too soon after the last
	now += TipRules::EVENT_GAP;
	for (const auto expected : { Tip::kPlayerNear, Tip::kFollower, Tip::kLeaveTown, Tip::kLevelUp }) {
		CHECK(TipRules::Next(book, facts, now) == expected);
		TipRules::Shown(book, expected, now);
		now += TipRules::EVENT_GAP;
	}
	// Out of town the market's "right here" is wrong: the story comes next.
	now += TipRules::GAP;
	CHECK(TipRules::Next(book, facts, now) == Tip::kStory);
}

TEST("tips: /tips shows them all again, and the co-save keeps what was seen")
{
	auto book = Welcomed();
	TipRules::Shown(book, Tip::kMarket, START + 1min);
	TipRules::TurnOff(book);
	const auto bytes = TipRules::Encode(book);
	CHECK(bytes.size() == 6u);
	const auto back = TipRules::Decode(bytes);
	CHECK(back.active);
	CHECK(back.off);
	CHECK(back.Seen(Tip::kWelcome));
	CHECK(back.Seen(Tip::kMarket));
	CHECK(!back.Seen(Tip::kStory));
	CHECK(back.startLevel == 1);
	CHECK(TipRules::Encode(Book{}).empty());           // older characters write nothing
	CHECK(!TipRules::Decode({ 9, 1, 0, 0, 0, 0 }).active);  // a version this build doesn't know
	CHECK(!TipRules::Decode({ 1, 1 }).active);              // cut short
	auto again = back;
	TipRules::Replay(again, 4);
	CHECK(!again.off);
	CHECK(again.seen == 0);
	CHECK(TipRules::Next(again, Calm(), START + 2h) == Tip::kWelcome);
}

TEST("tips: every tip but the welcome box has its line, in the English table")
{
	for (std::size_t i = 0; i < TipRules::COUNT; ++i) {
		const auto tip = static_cast<Tip>(i);
		const auto key = TipRules::Key(tip);
		if (tip == Tip::kWelcome) {
			CHECK(key.empty());
			continue;
		}
		CHECK(key.starts_with("tips."));
		CHECK(!Text::GetEnglish(key).empty());
		CHECK(Text::GetEnglish(key) != key);
	}
	for (const auto key : { "tips.welcome_title", "tips.welcome_body", "tips.welcome_ok", "tips.welcome_stop", "tips.off", "tips.on", "tips.disabled" }) {
		CHECK(Text::GetEnglish(key) != key);
	}
}

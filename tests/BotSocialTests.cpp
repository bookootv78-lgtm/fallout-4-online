// How a bot player gets on with the others (common/BotSocial.h).

#include "Test.h"

#include "BotSocial.h"

#include <set>

using namespace std::chrono_literals;

TEST("bot social: opinions are read by name in any case, the last line of a name counting")
{
	const auto o = BotSocial::ParseOpinions("# who I met\r\nTheDJCubed|3\r\nBone Rot | -2\nbad line\nNobody|\nbone rot|-5\n|4\n");
	CHECK(o.size() == 2);
	CHECK(!BotSocial::Dislikes(o, "thedjcubed"));
	CHECK(BotSocial::Dislikes(o, "Bone Rot"));
	CHECK(o.at("bone rot") == -5);
	CHECK(!BotSocial::Dislikes(o, "Stranger"));
}

TEST("bot social: an invitation is taken unless the bot dislikes who asks")
{
	const auto o = BotSocial::ParseOpinions("Bone Rot|-1\n");
	const auto inviter = BotSocial::InviterIn("TheDJCubed invites you to their party: type !party accept within 2 minutes.");
	REQUIRE(inviter);
	CHECK(*inviter == "TheDJCubed");
	CHECK(BotSocial::AnswerToInvite(o, *inviter) == "!party accept");
	const auto disliked = BotSocial::InviterIn("Bone Rot invites you to their party: type !party accept within 2 minutes.");
	REQUIRE(disliked);
	CHECK(BotSocial::AnswerToInvite(o, *disliked) != "!party accept");
	CHECK(!BotSocial::AnswerToInvite(o, *disliked).starts_with('!'));
	CHECK(!BotSocial::InviterIn("You invited Darlene to your party."));
	CHECK(!BotSocial::InviterIn(" invites you to their party"));
}

TEST("bot social: of two bots one asks the other, never both")
{
	CHECK(BotSocial::AsksFirst(2, 5));
	CHECK(!BotSocial::AsksFirst(5, 2));
	CHECK(!BotSocial::AsksFirst(2, 2));
	CHECK(!BotSocial::AsksFirst(0, 2));
}

TEST("bot social: a greeting or its name gets an answer; the server, commands, itself and other talk get none")
{
	BotSocial::Chat chat{ "Darlene" };
	const auto      now = BotSocial::Clock::now();
	CHECK(chat.Answer(4, "Sam", "hey everyone", 2, now) == std::optional<std::string>{ "hey Sam" });
	CHECK(chat.Answer(5, "Lee", "where is darlene?", 2, now) == std::optional<std::string>{ "yeah Lee?" });
	CHECK(!chat.Answer(6, "Kim", "anyone selling ammo", 2, now));
	CHECK(!chat.Answer(6, "Kim", "this is shit", 2, now));  // "hi" inside a word is no greeting
	CHECK(!chat.Answer(0, "", "hello from the server", 2, now));
	CHECK(!chat.Answer(2, "Darlene", "hi", 2, now));
	CHECK(!chat.Answer(7, "Ann", "!party invite 2 hi", 2, now));
}

TEST("bot social: two bots greeting each other stop after one answer each")
{
	BotSocial::Chat a{ "Darlene" };
	BotSocial::Chat b{ "Ted" };
	auto            now = BotSocial::Clock::now();
	// Ted greets; Darlene answers; Ted answers that once; Darlene does not answer again within the gap.
	const auto first = a.Answer(3, "Ted", "hi all", 2, now);
	REQUIRE(first);
	const auto second = b.Answer(2, "Darlene", *first, 3, now + 1s);
	REQUIRE(second);
	CHECK(!a.Answer(3, "Ted", *second, 2, now + 2s));
	// Later they may greet again.
	CHECK(a.Answer(3, "Ted", "hey", 2, now + 30s));
}

TEST("bot social: a line is said aloud only to someone in the same place and near")
{
	const BotSocial::Where here{ 0, 0x3C, 1000.0f, 1000.0f, 0.0f };
	CHECK(BotSocial::Hears(here, { 0, 0x3C, 1900.0f, 1000.0f, 0.0f }));
	CHECK(!BotSocial::Hears(here, { 0, 0x3C, 4000.0f, 1000.0f, 0.0f }));
	CHECK(!BotSocial::Hears(here, { 0x1234, 0, 1000.0f, 1000.0f, 0.0f }));      // inside, we are outside
	CHECK(!BotSocial::Hears(here, { 0, 0x99, 1000.0f, 1000.0f, 0.0f }));        // another worldspace
	const BotSocial::Where inside{ 0x1234, 0, 0.0f, 0.0f, 0.0f };
	CHECK(BotSocial::Hears(inside, { 0x1234, 0x55, 100.0f, 0.0f, 0.0f }));      // the same interior: its worldspace is not asked
}

TEST("bot social: a greeting meant for somebody else is theirs to answer")
{
	BotSocial::Chat chat{ "Darlene" };
	const auto      now = BotSocial::Clock::now();
	const std::vector<std::string> others{ "Ted", "Grumpy" };
	CHECK(!chat.Answer(3, "Ted", "hi Grumpy", 2, now, others));
	CHECK(chat.Answer(3, "Ted", "hi Grumpy and Darlene", 2, now, others));
	CHECK(chat.Answer(4, "Grumpy", "hi all", 2, now, others));
}

TEST("bot social: with nobody speaking for it, a bot player's own answer is typed once its wait is over")
{
	BotSocial::Silence silence;
	const auto         t0 = BotSocial::Clock::time_point{} + 100s;
	CHECK(!silence.Due(t0));
	silence.Hold("hey Sam", 7, false, t0 + 8s);
	CHECK(!silence.Due(t0 + 7s));
	const auto own = silence.Due(t0 + 8s);
	REQUIRE(own);
	CHECK(*own == "hey Sam");
	CHECK(!silence.Due(t0 + 9s));  // once
}

TEST("bot social: a line from whoever speaks for it drops the bot's own answer")
{
	BotSocial::Silence silence;
	const auto         t0 = BotSocial::Clock::time_point{} + 100s;
	silence.Hold("hey Sam", 7, false, t0 + 8s);
	silence.Spoken();
	CHECK(!silence.Due(t0 + 60s));
}

TEST("bot social: a greeting that names nobody is answered by two bot players at most; one that names it, always")
{
	const auto t0 = BotSocial::Clock::time_point{} + 100s;
	BotSocial::Silence third;
	third.Hold("hey Sam", 7, false, t0 + 12s);
	third.Heard(7);  // Sam again: not an answer
	third.Heard(3);
	CHECK(third.held && third.held->othersSpoke == 1);
	third.Heard(4);
	third.Heard(0);  // the server's lines don't count
	CHECK(!third.Due(t0 + 12s));

	BotSocial::Silence second;
	second.Hold("hey Sam", 7, false, t0 + 10s);
	second.Heard(3);
	CHECK(second.Due(t0 + 10s));

	BotSocial::Silence named;
	named.Hold("yeah Sam?", 7, true, t0 + 12s);
	named.Heard(3);
	named.Heard(4);
	named.Heard(5);
	CHECK(named.Due(t0 + 12s));
}

TEST("bot social: no two of five bot players answer at the same moment")
{
	std::set<long long> turns;
	for (std::uint32_t id = 99; id <= 103; ++id) {
		const auto turn = BotSocial::Turn(id);
		CHECK(turn >= 0ms);
		CHECK(turn < 6s);
		turns.insert(turn.count() / 300);
	}
	CHECK(turns.size() == 5);
}

TEST("bot social: a line is owed to the text chat while anyone who wrote there lately is too far to hear")
{
	BotSocial::ChatWriters writers;
	const auto             now = BotSocial::Clock::now();
	const std::set<std::uint32_t> near{ 2, 3 };  // the bot players beside us
	const auto hears = [&](const std::uint32_t a_player) { return near.contains(a_player); };
	CHECK(!writers.OwedInChat(now, hears));  // nobody wrote
	writers.Wrote(7, now);                   // a player across the map says hi
	CHECK(writers.OwedInChat(now + 1s, hears));
	writers.Wrote(2, now + 9s);              // a bot player beside us answers: the player far away is still owed
	CHECK(writers.OwedInChat(now + 10s, hears));
	CHECK(writers.OwedInChat(now + 89s, hears));
	CHECK(!writers.OwedInChat(now + 91s, hears));  // long ago: no more
	writers.Wrote(3, now + 100s);            // only someone near wrote: aloud is enough
	CHECK(!writers.OwedInChat(now + 101s, hears));
	writers.Wrote(7, now + 102s);
	writers.Left(7);                         // who asked left
	CHECK(!writers.OwedInChat(now + 103s, hears));
}

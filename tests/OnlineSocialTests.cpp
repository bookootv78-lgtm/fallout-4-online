// Fallout 4 Online's social extras (common/OnlineSocial.h): emotes, titles and daily login rewards, alone and in a
// running server.

#include "ServerFixture.h"

#include "ChatChannels.h"
#include "OnlineSocial.h"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace TestServer;

namespace
{
	std::vector<std::string> Lines(const std::vector<std::vector<std::uint8_t>>& a_packets)
	{
		std::vector<std::string> out;
		for (const auto& line : Decoded(a_packets, MT::kChatRelay, [](auto a_data) { return Protocol::DecodeChatLine(a_data); })) {
			out.push_back(line.text);
		}
		return out;
	}

	bool Has(const std::vector<std::string>& a_lines, std::string_view a_text)
	{
		return std::ranges::any_of(a_lines, [&](const std::string& a_line) { return a_line.find(a_text) != std::string::npos; });
	}

	auto Chat(std::string_view a_text) { return Protocol::Encode(Protocol::ChatLine{ 0, std::string{ a_text } }, MT::kChat); }

	// Their game's status: playing this character at this level (what the server judges server characters by).
	void Status(Fixture& a_f, PeerId a_peer, std::uint64_t a_character, std::uint16_t a_level)
	{
		Protocol::PlayerStatus status;
		status.health = 100;
		status.level = a_level;
		status.character = a_character;
		a_f.fake->Deliver(a_peer, Protocol::Encode(status, MT::kReportStatus));
	}

	auto Rewards(const std::vector<std::vector<std::uint8_t>>& a_packets)
	{
		return Decoded(a_packets, MT::kDailyReward, [](auto a_data) { return Protocol::DecodeDailyReward(a_data); });
	}
}

TEST("online social: emotes read as the player doing them, at another player when named")
{
	const auto* wave = OnlineSocial::FindEmote("wave");
	REQUIRE(wave);
	CHECK(OnlineSocial::EmoteLine(*wave, "Nora", "") == "* Nora waves.");
	CHECK(OnlineSocial::EmoteLine(*wave, "Nora", "Nate") == "* Nora waves at Nate.");
	const auto* shrug = OnlineSocial::FindEmote("shrug");
	REQUIRE(shrug);
	CHECK(OnlineSocial::EmoteLine(*shrug, "Nora", "Nate") == "* Nora shrugs.");  // no aimed form
	CHECK(!OnlineSocial::FindEmote("teleport"));
	CHECK(OnlineSocial::EmoteList().find("!dance") != std::string::npos);
}

TEST("online social: a title is the best one earned, none at first")
{
	OnlineExtras::Score score;
	CHECK(OnlineSocial::TitleOf(nullptr).empty());
	CHECK(OnlineSocial::TitleOf(&score).empty());
	score.kills = 25;
	CHECK(OnlineSocial::TitleOf(&score) == "Scavenger");
	score.kills = 600;
	CHECK(OnlineSocial::TitleOf(&score) == "Veteran");
	score.eventWins = 3;
	CHECK(OnlineSocial::TitleOf(&score) == "Champion");
	score.eventWins = 10;
	CHECK(OnlineSocial::TitleOf(&score) == "Legend");
	CHECK(OnlineSocial::WithTitle("Veteran", "hello") == "[Veteran] hello");
	CHECK(OnlineSocial::WithTitle("", "hello") == "hello");
	CHECK(OnlineSocial::TitleList("Legend").find("Yours: Legend.") != std::string::npos);
}

TEST("online social: the daily reward is paid once a day, grows with the streak and starts over after a missed day")
{
	using OnlineSocial::Reward;
	OnlineSocial::Logins logins;
	constexpr std::uint64_t NORA = 0xA11CE;
	constexpr std::int64_t  DAY = 20'000;
	CHECK(!logins.Claim(0, DAY));  // no identity: nothing
	CHECK((logins.Claim(NORA, DAY) == std::optional{ Reward{ 1, 25 } }));
	CHECK(!logins.Claim(NORA, DAY));  // the same day again
	CHECK((logins.Claim(NORA, DAY + 1) == std::optional{ Reward{ 2, 50 } }));
	for (std::int64_t d = 2; d < 6; ++d) {
		REQUIRE(logins.Claim(NORA, DAY + d));
	}
	CHECK((logins.Claim(NORA, DAY + 6) == std::optional{ Reward{ 7, 175 + OnlineSocial::DAILY_WEEK_BONUS } }));  // a week in a row
	CHECK((logins.Claim(NORA, DAY + 7) == std::optional{ Reward{ 8, 175 } }));  // the pay stops rising
	CHECK(!logins.Claim(NORA, DAY + 3));  // the clock went back: nothing
	CHECK((logins.Claim(NORA, DAY + 9) == std::optional{ Reward{ 1, 25 } }));  // missed a day: over again
	CHECK(OnlineSocial::DAILY_MAX_CAPS <= Protocol::MAX_DAILY_REWARD);
	CHECK(logins.Status(NORA, DAY + 9).find("Streak: 1 day (best 8)") != std::string::npos);
	CHECK(logins.Status(NORA, DAY + 11).find("ended at 1 day") != std::string::npos);

	// Saved and read back the same; lines that aren't its own are skipped.
	OnlineSocial::Logins read;
	read.Load(logins.Save() + "junk\n12\tx\t1\t1\n0\t1\t1\t1\n");
	CHECK(read.Size() == 1);
	CHECK(read.Save() == logins.Save());
	CHECK(!read.Claim(NORA, DAY + 9));
	CHECK((read.Claim(NORA, DAY + 10) == std::optional{ Reward{ 2, 50 } }));
	CHECK(read.Claim(0xFFFF'FFFF'FFFF'FFFFull, DAY));  // the biggest identity is kept
	OnlineSocial::Logins again;
	again.Load(read.Save());
	CHECK(again.Size() == 2);
}

TEST("online social: in a running server, a joiner gets today's reward once, emotes go to all and chat carries titles")
{
	TempSessionFile daily;
	TempSessionFile characters;
	{
		Server::Options options;
		options.dailyFile = daily.path.string();
		options.charactersFile = characters.path.string();
		Fixture f{ options };
		JoinAs(f, 1, "Alice", 0xA11CE);
		const auto bob = JoinAs(f, 2, "Bob", 0xB0B);
		CHECK(Rewards(Received(f, 1)).empty());  // nothing before the server has their character
		Status(f, 1, 0xC1, 1);
		Status(f, 2, 0xC2, 1);
		const auto alice = Received(f, 1);
		const auto rewards = Rewards(alice);
		REQUIRE(rewards.size() == 1);
		const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
		std::tm    local{};
#ifdef _WIN32
		localtime_s(&local, &now);
#else
		localtime_r(&now, &local);
#endif
		const auto* season = OnlineSocial::SeasonOn(local.tm_mon + 1, local.tm_mday);  // a season pays more
		CHECK(rewards[0] == (Protocol::DailyReward{ 25 * (season ? season->pay : 1u), 1 }));
		CHECK(Has(Lines(alice), "[Daily] Day 1 in a row: 25 caps"));
		Clear(f, { 1, 2 });

		f.fake->Deliver(1, Chat(std::format("!wave {}", bob)));
		Sync(f, 1);
		CHECK(Has(Lines(Received(f, 2)), "* Alice waves at Bob."));
		f.fake->Deliver(1, Chat("!wave 99"));
		CHECK(Has(Lines(Received(f, 1)), "No other player 99 here"));
		f.fake->Deliver(1, Chat("!daily"));
		CHECK(Has(Lines(Received(f, 1)), "Today's reward is paid"));
		Clear(f, { 1, 2 });
		f.fake->Deliver(1, Chat("hello"));
		Sync(f, 1);
		const auto heard = Lines(Received(f, 2));
		CHECK(Has(heard, "hello"));
		CHECK(!Has(heard, "["));  // no title yet
	}
	// Stopped: the streaks were written.
	std::ifstream      in(daily.path);
	std::ostringstream text;
	text << in.rdbuf();
	OnlineSocial::Logins read;
	read.Load(text.str());
	CHECK(read.Size() == 2);
}

TEST("online social: the daily reward is kept by the server character: a new identity gets nothing, a refused character uses nothing")
{
	TempSessionFile daily;
	TempSessionFile characters;
	Server::Options options;
	options.dailyFile = daily.path.string();
	options.charactersFile = characters.path.string();
	Fixture f{ options };
	JoinAs(f, 1, "Alice", 0xA11CE);
	Status(f, 1, 0xC1, 1);
	CHECK(Rewards(Received(f, 1)).size() == 1);
	Status(f, 1, 0xC1, 2);  // a level up: judged again, paid no more
	CHECK(Rewards(Received(f, 1)).empty());
	f.fake->Drop(1);
	// The same character from a game with another identity: today's is paid.
	JoinAs(f, 2, "Alice", 0xD1FF);
	Status(f, 2, 0xC1, 2);
	CHECK(Rewards(Received(f, 2)).empty());
	f.fake->Deliver(2, Chat("!daily"));
	CHECK(Has(Lines(Received(f, 2)), "Today's reward is paid"));
	// A character the server refuses (too high a level to be new here) gets nothing.
	JoinAs(f, 3, "Carol", 0xCA201);
	f.fake->Deliver(3, Chat("!board"));
	CHECK(Has(Lines(Received(f, 3)), "Jobs are for server characters"));
	Status(f, 3, 0xC3, 40);
	CHECK(f.fake->WaitFor(3, Type(MT::kReject), std::chrono::milliseconds(2000)));
	CHECK(Rewards(f.fake->Take(3)).empty());
}

TEST("online social: no daily file, no daily reward")
{
	Fixture f;
	JoinAs(f, 1, "Alice", 0xA11CE);
	CHECK(Count(Received(f, 1), MT::kDailyReward) == 0);
}

TEST("online social: the bounty board pays each of today's jobs once, and starts over the next day")
{
	using OnlineSocial::Job;
	using OnlineSocial::JOBS;
	constexpr std::uint64_t NORA = 0xA11CE;
	// Day 0 shows jobs 0, 3 and 5: kill 15, kill 40, play 90 minutes.
	constexpr std::int64_t DAY = 0;
	REQUIRE((OnlineSocial::JobsOn(DAY) == std::array<std::size_t, 3>{ 0, 3, 5 }));
	CHECK((OnlineSocial::JobsOn(-1) == std::array<std::size_t, 3>{ 7, 2, 4 }));  // never out of the table
	for (std::int64_t d = 0; d < 16; ++d) {
		for (const auto job : OnlineSocial::JobsOn(d)) {
			CHECK(job < JOBS.size());
			CHECK(JOBS[job].caps <= Protocol::MAX_DAILY_REWARD);
		}
	}
	OnlineSocial::BountyBoard board;
	CHECK(board.Add(0, DAY, Job::kKills).empty());
	CHECK(board.Add(NORA, DAY, Job::kEventKills).empty());  // not on today's board
	for (int i = 0; i < 14; ++i) {
		CHECK(board.Add(NORA, DAY, Job::kKills).empty());
	}
	const auto fifteenth = board.Add(NORA, DAY, Job::kKills);
	REQUIRE(fifteenth.size() == 1);
	CHECK(fifteenth[0].job == 0);
	CHECK(fifteenth[0].caps == 75);
	CHECK(fifteenth[0].line.find("Kill 15 enemies. 75 caps paid") != std::string::npos);
	CHECK(board.Show(NORA, DAY).find("Kill 15 enemies (75 caps): done") != std::string::npos);
	CHECK(board.Show(NORA, DAY).find("Kill 40 enemies (150 caps): 15/40") != std::string::npos);
	const auto rest = board.Add(NORA, DAY, Job::kKills, 25);
	REQUIRE(rest.size() == 1);  // the first is paid already: only the 40
	CHECK(rest[0].caps == 150);
	CHECK(board.Add(NORA, DAY, Job::kKills, 100).empty());
	// The next day is a new board.
	CHECK(board.Show(NORA, DAY + 1).find("done") == std::string::npos);
	CHECK(board.Add(NORA, DAY + 1, Job::kMinutes, 30).size() == 1);  // day 1: job 1 (play 30 minutes)
}

TEST("online social: in a running server, !board shows today's jobs")
{
	TempSessionFile daily;
	TempSessionFile characters;
	Server::Options options;
	options.dailyFile = daily.path.string();
	options.charactersFile = characters.path.string();
	Fixture f{ options };
	JoinAs(f, 1, "Alice", 0xA11CE);
	Status(f, 1, 0xC1, 1);
	Clear(f, { 1 });
	f.fake->Deliver(1, Chat("!board"));
	CHECK(Has(Lines(Received(f, 1)), "[Board] Today's jobs: 1."));
}

TEST("online social: the mailbox keeps notes until their reader joins, within its limits, and reads back its file")
{
	OnlineSocial::Mailbox box;
	using Sent = OnlineSocial::Mailbox::Sent;
	CHECK(box.Send(1, "Alice", 2, "  ", 100) == Sent::kEmpty);
	CHECK(box.Send(1, "Alice", 0, "hi", 100) == Sent::kEmpty);
	CHECK(box.Send(1, "Alice", 2, "meet at\tSanctuary <b>8</b>", 100) == Sent::kDone);
	CHECK(box.Take(3, 200).empty());
	OnlineSocial::Mailbox read;
	read.Load(box.Save() + "junk\n0\t1\t1\tX\ty\n");
	CHECK(read.Size() == 1);
	const auto notes = read.Take(2, 100 + 7200);
	REQUIRE(notes.size() == 1);
	CHECK(notes[0] == "[Mail] From Alice (2 h ago): meet atSanctuary b8/b");
	CHECK(read.Take(2, 100).empty());  // taken
	CHECK(OnlineSocial::Mailbox::Clean(std::string(500, 'x')).size() == OnlineSocial::MAX_MAIL_TEXT);
	// One sender can have only so many waiting, and one reader only so many.
	for (std::size_t i = 0; i < OnlineSocial::MAX_MAIL_SENT; ++i) {
		CHECK(box.Send(9, "Spam", 100 + i, "x", 0) == Sent::kDone);
	}
	CHECK(box.Send(9, "Spam", 500, "x", 0) == Sent::kYoursFull);
	for (std::uint64_t from = 10; from < 10 + OnlineSocial::MAX_MAIL_WAITING; ++from) {
		(void)box.Send(from, "Fan", 7, "x", 0);
	}
	CHECK(box.Send(99, "Fan", 7, "x", 0) == Sent::kTheirsFull);
	CHECK(OnlineSocial::Ago(30) == "just now");
	CHECK(OnlineSocial::Ago(86400 * 3) == "3 days ago");
}

TEST("online social: in a running server, a note to an offline player is read to them when they join")
{
	TempSessionFile mail;
	Server::Options options;
	options.mailFile = mail.path.string();
	Fixture f{ options };
	JoinAs(f, 1, "Alice", 0xA11CE);
	JoinAs(f, 2, "Bob", 0xB0B);
	f.fake->Drop(2);
	Sync(f, 1);
	Clear(f, { 1 });
	f.fake->Deliver(1, Chat("!mail Nobody: hi"));
	CHECK(Has(Lines(Received(f, 1)), "Nobody called Nobody has played here"));
	f.fake->Deliver(1, Chat("!mail bob: see you at the event"));
	CHECK(Has(Lines(Received(f, 1)), "Left for bob"));
	JoinAs(f, 3, "Bob", 0xB0B);
	const auto bob = Lines(Received(f, 3));
	CHECK(Has(bob, "You have 1 note waiting"));
	CHECK(Has(bob, "From Alice (just now): see you at the event"));
	// On now: read at once, nothing kept.
	Clear(f, { 1, 3 });
	f.fake->Deliver(1, Chat("!mail Bob: again"));
	CHECK(Has(Lines(Received(f, 1)), "Bob is on now"));
	CHECK(Has(Lines(Received(f, 3)), "From Alice (just now): again"));
}

TEST("online social: seasons cover their days, the New Year's across the year's turn, and !season names the next")
{
	REQUIRE(OnlineSocial::SeasonOn(10, 31));
	CHECK(OnlineSocial::SeasonOn(10, 31)->name == "Halloween Week");
	CHECK(!OnlineSocial::SeasonOn(11, 1));
	REQUIRE(OnlineSocial::SeasonOn(1, 1));
	CHECK(OnlineSocial::SeasonOn(1, 1)->name == "Wasteland New Year");
	CHECK(OnlineSocial::SeasonOn(12, 31)->name == "Wasteland New Year");
	CHECK(OnlineSocial::SeasonOn(12, 20)->name == "Holiday Season");
	CHECK(!OnlineSocial::SeasonOn(1, 3));
	CHECK(OnlineSocial::SeasonStatus(12, 10) == "[Season] No season event right now. Next: Holiday Season from Dec 15.");
	CHECK(OnlineSocial::SeasonStatus(3, 1) == "[Season] No season event right now. Next: Nuka-Cola Summer from Jul 1.");
	CHECK(OnlineSocial::SeasonStatus(1, 5) == "[Season] No season event right now. Next: Valentine's Week from Feb 10.");
	CHECK(OnlineSocial::SeasonStatus(10, 26).starts_with("[Season] Halloween Week is on now."));
	for (const auto& season : OnlineSocial::SEASONS) {
		CHECK(OnlineSocial::DAILY_MAX_CAPS * season.pay <= Protocol::MAX_DAILY_REWARD);
	}
}

TEST("online social: clans are made, joined by invite, led on when the leader leaves, and read back from their file")
{
	OnlineSocial::Clans clans;
	CHECK(OnlineSocial::Clans::Tag("bos") == "BOS");
	CHECK(OnlineSocial::Clans::Tag("b").empty());
	CHECK(OnlineSocial::Clans::Tag("b!s").empty());
	CHECK(clans.Create(1, "bos", "Brotherhood").find("[BOS] Brotherhood is made") != std::string::npos);
	CHECK(clans.Create(2, "BOS", "Other").find("is taken") != std::string::npos);
	CHECK(clans.Create(1, "MM", "Minutemen").find("Leave your clan first") != std::string::npos);
	CHECK(clans.Invite(2, 3, "Carol").find("Only a clan's leader") != std::string::npos);
	CHECK(clans.Invite(1, 2, "Bob").find("Bob is invited to [BOS]") != std::string::npos);
	CHECK(clans.Accept(3).find("Nobody has invited you") != std::string::npos);
	CHECK(clans.Accept(2).find("You joined [BOS]") != std::string::npos);
	CHECK(clans.TagOf(2) == "BOS");
	CHECK(clans.TagOf(3).empty());

	OnlineSocial::Clans read;
	read.Load(clans.Save() + "junk\nX\t1\t5\tBad tag\nMM\t9\t1,7\tDup member\n");
	REQUIRE(read.Of(1));
	CHECK((*read.Of(1) == *clans.Of(1)));
	CHECK(read.Size() == 2);  // MM kept with 7 alone (1 is in BOS), led by 7
	REQUIRE(read.Of(7));
	CHECK(read.Of(7)->leader == 7);

	CHECK(clans.Kick(2, 1, "Alice").find("Only a clan's leader") != std::string::npos);
	CHECK(clans.Leave(1).find("You left [BOS]") != std::string::npos);
	REQUIRE(clans.Of(2));
	CHECK(clans.Of(2)->leader == 2);  // Bob leads now
	CHECK(clans.Leave(2).find("[BOS] is no more") != std::string::npos);
	CHECK(clans.Size() == 0);
}

TEST("online social: in a running server, a clan's tag goes before its members' chat and !c reaches the clan alone")
{
	TempSessionFile file;
	Server::Options options;
	options.clansFile = file.path.string();
	Fixture f{ options };
	JoinAs(f, 1, "Alice", 0xA11CE);
	const auto bob = JoinAs(f, 2, "Bob", 0xB0B);
	JoinAs(f, 3, "Carol", 0xCA201);
	Clear(f, { 1, 2, 3 });
	f.fake->Deliver(1, Chat("!clan create BOS Brotherhood"));
	CHECK(Has(Lines(Received(f, 1)), "[BOS] Brotherhood is made"));
	f.fake->Deliver(1, Chat(std::format("!clan invite {}", bob)));
	CHECK(Has(Lines(Received(f, 2)), "invites you to [BOS]"));
	f.fake->Deliver(2, Chat("!clan accept"));
	CHECK(Has(Lines(Received(f, 2)), "You joined [BOS]"));
	Clear(f, { 1, 2, 3 });
	f.fake->Deliver(2, Chat("hi all"));
	Sync(f, 2);
	CHECK(Has(Lines(Received(f, 3)), "[BOS] hi all"));
	Clear(f, { 1, 2, 3 });
	f.fake->Deliver(2, Chat("!c secret plan"));
	Sync(f, 2);
	// On the clan channel, as Bob's line: the chat box shows it in the Clan tab.
	const auto clanTalk = Decoded(Received(f, 1), MT::kChatTagged, [](auto a_data) { return Protocol::DecodeChatTagged(a_data); });
	CHECK((clanTalk == std::vector{ Protocol::ChatTagged{ bob, static_cast<std::uint8_t>(ChatChannels::Channel::kClan), 0, 0, "secret plan" } }));
	const auto carol = Received(f, 3);  // not in the clan: nothing of it, on any channel
	CHECK(Count(carol, MT::kChatTagged) == 0);
	CHECK(!Has(Lines(carol), "secret plan"));
}

TEST("online social: patch notes skip blank and comment lines, and the first is said on join")
{
	const auto lines = OnlineSocial::NewsLines("# comment\n\n v0.4.9: clans <b>and</b> mail \r\nline 2\n");
	REQUIRE(lines.size() == 2);
	CHECK(lines[0] == "v0.4.9: clans band/b mail");
	TempSessionFile news;
	{
		std::ofstream out(news.path);
		out << "v0.4.9 is out: clans!\nSecond line\n";
	}
	Server::Options options;
	options.newsFile = news.path.string();
	Fixture f{ options };
	JoinAs(f, 1, "Alice", 0xA11CE);
	CHECK(Has(Lines(Received(f, 1)), "[News] v0.4.9 is out: clans! (more: !news)"));
	f.fake->Deliver(1, Chat("!news"));
	CHECK(Has(Lines(Received(f, 1)), "[News] Second line"));
}

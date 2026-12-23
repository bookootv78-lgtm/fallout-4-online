// Fallout 4 Online: the friends list, the item and place lines and the help panel (src/game/ChatFriends.h,
// ChatHudRules::HelpAsk).

#include "Test.h"

#include "ChatEvents.h"
#include "game/ChatFriends.h"
#include "game/ChatHudRules.h"

using ChatFriends::Kind;

TEST("chat friends: what a typed line asks for")
{
	using ChatFriends::Parse;
	CHECK(Parse("/friend amy").kind == Kind::kFriend);
	CHECK(Parse("/friend amy").rest == "amy");
	CHECK(Parse("/FRIEND  Amy Lee ").rest == "Amy Lee");
	CHECK(Parse("/unfriend amy").kind == Kind::kUnfriend);
	CHECK(Parse("/unfriend").kind == Kind::kUsage);
	CHECK(Parse("/friends").kind == Kind::kList);
	CHECK(Parse("/friend").kind == Kind::kList);
	CHECK(Parse("/item stim").kind == Kind::kItem);
	CHECK(Parse("/item stim").rest == "stim");
	CHECK(Parse("/item").kind == Kind::kUsage);
	CHECK(Parse("/loc").kind == Kind::kLocation);
	CHECK(Parse("/where").kind == Kind::kLocation);
	CHECK(Parse("/help").kind == Kind::kHelp);
	for (const auto other : { "", "hello", "/me waves", "/friendly", "!help", "/chat hide", "friend amy" }) {
		CHECK(Parse(other).kind == Kind::kNone);
	}
}

TEST("chat friends: the list says who is on now, whatever the capitals of their names")
{
	const std::set<std::string> friends{ "amy", "bob", "carol" };
	CHECK(ChatFriends::Has(friends, "Amy"));
	CHECK(ChatFriends::Has(friends, " bob "));
	CHECK(!ChatFriends::Has(friends, "dave"));
	CHECK(!ChatFriends::Has(friends, ""));
	const auto listed = ChatFriends::List(friends, { "Carol", "AMY", "dave" });
	CHECK((listed.online == std::vector<std::string>{ "amy", "carol" }));
	CHECK((listed.offline == std::vector<std::string>{ "bob" }));
	CHECK(ChatFriends::Joined(listed.online) == "amy, carol");
	CHECK(ChatFriends::Joined({}).empty());
	// Kept as the ignore list is: a name a line.
	CHECK((ChatSocial::ParseIgnored(ChatSocial::FormatIgnored(friends)) == friends));
}

TEST("chat friends: the news of a player joining or leaving says who; any other line says nobody")
{
	using ChatFriends::CameOrWent;
	REQUIRE(CameOrWent("amy joined (3 online)."));
	CHECK(CameOrWent("amy joined (3 online).")->name == "amy");
	CHECK(CameOrWent("amy joined (3 online).")->joined);
	REQUIRE(CameOrWent("Amy Lee left (1 online)."));
	CHECK(CameOrWent("Amy Lee left (1 online).")->name == "Amy Lee");
	CHECK(!CameOrWent("Amy Lee left (1 online).")->joined);
	// As the server writes them.
	CHECK(CameOrWent(ChatEvents::Joined("bob", 12))->name == "bob");
	CHECK(CameOrWent(ChatEvents::Left("bob", 11))->name == "bob");
	CHECK(!CameOrWent("amy reached level 8!"));
	CHECK(!CameOrWent("amy joined the party."));
	CHECK(!CameOrWent(" joined (3 online)."));
	CHECK(!CameOrWent(""));
}

TEST("chat friends: /item finds the one item meant, and none when two fit")
{
	const std::vector<std::string> carried{ "Stimpak", "Purified Water", "Dirty Water", "10mm Round", "Nuka-Cola" };
	using ChatFriends::FindItem;
	CHECK((FindItem(carried, "stimpak") == std::optional<std::size_t>{ 0 }));
	CHECK((FindItem(carried, "STIM") == std::optional<std::size_t>{ 0 }));
	CHECK((FindItem(carried, "cola") == std::optional<std::size_t>{ 4 }));  // the only one holding it
	CHECK((FindItem(carried, "dirty") == std::optional<std::size_t>{ 2 }));
	CHECK(!FindItem(carried, "water"));  // two hold it
	CHECK(!FindItem(carried, "fat man"));
	CHECK(!FindItem(carried, ""));
	CHECK(!FindItem({}, "stim"));
	// A whole name wins over one that only starts so.
	CHECK((FindItem({ "Nuka-Cola Quantum", "Nuka-Cola" }, "nuka-cola") == std::optional<std::size_t>{ 1 }));
	CHECK(ChatFriends::ItemLine("Stimpak", 3) == "[Item] Stimpak x3");
	CHECK(ChatFriends::ItemLine("Fat Man", 1) == "[Item] Fat Man");
	CHECK(ChatFriends::LocationLine("Sanctuary Hills") == "[Location] I'm at Sanctuary Hills.");
}

TEST("chat box: the help panel has a page for each part, buttons for the pages while the box is open, else a hint")
{
	std::set<std::string> texts;
	for (std::size_t page = 0; page < ChatHudRules::HELP_PAGES; ++page) {
		const auto open = ChatHudRules::HelpAsk(page, true, "Y");
		CHECK(!open.text.empty());
		texts.insert(open.text);
		CHECK(open.buttons.size() == ChatHudRules::HELP_PAGES + 1);
		CHECK(open.clicks.size() == open.buttons.size());
		CHECK(open.clicks.front() == ChatHudRules::Click::kHelp);
		CHECK(open.clicks.back() == ChatHudRules::Click::kClose);
		CHECK(open.buttons.back() == "Close");
		CHECK(open.hint.empty());
		const auto idle = ChatHudRules::HelpAsk(page, false, "Y");
		CHECK(idle.text == open.text);
		CHECK(idle.buttons.empty());
		CHECK(idle.hint == "Press Y for more help pages");
	}
	CHECK(texts.size() == ChatHudRules::HELP_PAGES);  // each page its own
	CHECK(ChatHudRules::HelpAsk(99, true, "Y").text == ChatHudRules::HelpAsk(0, true, "Y").text);
	// A page's button says which page: the buttons' targets are numbered in order.
	const auto open = ChatHudRules::HelpAsk(0, true, "Y");
	const auto targets = ChatHudRules::ButtonTargets(30.0, std::vector<double>(open.buttons.size(), 50.0), open.clicks, 0);
	REQUIRE(targets.size() == open.buttons.size());
	for (std::size_t i = 0; i < ChatHudRules::HELP_PAGES; ++i) {
		CHECK(targets[i].click == ChatHudRules::Click::kHelp);
		CHECK(targets[i].player == i);
	}
	// Over the talk, with the box idle, it shows.
	const auto panel = ChatHudRules::BuildTyping({}, std::nullopt, false, {}, "Y", {}, {}, ChatHudRules::HelpAsk(1, false, "Y"));
	REQUIRE(panel);
	REQUIRE(panel->ask);
	CHECK(panel->ask->text.starts_with("Channels:"));
}

TEST("chat friends: a quest line says the quest and what it asks for, without the game's own marks")
{
	using ChatFriends::QuestLine;
	CHECK(QuestLine("The First Step", "Talk to Sturges") == "[Quest] The First Step: Talk to Sturges");
	CHECK(QuestLine("Out of Time", "Follow <Alias=Dogmeat> to the garage") == "[Quest] Out of Time: Follow  to the garage");
	CHECK(QuestLine("Out of Time", "") == "[Quest] Out of Time");
	CHECK(QuestLine("Out of Time", "<Alias=Dogmeat>") == "[Quest] Out of Time");
	CHECK(QuestLine("Out of Time", "  Go home  ") == "[Quest] Out of Time: Go home");
	const std::vector<std::string> quests{ "Out of Time", "The First Step", "When Freedom Calls" };
	using ChatFriends::FindQuest;
	CHECK((FindQuest(quests, "") == std::optional<std::size_t>{ 0 }));
	CHECK((FindQuest(quests, "first") == std::optional<std::size_t>{ 1 }));
	CHECK((FindQuest(quests, "FREEDOM") == std::optional<std::size_t>{ 2 }));
	CHECK(!FindQuest(quests, "railroad"));
	CHECK(!FindQuest({}, ""));
}

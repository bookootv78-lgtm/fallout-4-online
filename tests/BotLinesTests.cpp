#include "BotLines.h"

#include "Test.h"

TEST("bot lines: a recorded line names its info, response and voice by plugin")
{
	const auto e = BotLines::Parse("ImDarlene.esp|00ABCD|2|ImDarlene.esp|000F12|  Well, that was close. \r");
	REQUIRE(e);
	CHECK(e->infoPlugin == "ImDarlene.esp");
	CHECK(e->info == 0xABCD);
	CHECK(e->response == 2);
	CHECK(e->voicePlugin == "ImDarlene.esp");
	CHECK(e->voiceType == 0xF12);
	CHECK(e->text == "Well, that was close.");
}

TEST("bot lines: blank lines and comments are nothing, words alone are typed, a bar in the words stays")
{
	CHECK(!BotLines::Parse(""));
	CHECK(!BotLines::Parse("   \r\n"));
	CHECK(!BotLines::Parse("# a comment"));
	CHECK(!BotLines::Parse("|||||"));
	const auto plain = BotLines::Parse("hello there");
	REQUIRE(plain);
	CHECK(plain->text == "hello there");
	CHECK(plain->infoPlugin.empty());
	const auto typed = BotLines::Parse("|||||left | right");
	REQUIRE(typed);
	CHECK(typed->text == "left | right");
	const auto bom = BotLines::Parse("\xEF\xBB\xBFhi");
	REQUIRE(bom);
	CHECK(bom->text == "hi");
}

TEST("bot lines: a badly named recorded line is skipped whole")
{
	CHECK(!BotLines::Parse("A.esp|XYZ|1|A.esp|12|text"));
	CHECK(!BotLines::Parse("A.esp|12|0|A.esp|12|text"));
	CHECK(!BotLines::Parse("A.esp|12|256|A.esp|12|text"));
	CHECK(!BotLines::Parse("|12|1|A.esp|12|text"));
	CHECK(!BotLines::Parse("A.esp|12|1||12|text"));
	CHECK(!BotLines::Parse("A.esp|12|1|A.esp||text"));
}

TEST("bot lines: forms are numbered as the session numbers them, full and light plugins")
{
	const auto session = FormIds::Table::Of({ "Fallout4.esm", "ImDarlene.esp", std::string(Protocol::LIGHT_PLUGINS), "Lux.esl", "Ted.esl" });
	const auto full = BotLines::ToLine(*BotLines::Parse("imdarlene.ESP|FF00ABCD|2|ImDarlene.esp|000F12|Hi"), session);
	CHECK(full.info == 0x0100ABCD);  // the top byte given is ignored: the session's place is used
	CHECK(full.response == 2);
	CHECK(full.voiceType == 0x01000F12);
	CHECK(full.text == "Hi");
	CHECK(full.speaker == 0);
	const auto light = BotLines::ToLine(*BotLines::Parse("Ted.esl|801|1|Ted.esl|802|Ugh"), session);
	CHECK(light.info == 0xFE001801);
	CHECK(light.voiceType == 0xFE001802);
}

TEST("bot lines: a line whose plugin the session lacks, or with no table yet, is typed only")
{
	const auto session = FormIds::Table::Of({ "Fallout4.esm" });
	const auto missing = BotLines::ToLine(*BotLines::Parse("ImDarlene.esp|ABCD|2|ImDarlene.esp|F12|Hi"), session);
	CHECK(missing.info == 0);
	CHECK(missing.response == 0);
	CHECK(missing.voiceType == 0);
	CHECK(missing.text == "Hi");
	const auto none = BotLines::ToLine(*BotLines::Parse("ImDarlene.esp|ABCD|2|ImDarlene.esp|F12|Hi"), FormIds::Table{});
	CHECK(none.info == 0);
	const auto typed = BotLines::ToLine(*BotLines::Parse("just words"), session);
	CHECK(typed.info == 0);
	CHECK(typed.text == "just words");
}

TEST("bot lines: a line for the text chat, and events as JSON")
{
	const auto chat = BotLines::Parse("chat:  anyone near Diamond City? ");
	REQUIRE(chat);
	CHECK(chat->chat);
	CHECK(chat->text == "anyone near Diamond City?");
	CHECK(!BotLines::Parse("chat:   "));
	CHECK(!BotLines::Parse("hello")->chat);
	CHECK(BotLines::Event("chat", 3, "Sam", "he said \"hi\"\n") == "{\"t\":\"chat\",\"id\":3,\"name\":\"Sam\",\"text\":\"he said \\\"hi\\\"\\n\"}");
	CHECK(BotLines::Event("welcome", 2) == "{\"t\":\"welcome\",\"id\":2}");
	CHECK(BotLines::Json("a\\b\x01") == "\"a\\\\b\\u0001\"");
}

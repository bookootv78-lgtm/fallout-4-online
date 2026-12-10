// Fallout 4 Online: a public server's mod rules (common/ModRules.h, Server::Options::modRules): who is let in by the
// plugins and F4SE DLLs their hello names, on its own, on the wire, and through a real server.

#include "ServerFixture.h"

#include "ModRules.h"

using namespace TestServer;
using namespace std::chrono_literals;

namespace
{
	const auto RULES = ModRules::Parse(
		"\xEF\xBB\xBF# a comment\r\n"
		"require Fallout4.esm\r\n"
		"require Unofficial Fallout 4 Patch.esp  # UFO4P\r\n"
		"allow cc*.esl\r\n"
		"dll Addictol.dll\r\n"
		"nonsense line\r\n");

	const std::vector<std::string> GOOD{ "Fallout4.esm", "unofficial fallout 4 patch.esp", std::string{ Protocol::LIGHT_PLUGINS }, "ccBGSFO4044-HellfirePowerArmor.esl" };

	std::optional<std::string> Refusal(Fixture& a_f, PeerId a_peer, const Protocol::Hello& a_hello)
	{
		a_f.fake->Connect(a_peer);
		a_f.fake->Deliver(a_peer, Protocol::Encode(a_hello));
		const auto packet = a_f.fake->WaitFor(a_peer, Type(MT::kReject));
		const auto reject = packet ? Protocol::DecodeReject(*packet) : std::nullopt;
		return reject ? std::optional{ reject->reason } : std::nullopt;
	}
}

TEST("mod rules: the file's required, allowed and DLL lines are read, comments and other lines left out")
{
	CHECK(RULES.required == (std::vector<std::string>{ "Fallout4.esm", "Unofficial Fallout 4 Patch.esp" }));
	CHECK(RULES.allowed == std::vector<std::string>{ "cc*.esl" });
	CHECK(RULES.dlls == std::vector<std::string>{ "Addictol.dll" });
	CHECK(ModRules::Parse("# nothing\n").Empty());
	CHECK(ModRules::Matches("cc*.esl", "ccBGSFO4044-HellfirePowerArmor.ESL"));
	CHECK(!ModRules::Matches("cc*.esl", "ccFoo.esp"));
	CHECK(!ModRules::Matches("cc*.esl", "c.esl"));
}

TEST("mod rules: a joiner with the required mods and only allowed ones is let in; missing or extra mods are named")
{
	CHECK(!ModRules::Check(RULES, GOOD, { "F4Multiplayer.dll", "addictol.DLL" }, true, Protocol::LIGHT_PLUGINS));
	const auto missing = ModRules::Check(RULES, { "Fallout4.esm" }, {}, true, Protocol::LIGHT_PLUGINS);
	REQUIRE(missing);
	CHECK(*missing == "Blocked: doesn't have required mods (Unofficial Fallout 4 Patch.esp)");
	auto withExtra = GOOD;
	withExtra.push_back("SomeCheat.esp");
	const auto extra = ModRules::Check(RULES, withExtra, { "Speedhack.dll" }, true, Protocol::LIGHT_PLUGINS);
	REQUIRE(extra);
	CHECK(*extra == "Blocked: has unregistered mods (SomeCheat.esp, Speedhack.dll)");
	// A game older than the check sends no DLLs: judged on its plugins alone.
	CHECK(!ModRules::Check(RULES, GOOD, {}, false, Protocol::LIGHT_PLUGINS));
	// Many: the first few named.
	std::vector<std::string> many = GOOD;
	for (int i = 0; i < 9; ++i) {
		many.push_back(std::format("Extra{}.esp", i));
	}
	const auto named = ModRules::Check(RULES, many, {}, true, Protocol::LIGHT_PLUGINS);
	REQUIRE(named);
	CHECK(named->ends_with("Extra5.esp and 3 more)"));
}

TEST("mod rules: a hello carries its DLLs after everything else; one without them still reads")
{
	auto hello = Fixture::MakeHello("Alice");
	hello.plugins = GOOD;
	CHECK(!Protocol::DecodeHello(Protocol::Encode(hello))->dllsSent);
	hello.dlls = { "F4Multiplayer.dll", "Addictol.dll" };
	hello.dllsSent = true;
	const auto read = Protocol::DecodeHello(Protocol::Encode(hello));
	REQUIRE(read);
	CHECK(read->dllsSent);
	CHECK(read->dlls == hello.dlls);
	CHECK(read->plugins == GOOD);
}

TEST("mod rules: the server blocks a joiner missing required mods or with unregistered ones, and lets the right setup in")
{
	Server::Options options;
	options.modRules = RULES;
	Fixture f{ options };

	auto missing = Fixture::MakeHello("Alice");
	missing.plugins = { "Fallout4.esm" };
	const auto first = Refusal(f, 1, missing);
	REQUIRE(first);
	CHECK(first->starts_with("Blocked: doesn't have required mods"));

	auto extra = Fixture::MakeHello("Bob");
	extra.plugins = GOOD;
	extra.dlls = { "Speedhack.dll" };
	extra.dllsSent = true;
	const auto second = Refusal(f, 2, extra);
	REQUIRE(second);
	CHECK(*second == "Blocked: has unregistered mods (Speedhack.dll)");

	auto good = Fixture::MakeHello("Carol");
	good.plugins = GOOD;
	good.dlls = { "F4Multiplayer.dll", "Addictol.dll" };
	good.dllsSent = true;
	CHECK(f.Join(3, good).has_value());
}

// Fallout 4 Online: the looks a server's keeper approves for stand-ins (common/ApprovedLooks.h, --looks-file).

#include "Test.h"

#include "ApprovedLooks.h"
#include "Protocol.h"

TEST("approved looks: the file's lines are a plugin and a form ID, each once, comments and bad lines left out")
{
	const auto entries = ApprovedLooks::Parse("\xEF\xBB\xBF# the server's characters\r\n"
											  "Nuclear Flare Lux Companion.esp|01584B   # Lux\r\n"
											  "  Darlene.esm | 0A002E2C \n"
											  "Darlene.esm|002E2C\n"
											  "NoBar.esp\n|000001\nZero.esp|000000\nBad.esp|xyz\nLong.esp|123456789\n");
	REQUIRE(entries.size() == 2);
	CHECK((entries[0] == ApprovedLooks::Entry{ "Nuclear Flare Lux Companion.esp", 0x01584B }));
	CHECK((entries[1] == ApprovedLooks::Entry{ "Darlene.esm", 0x002E2C }));  // the load-order byte is left out; the same form once
	CHECK(ApprovedLooks::Parse("").empty());
	std::string many;
	for (int i = 1; i <= 40; ++i) {
		many += std::format("Mod.esp|{:06X}\n", i);
	}
	CHECK(ApprovedLooks::Parse(many).size() == ApprovedLooks::MAX);
	static_assert(ApprovedLooks::MAX == Protocol::MAX_APPROVED_LOOKS);
}

TEST("approved looks: the session numbers them by its own plugins, and leaves out a plugin it has not")
{
	const auto session = FormIds::Table::Of({ "Fallout4.esm", "Darlene.esm", std::string{ Protocol::LIGHT_PLUGINS }, "Small.esl" });
	const std::vector<ApprovedLooks::Entry> entries{ { "darlene.ESM", 0x002E2C }, { "Missing.esp", 0x000801 }, { "Small.esl", 0x000805 }, { "Small.esl", 0x012345 } };
	const auto looks = ApprovedLooks::InSession(entries, session);
	// A light plugin numbers 12 bits: a form past them is cut to them, as a game's own load of it would be.
	REQUIRE(looks.size() == 3);
	CHECK(looks[0] == 0x01002E2C);
	CHECK(looks[1] == 0xFE000805);
	CHECK(looks[2] == 0xFE000345);
	CHECK(ApprovedLooks::InSession(entries, FormIds::Table{}).empty());
	CHECK(ApprovedLooks::Has(looks, 0x01002E2C));
	CHECK(!ApprovedLooks::Has(looks, 0x0020A578));
	CHECK(!ApprovedLooks::Has(looks, 0));
}

TEST("approved looks: the message holds what was sent, and one too long or cut short is refused")
{
	const Protocol::ApprovedLooks sent{ { 0x01002E2C, 0xFE000805 } };
	const auto packet = Protocol::Encode(sent);
	const auto back = Protocol::DecodeApprovedLooks(packet);
	REQUIRE(back.has_value());
	CHECK(*back == sent);
	CHECK(Protocol::DecodeApprovedLooks(Protocol::Encode(Protocol::ApprovedLooks{}))->looks.empty());
	auto cut = packet;
	cut.pop_back();
	CHECK(!Protocol::DecodeApprovedLooks(cut));
	auto more = packet;
	more[3] = static_cast<std::uint8_t>(Protocol::MAX_APPROVED_LOOKS + 1);  // after the 3-byte type (255 + two bytes)
	CHECK(!Protocol::DecodeApprovedLooks(more));
	Protocol::ApprovedLooks crowd;
	crowd.looks.assign(Protocol::MAX_APPROVED_LOOKS + 5, 0x01000801);
	CHECK(Protocol::DecodeApprovedLooks(Protocol::Encode(crowd))->looks.size() == Protocol::MAX_APPROVED_LOOKS);
}

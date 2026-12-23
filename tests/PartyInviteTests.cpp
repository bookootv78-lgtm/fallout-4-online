// Fallout 4 Online: the party invite line the server writes and the chat box reads (common/PartyInvite.h).

#include "Test.h"

#include "PartyInvite.h"

TEST("party invite: the server's line, and the chat box reading who it is from")
{
	const auto line = PartyInvite::Line("amy");
	CHECK(line == "amy invites you to their party: type !party accept within 2 minutes.");
	CHECK(PartyInvite::InviterOf(line) == std::optional<std::string>{ "amy" });
	CHECK(PartyInvite::InviterOf(PartyInvite::Line("Vault Dweller 2")) == std::optional<std::string>{ "Vault Dweller 2" });
	CHECK(!PartyInvite::InviterOf("amy joined your party."));
	CHECK(!PartyInvite::InviterOf(std::string{ PartyInvite::TAIL }));  // nobody named
	CHECK(!PartyInvite::InviterOf(line + " "));
	CHECK(!PartyInvite::InviterOf(""));
}

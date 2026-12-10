#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

// Fallout 4 Online: parties on a public server (chat: !party invite <n>, !party accept, !party leave). On a server where
// each player has their own story (--own-story), party members who are on the same story quest move it along together
// (their games report its stages to the party alone: kReportPartyStage) and each gets its rewards in full. Pure, so
// tests/PartyTests.cpp tests it on its own.
namespace PartyBook
{
	using Clock = std::chrono::steady_clock;

	constexpr std::size_t MAX_MEMBERS = 4;
	constexpr auto        INVITE_FOR = std::chrono::minutes(2);

	enum class Answer
	{
		kDone,
		kNoInvite,      // accept: nobody invited them (or it ran out)
		kTheirFull,     // the party is full
		kAlreadyIn,     // invite: they are in our party already
		kInAnother,     // invite: they are in another party
		kSelf,
	};

	class Book
	{
	public:
		// a_from invites a_to (a party of a_from's, made for it if they have none).
		Answer Invite(std::uint32_t a_from, std::uint32_t a_to, Clock::time_point a_now)
		{
			if (a_from == a_to) {
				return Answer::kSelf;
			}
			const auto ours = PartyOf(a_from);
			const auto theirs = PartyOf(a_to);
			if (theirs && ours == theirs) {
				return Answer::kAlreadyIn;
			}
			if (theirs) {
				return Answer::kInAnother;
			}
			if (ours && parties.at(*ours).size() >= MAX_MEMBERS) {
				return Answer::kTheirFull;
			}
			invites[a_to] = { a_from, a_now };
			return Answer::kDone;
		}

		// a_player takes the invite they have: into the inviter's party. Who is in it now, on kDone.
		Answer Accept(std::uint32_t a_player, Clock::time_point a_now)
		{
			const auto it = invites.find(a_player);
			if (it == invites.end() || a_now - it->second.at > INVITE_FOR) {
				return Answer::kNoInvite;
			}
			const auto from = it->second.from;
			invites.erase(it);
			if (PartyOf(a_player)) {
				Leave(a_player);
			}
			auto party = PartyOf(from);
			if (!party) {
				party = nextId++;
				parties[*party] = { from };
			}
			auto& members = parties[*party];
			if (members.size() >= MAX_MEMBERS) {
				return Answer::kTheirFull;
			}
			members.push_back(a_player);
			return Answer::kDone;
		}

		// a_player leaves (or left the server). Who stays in the party they were in (empty: none was, or it is over: a
		// party of one is no party).
		std::vector<std::uint32_t> Leave(std::uint32_t a_player)
		{
			invites.erase(a_player);
			std::erase_if(invites, [&](const auto& a_entry) { return a_entry.second.from == a_player; });
			const auto party = PartyOf(a_player);
			if (!party) {
				return {};
			}
			auto& members = parties[*party];
			std::erase(members, a_player);
			auto left = members;
			if (members.size() < 2) {
				parties.erase(*party);
			}
			return left;
		}

		// Everyone in a_player's party, a_player too (empty: no party).
		[[nodiscard]] std::vector<std::uint32_t> MembersOf(std::uint32_t a_player) const
		{
			const auto party = PartyOf(a_player);
			return party ? parties.at(*party) : std::vector<std::uint32_t>{};
		}

		[[nodiscard]] bool Together(std::uint32_t a_a, std::uint32_t a_b) const
		{
			const auto party = PartyOf(a_a);
			return a_a != a_b && party && party == PartyOf(a_b);
		}

		[[nodiscard]] std::optional<std::uint32_t> InviterOf(std::uint32_t a_player) const
		{
			const auto it = invites.find(a_player);
			return it != invites.end() ? std::optional{ it->second.from } : std::nullopt;
		}

		[[nodiscard]] std::size_t Count() const { return parties.size(); }

	private:
		struct Invite_
		{
			std::uint32_t     from = 0;
			Clock::time_point at{};
		};

		[[nodiscard]] std::optional<std::uint32_t> PartyOf(std::uint32_t a_player) const
		{
			for (const auto& [id, members] : parties) {
				if (std::ranges::find(members, a_player) != members.end()) {
					return id;
				}
			}
			return std::nullopt;
		}

		std::map<std::uint32_t, std::vector<std::uint32_t>> parties;
		std::map<std::uint32_t, Invite_>                    invites;  // invitee -> who asked, when
		std::uint32_t                                       nextId = 1;
	};
}

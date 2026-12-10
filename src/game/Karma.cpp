#include "game/Karma.h"

#include "KarmaBook.h"
#include "Text.h"
#include "game/Companions.h"
#include "game/Hud.h"
#include "game/Online.h"
#include "game/Puppets.h"
#include "game/QuestActors.h"
#include "game/SaveGuard.h"
#include "game/StageRules.h"
#include "net/Session.h"

#include <algorithm>
#include <chrono>
#include <deque>
#include <format>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace Karma
{
	namespace
	{
		using Clock = std::chrono::steady_clock;
		using namespace std::chrono_literals;

		// How far people notice what our player does (game units: 2500 is about 35 m), and how far when our player sneaks.
		constexpr float SEE_RANGE = 2500.0f;
		constexpr float SEE_RANGE_SNEAKING = 1200.0f;
		// How far around our player the hostility of actors is watched (who was calm before our player's first blow).
		constexpr float WATCH_RANGE = 6000.0f;
		// An attack waits this long before it's reported: if the victim dies meanwhile it's a murder, told once.
		constexpr auto ASSAULT_WAIT = 5s;
		// A killing within this long of an attack on someone calm is a murder.
		constexpr auto MURDER_AFTER_ASSAULT = 5min;
		// One karma line to the server at most this often (the server holds a player to 5 chat lines in 10 s).
		constexpr auto SEND_EVERY = 3s;
		constexpr std::size_t MAX_QUEUED = 20;
		constexpr std::size_t MAX_WITNESSES_SENT = 12;

		std::mutex                 inboxLock;
		std::vector<std::uint32_t> hitInbox, killInbox;

		bool              helloSent = false;
		bool              active = false;  // the server answered "!kr hi"
		std::deque<std::string> queue;
		Clock::time_point lastSent{};
		Clock::time_point lastWatch{}, lastPlace{}, lastAffinity{};

		// What each actor around our player was like lately: when last seen calm, and since when hostile.
		struct Seen
		{
			Clock::time_point calm{};
			Clock::time_point hostile{};  // the start of this hostile spell (none: calm now)
		};
		std::unordered_map<std::uint32_t, Seen> seen;

		struct Pending
		{
			Clock::time_point          at{};
			std::vector<std::uint32_t> witnesses;
		};
		std::unordered_map<std::uint32_t, Pending>           assaults;  // attacks on calm people, waiting ASSAULT_WAIT
		std::unordered_map<std::uint32_t, Clock::time_point> attacked;  // calm people our player attacked (reported or not)

		std::uint32_t place = 0;      // the community our player is in
		std::string   placeName;
		std::uint8_t  tier = 0;       // how it sees our player
		int           charismaApplied = 0;

		std::uint32_t follower = 0;   // the follower whose affinity is watched
		float         affinityBase = 0.0f;

		std::unordered_map<std::uint32_t, Clock::time_point> explained;  // followers let go of or refused for karma

		void Queue(std::string a_line)
		{
			if (queue.size() < MAX_QUEUED) {
				queue.push_back(std::move(a_line));
			}
		}

		// The place under the Commonwealth (or an add-on's world) the reference is in: Diamond City, Goodneighbor,
		// Sanctuary Hills. Null in the wilds (the world's own location), where there's nobody to tell.
		RE::BGSLocation* CommunityOf(const RE::TESObjectREFR* a_ref)
		{
			auto location = a_ref ? a_ref->GetCurrentLocation() : nullptr;
			if (!location || !location->parentLoc) {
				return nullptr;
			}
			for (int depth = 0; location->parentLoc && location->parentLoc->parentLoc && depth < 16; ++depth) {
				location = location->parentLoc;
			}
			return location;
		}

		// Someone who can talk: their race has dialogue (people, ghouls, super mutants, robots that speak; never animals
		// or creatures).
		bool Talks(const RE::Actor* a_actor)
		{
			return a_actor && a_actor->race && (static_cast<std::uint32_t>(a_actor->race->data.flags) & QuestActors::RACE_ALLOWS_DIALOGUE) != 0;
		}

		bool OurFollower(const RE::Actor* a_actor)
		{
			const auto following = Companions::Following();
			return following && a_actor == following;
		}

		// Who sees our player now: people close by, alive, not fighting our player, with a line of sight. Our own follower
		// counts (the server tells them apart). a_except: the victim of a murder (dead: sees nothing).
		std::vector<std::uint32_t> Witnesses(std::uint32_t a_except)
		{
			std::vector<std::uint32_t> out;
			const auto                 player = RE::PlayerCharacter::GetSingleton();
			const auto                 lists = RE::ProcessLists::GetSingleton();
			if (!player || !lists) {
				return out;
			}
			const float range = player->IsSneaking() ? SEE_RANGE_SNEAKING : SEE_RANGE;
			for (const auto& handle : lists->highActorHandles) {
				const auto ptr = handle.get();
				const auto actor = ptr.get();
				if (!actor || actor == player || actor->GetFormID() == a_except || actor->IsDead(false) || actor->IsDisabled() || !actor->Get3D() ||
					Puppets::IsPuppet(actor) || !Talks(actor)) {
					continue;
				}
				if (actor->data.location.GetDistance(player->data.location) > range) {
					continue;
				}
				if (!OurFollower(actor) && actor->GetHostileToActor(player)) {
					continue;  // fighting us: they won't be telling the town
				}
				bool picked = false;
				if (!player->HasLOSToTarget(actor, &picked)) {
					continue;
				}
				out.push_back(actor->GetFormID());
				if (out.size() >= MAX_WITNESSES_SENT) {
					break;
				}
			}
			return out;
		}

		void SendDeed(char a_act, std::uint32_t a_victim, const std::vector<std::uint32_t>& a_witnesses)
		{
			if (!active || place == 0 || a_witnesses.empty()) {
				REX::DEBUG("Karma: {} on {:08X}, seen by nobody who could tell{}", a_act == 'm' ? "murder" : "attack", a_victim, place == 0 ? " (in the wilds)" : "");
				return;
			}
			std::string line = std::format("!kr d {} {:X} {:X}", a_act, a_victim, place);
			for (const auto witness : a_witnesses) {
				line += std::format(" {:X}", witness);
			}
			REX::INFO("Karma: {} on {:08X} in {:08X}, seen by {} people", a_act == 'm' ? "murder" : "attack", a_victim, place, a_witnesses.size());
			Queue(std::move(line));
		}

		// Whether the actor was calm (not hostile to our player) at our player's blow at a_at.
		bool WasCalm(std::uint32_t a_refId, Clock::time_point a_at)
		{
			const auto it = seen.find(a_refId);
			if (it == seen.end() || it->second.calm == Clock::time_point{} || a_at - it->second.calm > 2s) {
				return false;
			}
			// Hostile only since about our blow (it made them so), or not at all.
			return it->second.hostile == Clock::time_point{} || it->second.hostile + 500ms >= a_at;
		}

		// A victim that counts: someone who talks, not a friend, not a follower (ours or a friend's).
		bool Counts(const RE::Actor* a_actor)
		{
			return a_actor && !a_actor->IsPlayerRef() && Talks(a_actor) && !Puppets::IsPuppet(a_actor) && !OurFollower(a_actor) && !Companions::FollowsFriend(a_actor->GetFormID());
		}

		void Watch(Clock::time_point a_now)
		{
			if (a_now - lastWatch < 250ms) {
				return;
			}
			lastWatch = a_now;
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto lists = RE::ProcessLists::GetSingleton();
			if (!player || !lists) {
				return;
			}
			for (const auto& handle : lists->highActorHandles) {
				const auto ptr = handle.get();
				const auto actor = ptr.get();
				if (!actor || actor == player || actor->IsDead(false) || !actor->Get3D() || actor->data.location.GetDistance(player->data.location) > WATCH_RANGE) {
					continue;
				}
				auto& entry = seen[actor->GetFormID()];
				if (actor->GetHostileToActor(player)) {
					if (entry.hostile == Clock::time_point{}) {
						entry.hostile = a_now;
					}
				} else {
					entry.calm = a_now;
					entry.hostile = {};
				}
			}
			if (seen.size() > 2000) {
				std::erase_if(seen, [&](const auto& a_entry) { return a_now - (std::max)(a_entry.second.calm, a_entry.second.hostile) > 5min; });
			}
			std::erase_if(attacked, [&](const auto& a_entry) { return a_now - a_entry.second > MURDER_AFTER_ASSAULT; });
		}

		void TakeHits(Clock::time_point a_now)
		{
			std::vector<std::uint32_t> hits, kills;
			{
				std::scoped_lock l{ inboxLock };
				hits.swap(hitInbox);
				kills.swap(killInbox);
			}
			for (const auto id : hits) {
				if (attacked.contains(id) || !WasCalm(id, a_now)) {
					continue;  // already counted, or they were fighting us
				}
				const auto actor = SaveGuard::LookUp<RE::Actor>(id);
				if (!Counts(actor)) {
					continue;
				}
				attacked[id] = a_now;
				assaults[id] = { a_now, Witnesses(0) };
				if (const auto victim = std::ranges::find(assaults[id].witnesses, id); victim == assaults[id].witnesses.end()) {
					assaults[id].witnesses.push_back(id);  // they saw who hit them
				}
			}
			for (const auto id : kills) {
				const auto wasAttacked = attacked.contains(id);
				if (!wasAttacked && !WasCalm(id, a_now)) {
					continue;
				}
				const auto actor = SaveGuard::LookUp<RE::Actor>(id);
				if (!wasAttacked && !Counts(actor)) {
					continue;
				}
				auto witnesses = Witnesses(id);
				if (const auto it = assaults.find(id); it != assaults.end()) {
					for (const auto w : it->second.witnesses) {
						if (w != id && std::ranges::find(witnesses, w) == witnesses.end() && witnesses.size() < MAX_WITNESSES_SENT) {
							witnesses.push_back(w);  // who saw the first blow saw it too
						}
					}
					assaults.erase(it);
				}
				attacked.erase(id);
				SendDeed('m', id, witnesses);
			}
			for (auto it = assaults.begin(); it != assaults.end();) {
				if (a_now - it->second.at < ASSAULT_WAIT) {
					++it;
					continue;
				}
				SendDeed('a', it->first, it->second.witnesses);
				it = assaults.erase(it);
			}
		}

		void SetCharisma(int a_penalty)
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto values = RE::ActorValue::GetSingleton();
			if (!player || !values || !values->charisma || a_penalty == charismaApplied) {
				return;
			}
			// A temporary modifier: never written into a save, so a crash can't leave it on.
			static_cast<RE::ActorValueOwner&>(*player).ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, *values->charisma, static_cast<float>(charismaApplied - a_penalty));
			REX::INFO("Karma: Charisma {} here ({})", -a_penalty, placeName);
			charismaApplied = a_penalty;
		}

		void ShowStanding(std::uint8_t a_tier, bool a_arriving)
		{
			const auto old = tier;
			tier = a_tier;
			SetCharisma(a_tier);  // 1, 2 or 3 down: wary, distrusted, hated
			if (a_tier == 0 || (!a_arriving && a_tier <= old)) {
				return;
			}
			static constexpr std::string_view KEYS[] = { "", "online.karma_wary", "online.karma_distrusted", "online.karma_hated" };
			if (a_tier < std::size(KEYS) && Hud::IsSettled()) {
				Hud::Notify(Text::Format(KEYS[a_tier], { { "place", placeName.empty() ? Text::Get("online.karma_here") : placeName } }));
			}
		}

		void TrackPlace(Clock::time_point a_now)
		{
			if (a_now - lastPlace < 2s) {
				return;
			}
			lastPlace = a_now;
			const auto     player = RE::PlayerCharacter::GetSingleton();
			const auto     community = CommunityOf(player);
			const auto     id = community ? community->GetFormID() : 0u;
			if (id == place) {
				return;
			}
			place = id;
			placeName = community ? std::string{ RE::TESFullName::GetFullName(*community) } : std::string{};
			placeName.erase(std::remove_if(placeName.begin(), placeName.end(), [](char c) { return c == '<' || c == '>'; }), placeName.end());
			tier = 0;
			SetCharisma(0);  // until the server says how this place sees us
			if (active) {
				Queue(id == 0 ? std::string{ "!kr at 0" } : std::format("!kr at {:X} {}", id, placeName.substr(0, Karma::MAX_NAME)));
			}
		}

		void TrackAffinity(Clock::time_point a_now)
		{
			if (a_now - lastAffinity < 2s) {
				return;
			}
			lastAffinity = a_now;
			const auto companion = Companions::Following();
			const auto info = RE::TESForm::GetFormByID<RE::ActorValueInfo>(StageRules::CA_AFFINITY);
			if (!companion || !info) {
				follower = 0;
				return;
			}
			const float value = static_cast<RE::ActorValueOwner&>(*companion).GetActorValue(*info);
			if (companion->GetFormID() != follower) {
				follower = companion->GetFormID();
				affinityBase = value;
				return;
			}
			const int delta = static_cast<int>(value - affinityBase);
			if (delta >= 5 || delta <= -5) {
				affinityBase = value;
				if (active && Companions::Ours(follower)) {
					REX::INFO("Karma: {:08X}'s affinity moved {:+}", follower, delta);
					Queue(std::format("!kr af {:X} {}", follower, delta));
				}
			}
		}
	}

	void Frame()
	{
		if (Session::GetStatus().link != Session::Status::Link::kJoined) {
			return;
		}
		const auto now = Clock::now();
		if (!helloSent) {
			helloSent = true;
			Online::SendChat("!kr hi");  // a server with karma answers; one without says it doesn't know the command, once
			lastSent = now;
		}
		Watch(now);
		TrackPlace(now);
		if (active) {
			TakeHits(now);
			TrackAffinity(now);
		} else {
			std::scoped_lock l{ inboxLock };
			hitInbox.clear();
			killInbox.clear();
		}
		if (!queue.empty() && now - lastSent >= SEND_EVERY) {
			lastSent = now;
			Online::SendChat(queue.front());
			queue.pop_front();
		}
		std::erase_if(explained, [&](const auto& a_entry) { return now - a_entry.second > 30s; });
	}

	void OnOwnHit(std::uint32_t a_refId)
	{
		std::scoped_lock l{ inboxLock };
		if (hitInbox.size() < 256) {
			hitInbox.push_back(a_refId);
		}
	}

	void OnOwnKill(std::uint32_t a_refId)
	{
		std::scoped_lock l{ inboxLock };
		if (killInbox.size() < 256) {
			killInbox.push_back(a_refId);
		}
	}

	bool OnServerLine(std::string_view a_text)
	{
		if (!a_text.starts_with(MARK)) {
			return false;
		}
		a_text.remove_prefix(MARK.size());
		const auto hex = [](std::string_view a_word) {
			std::uint32_t value = 0;
			std::from_chars(a_word.data(), a_word.data() + a_word.size(), value, 16);
			return value;
		};
		const auto space = a_text.find(' ');
		const auto word = a_text.substr(0, space);
		const auto rest = space == std::string_view::npos ? std::string_view{} : a_text.substr(space + 1);
		if (word == "ok") {
			if (!active) {
				REX::INFO("Karma: the server keeps karma; reporting");
				active = true;
				if (place != 0) {
					Queue(std::format("!kr at {:X} {}", place, placeName.substr(0, Karma::MAX_NAME)));
				}
			}
		} else if (word == "s") {
			const auto at = rest.find(' ');
			if (at != std::string_view::npos && hex(rest.substr(0, at)) == place && place != 0) {
				std::uint8_t value = 0;
				std::from_chars(rest.data() + at + 1, rest.data() + rest.size(), value);
				ShowStanding((std::min)(value, std::uint8_t{ 3 }), true);
			}
		} else if (word == "q" || word == "n") {
			const auto ref = hex(rest.substr(0, rest.find(' ')));
			REX::INFO("Karma: {:08X} {}", ref, word == "q" ? "had enough of us and left" : "won't join us");
			explained[ref] = Clock::now();
		}
		return true;
	}

	bool Explains(std::uint32_t a_refId)
	{
		return explained.erase(a_refId) != 0;
	}

	void OnOwnDeath()
	{
		SetCharisma(0);
		tier = 0;
		seen.clear();
		assaults.clear();
		attacked.clear();
		{
			std::scoped_lock l{ inboxLock };
			hitInbox.clear();
			killInbox.clear();
		}
		std::erase_if(queue, [](const std::string& a_line) { return a_line.starts_with("!kr d ") || a_line.starts_with("!kr af "); });
		if (active) {
			queue.push_front("!kr dead");
			if (place != 0) {
				queue.push_back(std::format("!kr at {:X} {}", place, placeName.substr(0, Karma::MAX_NAME)));
			}
		}
		REX::INFO("Karma: we died: starting over, nobody knows us");
	}

	void OnGameLoaded()
	{
		charismaApplied = 0;  // a temporary modifier: the loaded world has none of ours
		place = 0;
		tier = 0;
		follower = 0;
		seen.clear();
		assaults.clear();
		attacked.clear();
		lastPlace = {};
	}

	void Reset()
	{
		SetCharisma(0);
		helloSent = false;
		active = false;
		queue.clear();
		place = 0;
		tier = 0;
		follower = 0;
		seen.clear();
		assaults.clear();
		attacked.clear();
		explained.clear();
		std::scoped_lock l{ inboxLock };
		hitInbox.clear();
		killInbox.clear();
	}
}

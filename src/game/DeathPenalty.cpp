#include "game/DeathPenalty.h"

#include "game/AltStart.h"
#include "game/Companions.h"
#include "game/Drops.h"
#include "game/Hud.h"
#include "game/Karma.h"
#include "game/NoTravel.h"
#include "Text.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include <vector>

namespace DeathPenalty
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		enum class Stage
		{
			kIdle,
			kDropping,  // what they carry goes, a few stacks at a time
			kSettling,  // the last drops come to rest (Drops reports them while we are near)
			kReset,     // perks, S.P.E.C.I.A.L., the kit
			kMove,      // Downed moves us (MoveDue)
		};

		constexpr std::uint32_t STACKS_PER_STEP = 8;
		constexpr auto          STEP_EVERY = std::chrono::milliseconds(400);
		constexpr auto          SETTLE_FOR = std::chrono::seconds(4);
		constexpr auto          GIVE_UP_AFTER = std::chrono::seconds(45);  // a pile that never ends (a stack that won't drop)
		constexpr std::int32_t  SPECIAL_POINTS = 21;                        // a new character's to spend on S.P.E.C.I.A.L.

		Stage             stage = Stage::kIdle;
		Clock::time_point began{};
		Clock::time_point nextStep{};
		std::uint32_t     dropped = 0;
		std::uint32_t     deaths = 0;
		std::uint32_t     perksRemoved = 0;

		// Nobody holds the dead character's deeds against the new one: crimes (bounties) forgotten in every faction, the
		// crime alarms raised, and every loaded NPC fighting our player stops (they would go on killing them as they stand).
		void ClearAggro(RE::PlayerCharacter* a_player)
		{
			std::vector<RE::TESFaction*> wanted;
			for (const auto& [faction, gold] : a_player->crimeGoldMap) {
				if (faction && (gold.violent || gold.nonViolent)) {
					wanted.push_back(const_cast<RE::TESFaction*>(faction));
				}
			}
			for (const auto faction : wanted) {
				a_player->SetCrimeGoldValue(faction, true, 0);
				a_player->SetCrimeGoldValue(faction, false, 0);
			}
			RE::Console::ExecuteCommand("Player.StopCombatAlarm");  // (capitals: the console takes any case)
			std::uint32_t calmed = 0;
			if (const auto lists = RE::ProcessLists::GetSingleton()) {
				for (const auto& handle : lists->highActorHandles) {
					const auto ptr = handle.get();
					const auto actor = ptr.get();
					if (!actor || actor == a_player || actor->IsDead(false) || !actor->IsInCombat()) {
						continue;
					}
					if (actor->currentCombatTarget.get().get() == a_player || actor->GetHostileToActor(a_player)) {
						actor->StopCombat();
						++calmed;
					}
				}
			}
			REX::INFO("DeathPenalty: crimes forgotten in {} faction(s), {} NPC(s) stopped fighting us", wanted.size(), calmed);
		}

		// S.P.E.C.I.A.L. back to 1, every perk chart perk gone, and the points to spend again: the level stays.
		void ResetCharacter(RE::PlayerCharacter* a_player)
		{
			perksRemoved = 0;
			if (const auto data = RE::TESDataHandler::GetSingleton()) {
				for (const auto perk : data->GetFormArray<RE::BGSPerk>()) {
					if (perk && perk->data.playable && !perk->data.hidden && !perk->data.trait && a_player->GetPerkRank(perk) > 0) {
						a_player->RemovePerk(perk);
						++perksRemoved;
					}
				}
			}
			if (const auto values = RE::ActorValue::GetSingleton()) {
				const std::array special{ values->strength, values->perception, values->endurance, values->charisma, values->intelligence, values->agility, values->luck };
				for (const auto value : special) {
					if (value) {
						static_cast<RE::ActorValueOwner&>(*a_player).SetBaseActorValue(*value, 1.0f);
					}
				}
			}
			const std::int32_t level = a_player->GetLevel();
			const auto         points = (std::clamp)(SPECIAL_POINTS + (std::max)(level - 1, 0), 0, 255);
			a_player->SetPerkCount(static_cast<std::uint8_t>(points));
			REX::INFO("DeathPenalty: {} perk(s) removed, S.P.E.C.I.A.L. back to 1, {} point(s) to spend (level {})", perksRemoved, points, level);
		}
	}

	bool Active()
	{
		return NoTravel::Active();
	}

	void Begin()
	{
		if (!Active() || stage != Stage::kIdle) {
			return;
		}
		++deaths;
		dropped = 0;
		began = Clock::now();
		nextStep = began;
		const auto followers = Companions::LetAllGo();
		if (const auto player = RE::PlayerCharacter::GetSingleton()) {
			ClearAggro(player);
		}
		Karma::OnOwnDeath();  // somebody new: nobody knows them (Karma.cpp)
		REX::INFO("DeathPenalty: we died ({} so far): {} follower(s) let go; leaving what we carry where we fell", deaths, followers);
		Hud::Notify(Text::Get("online.died"));
		stage = Stage::kDropping;
	}

	void Frame()
	{
		if (stage == Stage::kIdle || stage == Stage::kMove) {
			return;
		}
		const auto player = RE::PlayerCharacter::GetSingleton();
		const auto now = Clock::now();
		if (!player || now < nextStep) {
			return;
		}
		nextStep = now + STEP_EVERY;
		switch (stage) {
		case Stage::kDropping:
			{
				const auto step = Drops::DropSome(STACKS_PER_STEP);
				dropped += step.dropped;
				if (!step.left || now - began >= GIVE_UP_AFTER) {
					REX::INFO("DeathPenalty: {} stack(s) left where we fell{}", dropped, step.left ? " (gave up on the rest: they stay with us)" : "");
					stage = Stage::kSettling;
					nextStep = now + SETTLE_FOR;
				}
				break;
			}
		case Stage::kSettling:
			stage = Stage::kReset;
			break;
		case Stage::kReset:
			ResetCharacter(player);
			ClearAggro(player);  // again: a fight that went on while what we carried was dropped
			AltStart::GiveRespawnKit();
			Hud::Notify(Text::Get("online.died_reset"));
			stage = Stage::kMove;
			break;
		default:
			break;
		}
	}

	bool MoveDue()
	{
		if (stage != Stage::kMove) {
			return false;
		}
		stage = Stage::kIdle;
		return true;
	}

	bool Busy()
	{
		return stage != Stage::kIdle;
	}

	void Reset()
	{
		stage = Stage::kIdle;
	}

	std::string Describe()
	{
		return std::format("deathPenalty: on={} stage={} deaths={} dropped={} perksRemoved={}", Active(), static_cast<int>(stage), deaths, dropped, perksRemoved);
	}
}

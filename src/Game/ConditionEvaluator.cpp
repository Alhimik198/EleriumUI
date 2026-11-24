#include "Game/ConditionEvaluator.h"
#include "Game/DataBindingProvider.h"
#include "Game/GameTelemetry.h"
#include "Utils/FormUtils.h"

namespace Elerium::Game
{
	namespace
	{
		bool CompareFloat(float a_lhs, HUD::CompareOp a_op, float a_rhs) noexcept
		{
			switch (a_op) {
			case HUD::CompareOp::Greater: return a_lhs > a_rhs;
			case HUD::CompareOp::GreaterEq: return a_lhs >= a_rhs;
			case HUD::CompareOp::Less: return a_lhs < a_rhs;
			case HUD::CompareOp::LessEq: return a_lhs <= a_rhs;
			case HUD::CompareOp::Equal: return std::abs(a_lhs - a_rhs) <= 0.005f;
			case HUD::CompareOp::NotEqual: return std::abs(a_lhs - a_rhs) > 0.005f;
			}
			return false;
		}

		bool MatchWeaponCategoryTag(const EquippedSlotInfo& a_slot, HUD::WeaponCategory a_cat) noexcept
		{
			if (!a_slot.valid) return false;
			switch (a_cat) {
			case HUD::WeaponCategory::OneHanded:
				return a_slot.isWeapon &&
				       (a_slot.categoryTag == "Sword" || a_slot.categoryTag == "Dagger" ||
				        a_slot.categoryTag == "War Axe" || a_slot.categoryTag == "Mace");
			case HUD::WeaponCategory::TwoHanded:
				return a_slot.isWeapon &&
				       (a_slot.categoryTag == "Greatsword" || a_slot.categoryTag == "Battleaxe");
			case HUD::WeaponCategory::AnyMelee:
				return a_slot.isWeapon &&
				       (a_slot.categoryTag == "Sword" || a_slot.categoryTag == "Dagger" ||
				        a_slot.categoryTag == "War Axe" || a_slot.categoryTag == "Mace" ||
				        a_slot.categoryTag == "Greatsword" || a_slot.categoryTag == "Battleaxe");
			case HUD::WeaponCategory::BowOrCrossbow:
				return a_slot.isWeapon &&
				       (a_slot.categoryTag == "Bow" || a_slot.categoryTag == "Crossbow");
			case HUD::WeaponCategory::Spell:
				return a_slot.isSpell;
			case HUD::WeaponCategory::Staff:
				return a_slot.isWeapon && a_slot.categoryTag == "Staff";
			case HUD::WeaponCategory::Shield:
				return a_slot.isShield;
			case HUD::WeaponCategory::Unarmed:
				return a_slot.categoryTag == "Unarmed";
			}
			return false;
		}
	}

	ConditionEvaluator* ConditionEvaluator::GetSingleton()
	{
		static ConditionEvaluator instance;
		return &instance;
	}

	void ConditionEvaluator::InvalidateCaches()
	{
		std::scoped_lock lk(cacheMutex_);
		formCache_.clear();
	}

	RE::TESForm* ConditionEvaluator::ResolveFormCached(std::string_view a_spec)
	{
		const std::string key = FormUtils::ToLower(FormUtils::Trim(a_spec));
		if (key.empty()) return nullptr;

		std::scoped_lock lk(cacheMutex_);
		if (const auto it = formCache_.find(key); it != formCache_.end()) {
			return it->second;
		}
		RE::TESForm* f = DataBindingProvider::LookupFormBySpec(a_spec);
		formCache_.emplace(key, f);
		return f;
	}

	bool ConditionEvaluator::EvaluateClause(
		RE::PlayerCharacter*        a_player,
		const HUD::ConditionClause& a_clause,
		const HudTelemetrySnapshot& a_snap,
		bool                        a_hasBoss,
		bool                        a_hasCompanions)
	{
		if (!a_player) return false;
		bool raw = false;

		switch (a_clause.kind) {
		case HUD::ConditionKind::InCombat:
			raw = a_snap.isInCombat;
			break;
		case HUD::ConditionKind::WeaponDrawn:
			raw = a_snap.isWeaponDrawn;
			break;
		case HUD::ConditionKind::Sneaking:
			raw = a_snap.isSneaking;
			break;
		case HUD::ConditionKind::Swimming:
			raw = a_snap.isSwimming;
			break;
		case HUD::ConditionKind::Underwater:
			raw = a_snap.isUnderwater;
			break;
		case HUD::ConditionKind::OnMount:
			raw = a_snap.isOnMount;
			break;
		case HUD::ConditionKind::Sprinting:
			raw = a_snap.isSprinting;
			break;
		case HUD::ConditionKind::HasTarget:
			raw = a_snap.targetValid;
			break;
		case HUD::ConditionKind::HasBoss:
			raw = a_hasBoss;
			break;
		case HUD::ConditionKind::HasCompanions:
			raw = a_hasCompanions;
			break;
		case HUD::ConditionKind::HasPerk:
			if (auto* f = ResolveFormCached(a_clause.formSpec); f) {
				if (auto* perk = f->As<RE::BGSPerk>(); perk) {
					raw = a_player->HasPerk(perk);
				}
			}
			break;
		case HUD::ConditionKind::HasSpell:
			if (auto* f = ResolveFormCached(a_clause.formSpec); f) {
				if (auto* sp = f->As<RE::SpellItem>(); sp) {
					raw = a_player->HasSpell(sp);
				}
			}
			break;
		case HUD::ConditionKind::HasEquippedForm:
			if (const auto* f = ResolveFormCached(a_clause.formSpec); f) {
				const RE::FormID targetId = f->GetFormID();
				const auto* r = a_player->GetEquippedObject(false);
				const auto* l = a_player->GetEquippedObject(true);
				const auto* s = a_player->GetCurrentShout();
				const auto* a = a_player->GetCurrentAmmo();
				raw = (r && r->GetFormID() == targetId) ||
				      (l && l->GetFormID() == targetId) ||
				      (s && s->GetFormID() == targetId) ||
				      (a && a->GetFormID() == targetId);
			}
			break;
		case HUD::ConditionKind::EquippedWeaponCategory:
			if (a_clause.weaponCat == HUD::WeaponCategory::Unarmed) {
				raw = (!a_snap.rightHand.valid && !a_snap.leftHand.valid) ||
				      MatchWeaponCategoryTag(a_snap.rightHand, a_clause.weaponCat);
			} else {
				raw = MatchWeaponCategoryTag(a_snap.rightHand, a_clause.weaponCat) ||
				      MatchWeaponCategoryTag(a_snap.leftHand, a_clause.weaponCat);
			}
			break;
		case HUD::ConditionKind::ActorValueCompare:
			if (a_clause.actorValueId < static_cast<std::uint32_t>(RE::ActorValue::kTotal)) {
				if (const auto* av = a_player->AsActorValueOwner(); av) {
					const float val = av->GetActorValue(static_cast<RE::ActorValue>(a_clause.actorValueId));
					raw = CompareFloat(val, a_clause.op, a_clause.compareValue);
				}
			}
			break;
		case HUD::ConditionKind::GlobalCompare:
			if (const auto* glob = DataBindingProvider::GetSingleton()->ResolveGlobalCached(a_clause.formSpec); glob) {
				raw = CompareFloat(glob->value, a_clause.op, a_clause.compareValue);
			}
			break;
		case HUD::ConditionKind::HasKeywordOnPlayer:
			if (const auto* f = ResolveFormCached(a_clause.formSpec); f) {
				if (const auto* kw = f->As<RE::BGSKeyword>(); kw) {
					raw = a_player->HasKeyword(kw);
				}
			} else if (!a_clause.formSpec.empty()) {
				raw = a_player->HasKeywordString(FormUtils::Trim(a_clause.formSpec));
			}
			break;
		}

		return a_clause.negate ? !raw : raw;
	}

	ConditionEvalResult ConditionEvaluator::EvaluateGroup(
		RE::PlayerCharacter*        a_player,
		const HUD::ConditionGroup&  a_group,
		const HudTelemetrySnapshot& a_snap,
		bool                        a_hasBoss,
		bool                        a_hasCompanions)
	{
		ConditionEvalResult out;
		if (!a_group.enabled || a_group.clauses.empty()) {
			out.passed = true;
			return out;
		}

		out.clauseCount = static_cast<std::uint32_t>(a_group.clauses.size());
		bool combined = a_group.matchAll;

		for (std::size_t i = 0; i < a_group.clauses.size(); ++i) {
			const bool res = EvaluateClause(a_player, a_group.clauses[i], a_snap, a_hasBoss, a_hasCompanions);
			if (res && i < 32) {
				out.clausePassMask |= (1u << static_cast<std::uint32_t>(i));
			}
			if (a_group.matchAll) {
				combined = combined && res;
			} else {
				combined = combined || res;
			}
		}

		out.passed = combined;
		return out;
	}
}

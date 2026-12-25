#include "Game/MagicModel.h"
#include "Game/SurvivalNeeds.h"
#include "Core/MainTask.h"
#include "UI/Localization.h"
#include "Utils/FormUtils.h"

namespace Elerium::Game
{
	namespace
	{
		using UI::Tr;

		RE::BGSEquipSlot* DefaultSlot(RE::DEFAULT_OBJECT a_id)
		{
			auto* dom = RE::BGSDefaultObjectManager::GetSingleton();
			return dom ? dom->GetObject<RE::BGSEquipSlot>(a_id) : nullptr;
		}

		using FormUtils::UnEquipShout;
		using FormUtils::UnEquipSpell;

		std::string Num(float a_v)
		{
			const float r = std::round(a_v);
			if (std::abs(a_v - r) < 0.05f) return std::to_string(static_cast<int>(r));
			return std::format("{:.1f}", a_v);
		}

		void ReplaceAll(std::string& a_s, std::string_view a_what, const std::string& a_with)
		{
			for (std::size_t p = a_s.find(a_what); p != std::string::npos; p = a_s.find(a_what, p + a_with.size())) a_s.replace(p, a_what.size(), a_with);
		}

		// The effect's own text with <mag> / <dur> / <area> filled in, as the vanilla menu shows it.
		std::string EffectText(const RE::EffectSetting* a_mgef, float a_mag, float a_dur, float a_area)
		{
			if (!a_mgef) return {};
			std::string s = a_mgef->magicItemDescription.c_str() ? a_mgef->magicItemDescription.c_str() : "";
			if (s.empty()) return {};
			ReplaceAll(s, "<mag>", Num(a_mag));
			ReplaceAll(s, "<dur>", Num(a_dur));
			ReplaceAll(s, "<area>", Num(a_area));
			ReplaceAll(s, "<Mag>", Num(a_mag));
			ReplaceAll(s, "<Dur>", Num(a_dur));
			return FormUtils::ExpandTextMarkup(s);
		}

		std::string SpellText(RE::SpellItem* a_spell)
		{
			// a description of its own wins (powers, abilities); otherwise the effects' texts
			RE::BSString own;
			a_spell->GetDescription(own, a_spell);
			if (own.c_str() && own.c_str()[0]) return FormUtils::ExpandTextMarkup(own.c_str());
			std::string out;
			for (auto* e : a_spell->effects) {
				if (!e || !e->baseEffect || e->baseEffect->data.flags.any(RE::EffectSetting::EffectSettingData::Flag::kHideInUI)) continue;
				auto t = EffectText(e->baseEffect, e->GetMagnitude(), static_cast<float>(e->GetDuration()), static_cast<float>(e->GetArea()));
				if (t.empty()) continue;
				if (!out.empty()) out += " ";
				out += t;
			}
			return out;
		}

		bool HasVisibleEffect(const RE::SpellItem* a_spell)
		{
			for (auto* e : a_spell->effects) {
				if (e && e->baseEffect && !e->baseEffect->data.flags.any(RE::EffectSetting::EffectSettingData::Flag::kHideInUI)) return true;
			}
			return false;
		}

		const char* DeliveryName(RE::MagicSystem::Delivery a_d)
		{
			switch (a_d) {
			case RE::MagicSystem::Delivery::kSelf: return Tr("Self", "На себя");
			case RE::MagicSystem::Delivery::kTouch: return Tr("Touch", "Касание");
			case RE::MagicSystem::Delivery::kAimed: return Tr("Aimed", "Снаряд");
			case RE::MagicSystem::Delivery::kTargetActor: return Tr("Target", "На цель");
			case RE::MagicSystem::Delivery::kTargetLocation: return Tr("Location", "В точку");
			default: return "";
			}
		}

		bool IsFavorite(const RE::TESForm* a_form)
		{
			auto* fav = RE::MagicFavorites::GetSingleton();
			if (!fav || !a_form) return false;
			for (auto* f : fav->spells) {
				if (f == a_form) return true;
			}
			return false;
		}
	}

	void MagicModel::DescribeSpell(RE::SpellItem* a_sp, RE::PlayerCharacter* a_caster, MagicEntry& a_e)
	{
		if (!a_sp) return;
		a_e.description = SpellText(a_sp);
		a_e.art = a_sp->menuDispObject;
		a_e.hostile = a_sp->IsHostile();
		a_e.delivery = DeliveryName(a_sp->GetDelivery());
		if (a_sp->GetSpellType() != RE::MagicSystem::SpellType::kSpell) return;
		a_e.cost = a_caster ? a_sp->CalculateMagickaCost(a_caster) : a_sp->CalculateMagickaCost(nullptr);
		a_e.castTime = a_sp->GetChargeTime();
		a_e.concentration = a_sp->GetCastingType() == RE::MagicSystem::CastingType::kConcentration;
		a_e.twoHanded = a_sp->IsTwoHanded();
		const auto* top = a_sp->GetCostliestEffectItem();
		const auto* mgef = top ? top->baseEffect : nullptr;
		a_e.level = mgef ? mgef->GetMinimumSkillLevel() : 0;
		switch (mgef ? mgef->GetMagickSkill() : RE::ActorValue::kNone) {
		case RE::ActorValue::kDestruction: a_e.cat = MagicCat::Destruction; break;
		case RE::ActorValue::kRestoration: a_e.cat = MagicCat::Restoration; break;
		case RE::ActorValue::kAlteration: a_e.cat = MagicCat::Alteration; break;
		case RE::ActorValue::kIllusion: a_e.cat = MagicCat::Illusion; break;
		case RE::ActorValue::kConjuration: a_e.cat = MagicCat::Conjuration; break;
		default: a_e.cat = MagicCat::OtherSpells; break;
		}
	}

	MagicModel* MagicModel::GetSingleton()
	{
		static MagicModel instance;
		return &instance;
	}

	const char* MagicModel::CategoryName(MagicCat a_cat)
	{
		switch (a_cat) {
		case MagicCat::All: return Tr("All", "Всё");
		case MagicCat::Favorites: return Tr("Favorites", "Избранное");
		case MagicCat::Destruction: return Tr("Destruction", "Разрушение");
		case MagicCat::Restoration: return Tr("Restoration", "Восстановление");
		case MagicCat::Alteration: return Tr("Alteration", "Изменение");
		case MagicCat::Illusion: return Tr("Illusion", "Иллюзия");
		case MagicCat::Conjuration: return Tr("Conjuration", "Колдовство");
		case MagicCat::OtherSpells: return Tr("Other spells", "Прочие заклинания");
		case MagicCat::Powers: return Tr("Powers", "Силы");
		case MagicCat::Shouts: return Tr("Shouts", "Крики");
		case MagicCat::Abilities: return Tr("Abilities", "Способности");
		case MagicCat::Effects: return Tr("Active effects", "Активные эффекты");
		default: return "";
		}
	}

	const char* MagicModel::LevelName(int a_level)
	{
		if (a_level < 25) return Tr("Novice", "Новичок");
		if (a_level < 50) return Tr("Apprentice", "Ученик");
		if (a_level < 75) return Tr("Adept", "Адепт");
		if (a_level < 100) return Tr("Expert", "Эксперт");
		return Tr("Master", "Мастер");
	}

	void MagicModel::Refresh(bool a_force)
	{
		const std::uint64_t now = ::GetTickCount64();
		if (!a_force && now - lastBuild_ < 250) return;
		lastBuild_ = now;
		auto* p = RE::PlayerCharacter::GetSingleton();
		if (!p) return;

		MagicSnapshot s;
		s.version = snapPub_.Get().version + 1;
		if (auto* av = p->AsActorValueOwner()) s.magicka = av->GetActorValue(RE::ActorValue::kMagicka);
		s.magickaMax = std::max(1.0f, p->GetActorValueMax(RE::ActorValue::kMagicka));
		s.shoutCooldown = std::max(0.0f, p->GetVoiceRecoveryTime());

		// everything the player knows: added at runtime, on the base actor, from the race
		std::vector<RE::TESForm*> known;
		std::unordered_set<RE::FormID> seen;
		auto add = [&](RE::TESForm* a_f) {
			if (a_f && seen.insert(a_f->GetFormID()).second) known.push_back(a_f);
		};
		for (auto* sp : p->GetActorRuntimeData().addedSpells) add(sp);
		auto addList = [&](RE::TESSpellList::SpellData* a_list) {
			if (!a_list) return;
			for (std::uint32_t i = 0; a_list->spells && i < a_list->numSpells; ++i) add(a_list->spells[i]);
			for (std::uint32_t i = 0; a_list->shouts && i < a_list->numShouts; ++i) add(a_list->shouts[i]);
		};
		if (auto* base = p->GetActorBase()) addList(base->GetSpellList());
		if (auto* race = p->GetRace()) addList(race->actorEffects);

		const auto& rt = p->GetActorRuntimeData();
		auto*       left = rt.selectedSpells[RE::Actor::SlotTypes::kLeftHand];
		auto*       right = rt.selectedSpells[RE::Actor::SlotTypes::kRightHand];
		auto*       voice = rt.selectedPower;

		for (auto* f : known) {
			MagicEntry e;
			e.form = f;
			e.formId = f->GetFormID();
			e.name = FormUtils::GetDisplayName(f);
			if (e.name.empty()) continue;
			e.favorite = IsFavorite(f);
			e.icon = HUD::ClassifyFormIcon(f);
			if (auto* shout = f->As<RE::TESShout>()) {
				e.cat = MagicCat::Shouts;
				e.art = shout->menuDispObject;
				e.eqVoice = voice == f;
				for (int i = 0; i < 3; ++i) {
					const auto& v = shout->variations[i];
					if (!v.word) continue;
					e.words[i] = FormUtils::GetDisplayName(v.word);
					e.wordKnown[i] = v.word->GetKnown();
					e.recharge[i] = v.recoveryTime;
					if (e.wordKnown[i]) ++e.wordsKnown;
				}
				if (e.wordsKnown == 0) continue;
				if (auto* sp = shout->variations[0].spell) e.description = SpellText(sp);
			} else if (auto* sp = f->As<RE::SpellItem>()) {
				using ST = RE::MagicSystem::SpellType;
				const auto type = sp->GetSpellType();
				if (type != ST::kSpell && type != ST::kPower && type != ST::kLesserPower && type != ST::kVoicePower && type != ST::kAbility) continue;
				if (type == ST::kAbility && !HasVisibleEffect(sp)) continue;  // the many hidden helper abilities
				DescribeSpell(sp, p, e);
				if (type == ST::kAbility) {
					e.cat = MagicCat::Abilities;
				} else if (type == ST::kSpell) {
					e.eqLeft = left == sp;
					e.eqRight = right == sp;
				} else {
					e.cat = MagicCat::Powers;
					e.eqVoice = voice == f;
				}
			} else {
				continue;
			}
			++s.counts[static_cast<int>(e.cat)];
			++s.counts[static_cast<int>(MagicCat::All)];
			if (e.favorite) ++s.counts[static_cast<int>(MagicCat::Favorites)];
			s.entries.push_back(std::move(e));
		}
		std::ranges::sort(s.entries, [](const MagicEntry& a, const MagicEntry& b) {
			if (a.cat != b.cat) return a.cat < b.cat;
			if (a.level != b.level) return a.level < b.level;
			return a.name < b.name;
		});

		// what is on the player now
		if (auto* mt = p->AsMagicTarget()) {
			if (auto* list = mt->GetActiveEffectList()) {
				for (auto* ae : *list) {
					if (!ae || ae->flags.any(RE::ActiveEffect::Flag::kInactive, RE::ActiveEffect::Flag::kDispelled)) continue;
					auto* base = ae->GetBaseObject();
					if (!base || base->data.flags.any(RE::EffectSetting::EffectSettingData::Flag::kHideInUI)) continue;
					ActiveEffectRow r;
					r.name = FormUtils::GetDisplayName(base);
					if (r.name.empty()) continue;
					r.source = ae->spell ? FormUtils::GetDisplayName(ae->spell) : std::string{};
					r.magnitude = ae->magnitude;
					r.duration = ae->duration;
					r.remaining = ae->duration > 0.1f ? std::max(0.0f, ae->duration - ae->elapsedSeconds) : -1.0f;
					r.detrimental = base->IsDetrimental();
					r.icon = HUD::ClassifyEffectIcon(base);
					if (const auto* file = base->GetFile(0)) {
						r.plugin = file->GetFilename();
						r.localId = base->GetLocalFormID();
						if (r.remaining < 0.0f) r.timerText = SurvivalNeeds::GetSingleton()->TimerText(r.plugin, r.localId);
					}
					r.description = EffectText(base, std::abs(ae->magnitude), ae->duration, 0.0f);
					s.effects.push_back(std::move(r));
				}
			}
		}
		std::ranges::stable_sort(s.effects, [](const ActiveEffectRow& a, const ActiveEffectRow& b) {
			if (a.detrimental != b.detrimental) return a.detrimental;  // harmful ones first
			const float ra = a.remaining < 0 ? 1e9f : a.remaining, rb = b.remaining < 0 ? 1e9f : b.remaining;
			return ra < rb;
		});
		s.counts[static_cast<int>(MagicCat::Effects)] = static_cast<int>(s.effects.size());
		snapPub_.Set(std::move(s));
	}

	void MagicModel::RequestEquip(RE::FormID a_id, int a_hand)
	{
		Core::QueueMainTask([a_id, a_hand]() { MagicModel::GetSingleton()->DoEquip(a_id, a_hand); });
	}

	void MagicModel::RequestUnequip(RE::FormID a_id, int a_hand)
	{
		Core::QueueMainTask([a_id, a_hand]() { MagicModel::GetSingleton()->DoUnequip(a_id, a_hand); });
	}

	void MagicModel::RequestToggleFavorite(RE::FormID a_id)
	{
		Core::QueueMainTask([a_id]() {
			auto* f = RE::TESForm::LookupByID(a_id);
			auto* fav = RE::MagicFavorites::GetSingleton();
			if (!f || !fav) return;
			if (IsFavorite(f)) fav->RemoveFavorite(f);
			else fav->SetFavorite(f);
			MagicModel::GetSingleton()->Refresh(true);
		});
	}

	void MagicModel::DoEquip(RE::FormID a_id, int a_hand)
	{
		auto* p = RE::PlayerCharacter::GetSingleton();
		auto* aem = RE::ActorEquipManager::GetSingleton();
		auto* f = RE::TESForm::LookupByID(a_id);
		if (!p || !aem || !f) return;
		if (auto* shout = f->As<RE::TESShout>()) {
			aem->EquipShout(p, shout);
		} else if (auto* sp = f->As<RE::SpellItem>()) {
			using ST = RE::MagicSystem::SpellType;
			const auto type = sp->GetSpellType();
			if (type == ST::kPower || type == ST::kLesserPower || type == ST::kVoicePower) {
				aem->EquipSpell(p, sp, DefaultSlot(RE::DEFAULT_OBJECT::kVoiceEquip));
			} else if (type == ST::kSpell) {
				if (sp->IsTwoHanded()) {
					aem->EquipSpell(p, sp, sp->GetEquipSlot());
				} else if (a_hand == 2) {
					aem->EquipSpell(p, sp, DefaultSlot(RE::DEFAULT_OBJECT::kLeftHandEquip));
					aem->EquipSpell(p, sp, DefaultSlot(RE::DEFAULT_OBJECT::kRightHandEquip));
				} else {
					aem->EquipSpell(p, sp, DefaultSlot(a_hand == 0 ? RE::DEFAULT_OBJECT::kLeftHandEquip : RE::DEFAULT_OBJECT::kRightHandEquip));
				}
			} else {
				return;
			}
		}
		RE::PlaySound("UIMenuOK");
		Refresh(true);
	}

	void MagicModel::DoUnequip(RE::FormID a_id, int a_hand)
	{
		auto* p = RE::PlayerCharacter::GetSingleton();
		auto* f = RE::TESForm::LookupByID(a_id);
		if (!p || !f) return;
		const auto& rt = p->GetActorRuntimeData();
		if (auto* shout = f->As<RE::TESShout>()) {
			UnEquipShout(p, shout);
		} else if (auto* sp = f->As<RE::SpellItem>()) {
			if (a_hand != 1 && rt.selectedSpells[RE::Actor::SlotTypes::kLeftHand] == sp) UnEquipSpell(p, sp, 0);
			if (a_hand != 0 && rt.selectedSpells[RE::Actor::SlotTypes::kRightHand] == sp) UnEquipSpell(p, sp, 1);
			if (a_hand < 0 && rt.selectedPower == sp) UnEquipSpell(p, sp, 2);
		}
		Refresh(true);
	}
}

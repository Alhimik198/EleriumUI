#include "HUD/IconPrewarm.h"
#include "HUD/ItemCapture.h"
#include "Game/InventoryModel.h"

namespace Elerium::HUD
{
	namespace
	{
		constexpr float         kCellRadius = 4096.0f;  // units around the player
		constexpr int           kMaxInventories = 48;   // containers / actors read per scan
		constexpr std::uint64_t kRescanMs = 30000;     // the same cell again at most this often
		constexpr auto          kBudget = std::chrono::microseconds(1000);  // a frame's share

		// The scan is a job done a slice per frame (Tick): never one long frame.
		struct Scan
		{
			enum class Stage : std::uint8_t
			{
				Idle,
				Refs,         // walk the cell once: loose items now, containers / bodies and benches noted
				Inventories,  // one container or body after another
				Recipes,      // what the benches around make and need
			};
			Stage                                     stage{ Stage::Idle };
			std::vector<RE::ObjectRefHandle>          inventories;
			std::size_t                               invAt{ 0 };
			std::unordered_set<const RE::BGSKeyword*> benches;
			std::size_t                               cobjAt{ 0 };
		};

		// the full warm-up: every kind of item, one form array after another
		struct Full
		{
			bool        on{ false };
			int         kind{ 0 };
			std::size_t at{ 0 };
		};

		Scan          s_scan;
		Full          s_full;
		std::size_t   s_warmTotal = 0;
		RE::FormID    s_lastCell = 0;
		std::uint64_t s_lastScanAt = 0;

		bool OverBudget(std::chrono::steady_clock::time_point a_t0) { return std::chrono::steady_clock::now() - a_t0 >= kBudget; }

		// the item arrays of the full warm-up; false past the last
		template <class F>
		bool ForKind(int a_kind, F&& a_f)
		{
			auto* dh = RE::TESDataHandler::GetSingleton();
			if (!dh) return false;
			switch (a_kind) {
			case 0: a_f(dh->GetFormArray<RE::TESObjectWEAP>()); return true;
			case 1: a_f(dh->GetFormArray<RE::TESObjectARMO>()); return true;
			case 2: a_f(dh->GetFormArray<RE::TESAmmo>()); return true;
			case 3: a_f(dh->GetFormArray<RE::AlchemyItem>()); return true;
			case 4: a_f(dh->GetFormArray<RE::IngredientItem>()); return true;
			case 5: a_f(dh->GetFormArray<RE::TESObjectBOOK>()); return true;
			case 6: a_f(dh->GetFormArray<RE::ScrollItem>()); return true;
			case 7: a_f(dh->GetFormArray<RE::TESObjectMISC>()); return true;
			case 8: a_f(dh->GetFormArray<RE::TESKey>()); return true;
			case 9: a_f(dh->GetFormArray<RE::TESSoulGem>()); return true;
			case 10: a_f(dh->GetFormArray<RE::TESObjectLIGH>()); return true;
			case 11: a_f(dh->GetFormArray<RE::BGSApparatus>()); return true;
			default: return false;
			}
		}

		bool QueueNamed(RE::TESBoundObject* a_obj)
		{
			const char* name = a_obj ? a_obj->GetName() : nullptr;
			return name && name[0] && ItemCapture::GetSingleton()->QueueBackground(a_obj);
		}

		void StepScan(std::chrono::steady_clock::time_point a_t0)
		{
			auto* cap = ItemCapture::GetSingleton();
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				s_scan = {};
				return;
			}
			if (s_scan.stage == Scan::Stage::Refs) {
				if (auto* tes = RE::TES::GetSingleton()) {
					tes->ForEachReferenceInRange(player, kCellRadius, [&](RE::TESObjectREFR* a_ref) {
						if (!a_ref || a_ref == player || a_ref->IsDisabled() || a_ref->IsDeleted()) return RE::BSContainer::ForEachResult::kContinue;
						auto* base = a_ref->GetBaseObject();
						if (!base) return RE::BSContainer::ForEachResult::kContinue;
						if (base->Is(RE::FormType::Container) || base->Is(RE::FormType::NPC)) {
							if (static_cast<int>(s_scan.inventories.size()) < kMaxInventories) s_scan.inventories.push_back(a_ref->GetHandle());
						} else if (auto* furn = base->As<RE::TESFurniture>()) {
							if (furn->workBenchData.benchType.get() != RE::TESFurniture::WorkBenchData::BenchType::kNone) {
								for (std::uint32_t i = 0; i < furn->numKeywords; ++i) {
									if (furn->keywords[i]) s_scan.benches.insert(furn->keywords[i]);
								}
							}
						} else if (ItemCapture::IsItem(base)) {
							cap->QueueBackground(base);  // lying about (only items: never the world's own meshes)
						}
						return RE::BSContainer::ForEachResult::kContinue;
					});
				}
				s_scan.stage = Scan::Stage::Inventories;
				return;  // that walk was this frame's share
			}
			if (s_scan.stage == Scan::Stage::Inventories) {
				while (s_scan.invAt < s_scan.inventories.size() && !OverBudget(a_t0)) {
					const auto ptr = s_scan.inventories[s_scan.invAt++].get();
					if (auto* ref = ptr.get()) {
						// no init: a container never opened would otherwise roll its leveled loot now (and keep it)
						for (auto& [obj, data] : ref->GetInventory([](RE::TESBoundObject&) { return true; }, true)) {
							if (obj && data.first > 0) cap->QueueBackground(obj);
						}
					}
				}
				if (s_scan.invAt >= s_scan.inventories.size()) s_scan.stage = s_scan.benches.empty() ? Scan::Stage::Idle : Scan::Stage::Recipes;
				return;
			}
			if (s_scan.stage == Scan::Stage::Recipes) {
				auto* dh = RE::TESDataHandler::GetSingleton();
				if (!dh) {
					s_scan = {};
					return;
				}
				auto& cobjs = dh->GetFormArray<RE::BGSConstructibleObject>();
				while (s_scan.cobjAt < cobjs.size() && !OverBudget(a_t0)) {
					for (int k = 0; k < 64 && s_scan.cobjAt < cobjs.size(); ++k) {
						auto* cobj = cobjs[static_cast<std::uint32_t>(s_scan.cobjAt++)];
						if (!cobj || !cobj->benchKeyword || !s_scan.benches.contains(cobj->benchKeyword)) continue;
						if (auto* made = cobj->createdItem ? cobj->createdItem->As<RE::TESBoundObject>() : nullptr) cap->QueueBackground(made);
						for (std::uint32_t i = 0; i < cobj->requiredItems.numContainerObjects; ++i) {
							if (const auto* e = cobj->requiredItems.containerObjects[i]; e && e->obj) cap->QueueBackground(e->obj);
						}
					}
				}
				if (s_scan.cobjAt >= cobjs.size()) {
					logger::info("[IconPrewarm] cell scanned: {} icon(s) to capture in the background.", cap->BackgroundSize());
					s_scan = {};
				}
			}
		}

		void StepFull(std::chrono::steady_clock::time_point a_t0)
		{
			while (s_full.on && !OverBudget(a_t0)) {
				bool more = false;
				const bool known = ForKind(s_full.kind, [&](auto& a_arr) {
					for (int k = 0; k < 64 && s_full.at < a_arr.size(); ++k) {
						auto* f = a_arr[static_cast<std::uint32_t>(s_full.at++)];
						if (QueueNamed(f)) ++s_warmTotal;
					}
					more = s_full.at < a_arr.size();
				});
				if (!known) {
					s_full.on = false;
					logger::info("[IconPrewarm] full warm-up: {} item(s) without an icon queued.", s_warmTotal);
					break;
				}
				if (!more) {
					++s_full.kind;
					s_full.at = 0;
				}
			}
		}
	}

	void IconPrewarm::OnMenuOpen()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		auto* cap = ItemCapture::GetSingleton();
		if (!player) return;
		// the container being looted first: it is what the player looks at next; then the bag
		for (const auto& it : Game::InventoryModel::GetSingleton()->Container().items) {
			if (it.obj) cap->QueueBackground(it.obj, true);
		}
		for (auto& [obj, data] : player->GetInventory()) {
			if (obj && data.first > 0) cap->QueueBackground(obj);
		}
		// the cell: not again and again while the player stays in it (the walk itself runs in Tick)
		const RE::FormID    cell = player->GetParentCell() ? player->GetParentCell()->GetFormID() : 0;
		const std::uint64_t now = ::GetTickCount64();
		if (s_scan.stage == Scan::Stage::Idle && (cell != s_lastCell || now - s_lastScanAt >= kRescanMs)) {
			s_lastCell = cell;
			s_lastScanAt = now;
			s_scan = {};
			s_scan.stage = Scan::Stage::Refs;
		}
	}

	void IconPrewarm::Tick()
	{
		const auto t0 = std::chrono::steady_clock::now();
		if (s_scan.stage != Scan::Stage::Idle) StepScan(t0);
		if (s_full.on && !OverBudget(t0)) StepFull(t0);
	}

	void IconPrewarm::OnRevert()
	{
		// the refs and the queue belong to the world that went
		s_scan = {};
		s_full = {};
		s_warmTotal = 0;
		s_lastCell = 0;
	}

	std::size_t IconPrewarm::StartFullWarmup()
	{
		if (s_full.on) return 0;
		s_full = {};
		s_full.on = true;
		s_warmTotal = 0;
		return 1;
	}

	void IconPrewarm::StopFullWarmup()
	{
		s_full = {};
		ItemCapture::GetSingleton()->ClearBackground();
		s_warmTotal = 0;
	}

	std::size_t IconPrewarm::WarmupTotal() noexcept { return s_full.on ? std::max<std::size_t>(s_warmTotal, 1) : s_warmTotal; }

	std::size_t IconPrewarm::WarmupLeft() noexcept
	{
		const std::size_t left = ItemCapture::GetSingleton()->BackgroundSize();
		if (left == 0 && !s_full.on) s_warmTotal = 0;
		return std::min(left, s_warmTotal);
	}
}

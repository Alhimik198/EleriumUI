#include "Game/TrueHudBridge.h"
#include "API/EleriumApiServer.h"
#include "Core/Config.h"
#include "Game/CombatTracker.h"
#include "UI/Localization.h"

namespace Elerium::Game
{
	namespace
	{
		// TrueHUDAPI.h, IVTrueHUD1: the order of its virtual functions (no virtual destructor in the
		// interface; the implementation's own destructor comes after them)
		enum Slot : std::size_t
		{
			kSetTarget = 3,
			kSetSoftTarget = 4,
			kAddBoss = 7,
			kRemoveBoss = 8,
			kRegisterSpecialResourceFunctions = 11,
		};

		using SpecialFn = std::function<float(RE::Actor*)>;
		using SetTargetFn = std::uint8_t (*)(void*, std::uint32_t, RE::ActorHandle);
		using AddBossFn = void (*)(void*, RE::ActorHandle);
		using RemoveBossFn = void (*)(void*, RE::ActorHandle, std::uint8_t);
		using RegisterSpecialFn = std::uint8_t (*)(void*, std::uint32_t, SpecialFn&&, SpecialFn&&, bool, bool);

		SetTargetFn       g_setTarget = nullptr;
		SetTargetFn       g_setSoftTarget = nullptr;
		AddBossFn         g_addBoss = nullptr;
		RemoveBossFn      g_removeBoss = nullptr;
		RegisterSpecialFn g_registerSpecial = nullptr;

		std::uint8_t SetTargetThunk(void* a_self, std::uint32_t a_plugin, RE::ActorHandle a_h)
		{
			const auto r = g_setTarget(a_self, a_plugin, a_h);
			if (r == 0) TrueHudBridge::GetSingleton()->OnTarget(a_h, false);  // APIResult::OK
			return r;
		}
		std::uint8_t SetSoftTargetThunk(void* a_self, std::uint32_t a_plugin, RE::ActorHandle a_h)
		{
			const auto r = g_setSoftTarget(a_self, a_plugin, a_h);
			if (r == 0) TrueHudBridge::GetSingleton()->OnTarget(a_h, true);
			return r;
		}
		void AddBossThunk(void* a_self, RE::ActorHandle a_h)
		{
			g_addBoss(a_self, a_h);
			TrueHudBridge::GetSingleton()->OnBoss(a_h, true);
		}
		void RemoveBossThunk(void* a_self, RE::ActorHandle a_h, std::uint8_t a_mode)
		{
			g_removeBoss(a_self, a_h, a_mode);
			TrueHudBridge::GetSingleton()->OnBoss(a_h, false);
		}
		std::uint8_t RegisterSpecialThunk(void* a_self, std::uint32_t a_plugin, SpecialFn&& a_cur, SpecialFn&& a_max, bool a_special, bool a_forPlayer)
		{
			SpecialFn cur = a_cur, mx = a_max;  // copies for us; TrueHUD gets the originals
			const auto r = g_registerSpecial(a_self, a_plugin, std::move(a_cur), std::move(a_max), a_special, a_forPlayer);
			if (r == 0) TrueHudBridge::GetSingleton()->OnSpecial(std::move(cur), std::move(mx), a_forPlayer);
			return r;
		}

		template <class F>
		bool Patch(void** a_vtbl, std::size_t a_slot, void* a_thunk, F& a_orig)
		{
			DWORD old = 0;
			if (!::VirtualProtect(&a_vtbl[a_slot], sizeof(void*), PAGE_EXECUTE_READWRITE, &old)) return false;
			a_orig = reinterpret_cast<F>(a_vtbl[a_slot]);
			a_vtbl[a_slot] = a_thunk;
			::VirtualProtect(&a_vtbl[a_slot], sizeof(void*), old, &old);
			return true;
		}

		bool InModule(HMODULE a_mod, const void* a_p)
		{
			HMODULE owner = nullptr;
			return ::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(a_p), &owner) && owner == a_mod;
		}
	}

	TrueHudBridge* TrueHudBridge::GetSingleton()
	{
		// never destroyed: it holds std::functions made in TrueHUD's (or another mod's) DLL; destroying them
		// at exit ran that DLL's code after its runtime had gone
		static auto* instance = new TrueHudBridge();
		return instance;
	}

	void TrueHudBridge::Install()
	{
		if (!Core::ConfigManager::GetSingleton()->Get().trueHudBridge) return;
		const HMODULE mod = ::GetModuleHandleA("TrueHUD.dll");
		if (!mod) return;
		using RequestFn = void* (*)(std::uint8_t);
		const auto request = reinterpret_cast<RequestFn>(::GetProcAddress(mod, "RequestPluginAPI"));
		void*      iface = request ? request(0) : nullptr;  // InterfaceVersion::V1: the same object as every version
		if (!iface) {
			logger::warn("[TrueHUD] TrueHUD.dll is loaded but gave no interface; no bridge.");
			return;
		}
		auto** vtbl = *static_cast<void***>(iface);
		// every slot we take must point into TrueHUD.dll: a layout we don't know is left alone
		for (const std::size_t s : { kSetTarget, kSetSoftTarget, kAddBoss, kRemoveBoss, kRegisterSpecialResourceFunctions }) {
			if (!InModule(mod, vtbl[s])) {
				logger::warn("[TrueHUD] its interface does not look as expected (slot {}); no bridge.", s);
				return;
			}
		}
		bool ok = Patch(vtbl, kSetTarget, reinterpret_cast<void*>(&SetTargetThunk), g_setTarget);
		ok = ok && Patch(vtbl, kSetSoftTarget, reinterpret_cast<void*>(&SetSoftTargetThunk), g_setSoftTarget);
		ok = ok && Patch(vtbl, kAddBoss, reinterpret_cast<void*>(&AddBossThunk), g_addBoss);
		ok = ok && Patch(vtbl, kRemoveBoss, reinterpret_cast<void*>(&RemoveBossThunk), g_removeBoss);
		ok = ok && Patch(vtbl, kRegisterSpecialResourceFunctions, reinterpret_cast<void*>(&RegisterSpecialThunk), g_registerSpecial);
		active_.store(ok, std::memory_order_release);
		logger::info("[TrueHUD] bridge {}: lock-on targets, bosses and the special resource reach Elerium's HUD too.", ok ? "on" : "failed");
	}

	void TrueHudBridge::ResetOnLoad()
	{
		std::scoped_lock lk(mtx_);
		target_ = {};
		softTarget_ = {};
		bosses_.clear();
		pinnedBoss_ = 0;
	}

	void TrueHudBridge::OnTarget(RE::ActorHandle a_h, bool a_soft)
	{
		std::scoped_lock lk(mtx_);
		(a_soft ? softTarget_ : target_) = a_h;
	}

	void TrueHudBridge::OnBoss(RE::ActorHandle a_h, bool a_add)
	{
		std::scoped_lock lk(mtx_);
		std::erase(bosses_, a_h);
		if (a_add) bosses_.push_back(a_h);
	}

	void TrueHudBridge::OnSpecial(std::function<float(RE::Actor*)> a_cur, std::function<float(RE::Actor*)> a_max, bool a_forPlayer)
	{
		std::scoped_lock lk(mtx_);
		specialCur_ = std::move(a_cur);
		specialMax_ = std::move(a_max);
		specialForPlayer_ = a_forPlayer;
	}

	RE::Actor* TrueHudBridge::LockedTarget() const
	{
		if (!Active()) return nullptr;
		RE::ActorHandle h;
		{
			std::scoped_lock lk(mtx_);
			h = target_ ? target_ : softTarget_;
		}
		if (!h) return nullptr;
		auto ptr = h.get();
		auto* a = ptr.get();
		return a && !a->IsDead() ? a : nullptr;
	}

	void TrueHudBridge::UpdateOnMainThread()
	{
		if (!Active()) return;
		std::vector<RE::ActorHandle> bosses;
		SpecialFn                    cur, mx;
		bool                         forPlayer = false;
		{
			std::scoped_lock lk(mtx_);
			bosses = bosses_;
			if (specialCur_ && specialMax_) {
				cur = specialCur_;
				mx = specialMax_;
				forPlayer = specialForPlayer_;
			}
		}
		// the newest living boss goes to Elerium's boss bar
		RE::FormID boss = 0;
		for (auto it = bosses.rbegin(); it != bosses.rend(); ++it) {
			auto  p = it->get();
			auto* a = p.get();
			if (a && !a->IsDead()) {
				boss = a->GetFormID();
				break;
			}
		}
		if (boss != pinnedBoss_) {
			if (boss) CombatTracker::GetSingleton()->SetPinnedBossActor(boss, {});
			else CombatTracker::GetSingleton()->ClearPinnedBossActor();
			pinnedBoss_ = boss;
		}
		// the player's special resource as an API widget
		if (cur && mx && forPlayer) {
			auto* api = API::EleriumApiServer::GetSingleton();
			if (!widgetMade_) {
				EleriumAPI::WidgetDesc d{};
				d.pluginName = "TrueHUD";
				d.widgetKey = "special";
				d.displayLabel = UI::Tr("Special", "Особый ресурс");
				d.fillStart = { 0.95f, 0.78f, 0.36f, 1.0f };
				d.fillEnd = { 0.70f, 0.50f, 0.16f, 1.0f };
				d.autoSpawnInPreset = true;
				widgetMade_ = api->RegisterWidget(d);
			}
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				const float c = cur(player), m = mx(player);
				if (std::isfinite(c) && std::isfinite(m) && m > 0.0f) api->SetWidgetValue("TrueHUD", "special", c, m, nullptr);
			}
		}
	}
}

#include "UI/LootPanel.h"
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "Game/InventoryModel.h"
#include "HUD/IconRenderer.h"
#include "HUD/ItemCapture.h"
#include "UI/InventoryMenu.h"
#include "UI/Localization.h"
#include "UI/MenuSkin.h"
#include "UI/Theme.h"
#include "Utils/KeyCodes.h"

#include <bit>

namespace Elerium::UI
{
	namespace
	{
		constexpr const char*      kPluginName = "EleriumUI";
		constexpr std::string_view kQuickLootMenu = "LootMenu";
		constexpr RE::FormID       kGoldId = 0x0000000F;

		ImU32 Col(const ImVec4& a_c, float a_alpha = 1.0f)
		{
			return ImGui::GetColorU32(ImVec4(a_c.x, a_c.y, a_c.z, a_c.w * a_alpha));
		}

		bool GameplayFrame()
		{
			auto* ui = RE::UI::GetSingleton();
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!ui || !player || !player->Is3DLoaded()) return false;
			if (ui->GameIsPaused() || ui->IsApplicationMenuOpen() || ui->IsItemMenuOpen() || ui->IsModalMenuOpen()) return false;
			static constexpr std::string_view kBlocking[] = { RE::DialogueMenu::MENU_NAME, RE::Console::MENU_NAME, RE::LoadingMenu::MENU_NAME,
				RE::MainMenu::MENU_NAME, RE::LockpickingMenu::MENU_NAME, RE::BookMenu::MENU_NAME, RE::FavoritesMenu::MENU_NAME,
				RE::CraftingMenu::MENU_NAME, RE::SleepWaitMenu::MENU_NAME, "Marketplace Menu"sv, "Creation Club Menu"sv, "Mod Manager Menu"sv };
			for (const auto n : kBlocking) {
				if (ui->IsMenuOpen(n)) return false;
			}
			return !InventoryMenu::IsOpen();
		}
	}

	// Older QuickLoot builds (no API): hide their menu whenever it opens.
	class LootPanel::MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
		{
			if (!a_event || !a_event->opening) return RE::BSEventNotifyControl::kContinue;
			auto* self = LootPanel::GetSingleton();
			// a 3.x request waiting for a pause: a menu that opens may be one (main menu, loading, journal)
			if (self->quickLootMsgPending_.load(std::memory_order_acquire) >= 0) {
				Core::QueueMainTask([]() { LootPanel::GetSingleton()->FlushQuickLootMsg(); });
			}
			if (a_event->menuName != kQuickLootMenu) return RE::BSEventNotifyControl::kContinue;
			// the API handles it, unless its "off" is still waiting to be sent
			if (self->QuickLootActive() && self->quickLootMsgPending_.load(std::memory_order_acquire) != 1) return RE::BSEventNotifyControl::kContinue;
			if (Core::ConfigManager::GetSingleton()->Get().lootMode >= 1) {
				if (auto* q = RE::UIMessageQueue::GetSingleton(); q) q->AddMessage(kQuickLootMenu, RE::UI_MESSAGE_TYPE::kHide, nullptr);
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	LootPanel* LootPanel::GetSingleton()
	{
		static LootPanel instance;
		return &instance;
	}

	// QuickLoot IE 3.x has no exported interface: it takes requests as SKSE messages sent to
	// "QuickLootIE" (its PluginRequests protocol, MIT, API 1.0). The layouts below are that protocol's.
	namespace
	{
		constexpr const char*   kQuickLootPlugin = "QuickLootIE";
		constexpr std::uint32_t kMsgVersion = 'XVER';
		constexpr std::uint32_t kMsgQuery = 'XQRY';
		constexpr std::uint16_t kApiMajor = 1;
		constexpr std::uint16_t kApiMinor = 0;
		constexpr std::uint32_t kReqDisableLootMenu = 0x000;
		constexpr std::uint32_t kReqEnableLootMenu = 0x001;
		constexpr std::uint32_t kRespSuccess = 0;
		constexpr std::uint32_t kRespNoResponse = 3;

		struct QlVersionMessage
		{
			std::uint16_t apiMajorVersion;
			std::uint16_t apiMinorVersion;
		};

		struct QlQueryMessage
		{
			void*         client;
			std::uint16_t apiMajorVersion;
			std::uint16_t apiMinorVersion;
			std::uint32_t requestType;
			std::uint32_t requestDataSize;
			const void*   requestData;
			std::uint32_t responseType;
			std::uint32_t responseDataSize;
			void*         responseData;
			void (*responseCallback)(void*, std::size_t, const void*);
			void*         responseCallbackUserPtr;
		};
		static_assert(sizeof(std::monostate) == 1);
	}

	bool LootPanel::QuickLootMsgConnect()
	{
		const auto* messaging = SKSE::GetMessagingInterface();
		if (!messaging) return false;
		QlVersionMessage msg{};
		if (!messaging->Dispatch(kMsgVersion, &msg, sizeof(msg), kQuickLootPlugin)) return false;
		if (msg.apiMajorVersion == 0 && msg.apiMinorVersion == 0) return false;  // no answer
		logger::info("[Loot] QuickLoot IE request server: API {}.{}.", msg.apiMajorVersion, msg.apiMinorVersion);
		return msg.apiMajorVersion == kApiMajor && msg.apiMinorVersion >= kApiMinor;
	}

	bool LootPanel::QuickLootMsgQuery(std::uint32_t a_request)
	{
		const auto* messaging = SKSE::GetMessagingInterface();
		if (!messaging) return false;
		const std::monostate request{};
		std::monostate       response{};
		QlQueryMessage       msg{
			      .client = nullptr,
			      .apiMajorVersion = kApiMajor,
			      .apiMinorVersion = kApiMinor,
			      .requestType = a_request,
			      .requestDataSize = sizeof(request),
			      .requestData = &request,
			      .responseType = kRespNoResponse,
			      .responseDataSize = sizeof(response),
			      .responseData = &response,
			      .responseCallback = nullptr,
			      .responseCallbackUserPtr = nullptr,
		};
		if (!messaging->Dispatch(kMsgQuery, &msg, sizeof(msg), kQuickLootPlugin)) {
			logger::warn("[Loot] QuickLoot IE request {} could not be sent.", a_request);
			return false;
		}
		if (msg.responseType != kRespSuccess) {
			logger::warn("[Loot] QuickLoot IE request {} answered {}.", a_request, msg.responseType);
			return false;
		}
		return true;
	}

	void LootPanel::FlushQuickLootMsg()
	{
		if (quickLootMsgPending_.load(std::memory_order_acquire) < 0) return;
		auto* ui = RE::UI::GetSingleton();
		if (!ui || !ui->GameIsPaused()) return;  // not safe for QuickLoot IE 3.x now: the next menu that opens tries again
		const int want = quickLootMsgPending_.exchange(-1, std::memory_order_acq_rel);
		if (want < 0) return;
		QuickLootMsgQuery(want == 1 ? kReqDisableLootMenu : kReqEnableLootMenu);
		logger::info("[Loot] QuickLoot IE told: loot menu {}.", want == 1 ? "off" : "on");
	}

	void LootPanel::Install()
	{
		// QuickLoot IE 4.x exports its interface by name (its API header is MIT); only the first two
		// virtuals are used, so a two-entry interface with the same order is enough.
		if (const auto dll = ::GetModuleHandleA(kQuickLootPlugin); dll) {
			using GetFn = void* (*)();
			if (const auto fn = reinterpret_cast<GetFn>(::GetProcAddress(dll, "GetQuickLootInterfaceV20")); fn) {
				quickLoot_ = static_cast<QuickLootV20*>(fn());
			}
			// 3.x: no export, the SKSE message server instead (it starts at kPostLoad; we are at kDataLoaded)
			if (!quickLoot_) quickLootMsg_ = QuickLootMsgConnect();
		}
		logger::info("[Loot] QuickLoot IE API: {}.",
			quickLoot_ ? "found (4.x interface)" : (quickLootMsg_ ? "found (3.x messages)" : "not present"));
		if (auto* ui = RE::UI::GetSingleton(); ui) {
			static MenuSink s_sink;
			ui->AddEventSink<RE::MenuOpenCloseEvent>(&s_sink);
		}
		ApplyQuickLootMode();
	}

	void LootPanel::ApplyQuickLootMode()
	{
		const int mode = Core::ConfigManager::GetSingleton()->Get().lootMode;
		if (mode == appliedMode_) return;
		const bool off = mode >= 1;
		const bool wasOff = appliedMode_ >= 1;
		appliedMode_ = mode;
		if (!QuickLootActive() || off == wasOff) return;
		if (quickLoot_) {
			if (off) quickLoot_->DisableLootMenu(kPluginName);
			else quickLoot_->EnableLootMenu(kPluginName);
		} else {
			// sent from the game thread while the game is paused (FlushQuickLootMsg)
			quickLootMsgPending_.store(off ? 1 : 0, std::memory_order_release);
			Core::QueueMainTask([]() { LootPanel::GetSingleton()->FlushQuickLootMsg(); });
		}
		logger::info("[Loot] QuickLoot {} (mode {}).", off ? "disabled" : "enabled", mode);
	}

	bool LootPanel::Update(float a_dt)
	{
		DoUpdate(a_dt);
		return visible_.load(std::memory_order_acquire);
	}

	void LootPanel::DoUpdate(float a_dt)
	{
		ApplyQuickLootMode();
		auto* model = Game::InventoryModel::GetSingleton();
		bool  show = false;
		if (appliedMode_ == 2 && GameplayFrame()) {
			RE::TESObjectREFR* target = nullptr;
			if (auto* pick = RE::CrosshairPickData::GetSingleton(); pick) {
				auto ptr = pick->GetActiveTarget().get();
				target = ptr.get();
			}
			// a body (or anything) the player has picked up and drags: not looted while held
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (target && Game::InventoryModel::IsLootable(target) && !(player && player->IsGrabbing())) {
				if (target->GetFormID() != targetId_) {
					targetId_ = target->GetFormID();
					selected_ = scroll_ = 0;
					selectedId_ = 0;
					fade_ = 0.0f;
				}
				model->SetContainer(target);
				model->RefreshContainer();
				show = true;
			}
		}
		if (!show && targetId_ != 0) {
			targetId_ = 0;
			if (!InventoryMenu::IsOpen()) model->SetContainer(nullptr);
		}
		fade_ = show ? std::min(1.0f, fade_ + a_dt * 8.0f) : 0.0f;

		if (show) {
			const auto& items = model->Container().items;
			const int   n = static_cast<int>(items.size());
			// keep the selection on the same item while the list changes
			if (selectedId_ != 0) {
				for (int i = 0; i < n; ++i) {
					if (items[i].key == selectedId_) {
						selected_ = i;
						break;
					}
				}
			}
			selected_ += wheel_.exchange(0, std::memory_order_acq_rel);
			selected_ = n > 0 ? std::clamp(selected_, 0, n - 1) : 0;
			selectedId_ = n > 0 ? items[selected_].key : 0;
			hasItems_.store(n > 0, std::memory_order_release);
		} else {
			wheel_.store(0, std::memory_order_release);
			hasItems_.store(false, std::memory_order_release);
		}
		visible_.store(show, std::memory_order_release);
	}

	std::array<std::string, 3> LootPanel::KeyLabels()
	{
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		auto game = [](std::string_view a_event) -> std::string {
			auto* cm = RE::ControlMap::GetSingleton();
			const std::uint32_t k = cm ? cm->GetMappedKey(a_event, RE::INPUT_DEVICE::kKeyboard) : 0xFFu;
			return k > 0 && k < 0xFF ? Utils::KeyCodes::ScanCodeToName(static_cast<int>(k)) : std::string(a_event);
		};
		auto* ue = RE::UserEvents::GetSingleton();
		const std::string act = ue ? game(ue->activate.c_str()) : std::string("E");
		return {
			cfg.lootKeyTake ? Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.lootKeyTake)) : act,
			cfg.lootKeyTakeAll ? Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.lootKeyTakeAll)) : (ue ? game(ue->readyWeapon.c_str()) : std::string("R")),
			cfg.lootKeyOpen ? Utils::KeyCodes::ScanCodeToName(static_cast<int>(cfg.lootKeyOpen)) : "Shift+" + act,
		};
	}

	bool LootPanel::ConsumeInput(const RE::ButtonEvent* a_btn)
	{
		if (!a_btn || !visible_.load(std::memory_order_acquire)) {
			press_ = {};
			return false;
		}
		const auto dev = a_btn->GetDevice();
		const auto code = a_btn->GetIDCode();
		if (dev == RE::INPUT_DEVICE::kMouse && (code == RE::BSWin32MouseDevice::Key::kWheelUp || code == RE::BSWin32MouseDevice::Key::kWheelDown)) {
			if (a_btn->IsDown()) wheel_.fetch_add(code == RE::BSWin32MouseDevice::Key::kWheelUp ? -1 : 1, std::memory_order_acq_rel);
			return true;
		}

		// The rest of a press (held, released) belongs to what its key went down for. Matched again on
		// release, a combo's key alone (E of Ctrl+E) would be taken for the combo and eaten.
		if (!a_btn->IsDown()) {
			if (press_.role == PressRole::None || press_.device != dev || press_.code != code) return false;
			if (!a_btn->IsPressed()) {
				const PressRole role = press_.role;
				const bool      take = press_.takeOnRelease;
				press_ = {};
				if (role == PressRole::Take && take) Core::QueueMainTask([]() { LootPanel::GetSingleton()->TakeSelected(); });
				return true;
			}
			// held: Activate held long enough grabs (drags a body) instead of taking, as QuickLoot IE does
			if (press_.role == PressRole::Take && press_.takeOnRelease && press_.activate) {
				static const auto* grabDelay = RE::GetINISetting("fZKeyDelay:Controls");
				const float        delay = grabDelay ? grabDelay->GetFloat() : 0.5f;
				if (a_btn->HeldDuration() >= delay && TryGrab()) press_.takeOnRelease = false;
			}
			return true;
		}

		auto* ue = RE::UserEvents::GetSingleton();
		if (!ue) return false;
		const auto          cfg = Core::ConfigManager::GetSingleton()->Get();
		const bool          items = hasItems_.load(std::memory_order_acquire);
		const int           dx = Utils::KeyCodes::InputEventToDXScanCode(a_btn);
		const std::uint32_t ux = dx > 0 ? static_cast<std::uint32_t>(dx) : 0u;
		auto hit = [&](std::uint32_t a_key) { return a_key && ux && Utils::KeyCodes::ComboMatches(a_key, ux); };
		const auto& ev = a_btn->QUserEvent();
		const bool  activate = ev == ue->activate;
		const bool  shift = (::GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;

		// A key set in the settings, or the game's key for what is not set. A held Shift does not stop a
		// plain key from matching, so the key with more modifiers is tried first: with E / Shift+E /
		// Ctrl+E, Shift+E is take all, not take.
		struct Candidate
		{
			PressRole role;
			bool      match;
			int       mods;
		};
		auto mods = [](std::uint32_t a_key) { return std::popcount(a_key & ~static_cast<std::uint32_t>(Utils::KeyCodes::kKeyMask)); };
		Candidate cands[3] = {
			{ PressRole::Open, cfg.lootKeyOpen ? hit(cfg.lootKeyOpen) : (activate && shift), cfg.lootKeyOpen ? mods(cfg.lootKeyOpen) : 1 },
			{ PressRole::Take, items && (cfg.lootKeyTake ? hit(cfg.lootKeyTake) : activate), mods(cfg.lootKeyTake) },
			{ PressRole::TakeAll, items && (cfg.lootKeyTakeAll ? hit(cfg.lootKeyTakeAll) : ev == ue->readyWeapon), mods(cfg.lootKeyTakeAll) },
		};
		std::stable_sort(std::begin(cands), std::end(cands), [](const Candidate& a, const Candidate& b) { return a.mods > b.mods; });
		PressRole role = PressRole::None;
		for (const auto& c : cands) {
			if (c.match) {
				role = c.role;
				break;
			}
		}
		if (role == PressRole::None) return false;  // empty and on Activate: the game opens it

		press_ = { role, dev, code, activate, false };
		switch (role) {
		case PressRole::Open:
			Core::QueueMainTask([]() { LootPanel::GetSingleton()->OpenTransfer(); });
			break;
		case PressRole::Take:
			// on the game's Activate key the take waits for the release (a hold grabs); another key takes now
			if (activate) press_.takeOnRelease = true;
			else Core::QueueMainTask([]() { LootPanel::GetSingleton()->TakeSelected(); });
			break;
		case PressRole::TakeAll:
			Core::QueueMainTask([]() { LootPanel::GetSingleton()->TakeAll(); });
			break;
		default:
			break;
		}
		return true;
	}

	bool LootPanel::TryGrab()
	{
		// input hook, game thread: the same way QuickLoot IE starts the game's own grab
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) return false;
		player->StartGrabObject();
		if (!player->IsGrabbing()) return false;
		// the game must not also activate (open) the body when the key comes up
		if (auto* controls = RE::PlayerControls::GetSingleton(); controls && controls->GetActivateHandler()) {
			controls->GetActivateHandler()->SetHeldButtonActionSuccess(true);
		}
		visible_.store(false, std::memory_order_release);
		return true;
	}

	void LootPanel::TakeSelected()
	{
		auto*       model = Game::InventoryModel::GetSingleton();
		const auto& items = model->Container().items;
		for (const auto& it : items) {
			if (it.key == selectedId_) {
				model->TakeFromContainer(it, it.count);
				return;
			}
		}
	}

	void LootPanel::TakeAll()
	{
		Game::InventoryModel::GetSingleton()->TakeAllFromContainer();
	}

	void LootPanel::OpenTransfer()
	{
		const auto& cont = Game::InventoryModel::GetSingleton()->Container();
		if (cont.refId == 0) return;
		InventoryMenu::RequestOpenForContainer(cont.ref);
	}

	void LootPanel::Render(ImVec2 a_display)
	{
		if (!visible_.load(std::memory_order_acquire)) return;
		const SkinScope colours;
		const auto& cont = Game::InventoryModel::GetSingleton()->Container();
		const auto  cfg = Core::ConfigManager::GetSingleton()->Get();
		auto*       dl = ImGui::GetForegroundDrawList();
		const float a = fade_;
		const float fs = ImGui::GetFontSize();
		const float rowH = std::floor(fs * 2.0f);
		const float w = std::floor(std::max(300.0f, a_display.x * 0.19f));
		const int   n = static_cast<int>(cont.items.size());
		const int   rows = std::min(n, std::max(3, cfg.lootMaxRows));
		if (selected_ < scroll_) scroll_ = selected_;
		if (selected_ >= scroll_ + rows) scroll_ = selected_ - rows + 1;
		scroll_ = std::clamp(scroll_, 0, std::max(0, n - rows));

		const float headH = fs * 1.9f;
		const float footH = fs * 1.6f;
		const float h = headH + (n == 0 ? rowH : rowH * rows) + footH + 8.0f;
		const ImVec2 p0(std::floor(a_display.x * 0.5f + a_display.x * 0.06f), std::floor(a_display.y * 0.5f - h * 0.35f));
		const ImVec2 p1(p0.x + w, p0.y + h);

		// panel: dark glass with a warm frame
		dl->AddRectFilledMultiColor(p0, p1, SkinDark(16, 15, 14, static_cast<int>(225 * a)), SkinDark(16, 15, 14, static_cast<int>(225 * a)),
			SkinDark(8, 7, 7, static_cast<int>(235 * a)), SkinDark(8, 7, 7, static_cast<int>(235 * a)));
		dl->AddRect(p0, p1, IM_COL32(120, 102, 76, static_cast<int>(160 * a)), 3.0f);
		dl->AddRectFilled(p0, ImVec2(p0.x + 3, p1.y), cont.owned ? IM_COL32(210, 70, 60, static_cast<int>(230 * a)) : IM_COL32(200, 160, 90, static_cast<int>(230 * a)));

		// header
		const char* title = cont.name.empty() ? Tr("Container", "Контейнер") : cont.name.c_str();
		dl->AddText(nullptr, fs * 1.1f, ImVec2(p0.x + 12, p0.y + 6), Col(SkinInk(ImVec4(0.94f, 0.91f, 0.84f, 1)), a), title);
		if (cont.owned) {
			const char*  st = Tr("STEAL", "КРАЖА");
			const ImVec2 ts = ImGui::CalcTextSize(st);
			dl->AddText(ImVec2(p1.x - ts.x - 10, p0.y + 8), Col(SkinInk(ImVec4(0.92f, 0.35f, 0.31f, 1)), a), st);
		}
		dl->AddLine(ImVec2(p0.x + 8, p0.y + headH), ImVec2(p1.x - 8, p0.y + headH), IM_COL32(120, 102, 76, static_cast<int>(110 * a)));

		// rows
		float y = p0.y + headH + 4;
		if (n == 0) {
			dl->AddText(ImVec2(p0.x + 14, y + (rowH - fs) * 0.5f), Col(Theme::kMuted, a), Tr("Empty", "Пусто"));
			y += rowH;
		}
		auto* cap = HUD::ItemCapture::GetSingleton();
		auto* icons = HUD::IconRenderer::GetSingleton();
		for (int i = scroll_; i < scroll_ + rows && i < n; ++i) {
			const auto& it = cont.items[i];
			const bool  sel = i == selected_;
			const ImVec2 r0(p0.x + 6, y), r1(p1.x - 6, y + rowH - 2);
			if (sel) {
				dl->AddRectFilledMultiColor(r0, r1, IM_COL32(120, 90, 50, static_cast<int>(120 * a)), IM_COL32(60, 45, 25, static_cast<int>(40 * a)),
					IM_COL32(60, 45, 25, static_cast<int>(40 * a)), IM_COL32(120, 90, 50, static_cast<int>(120 * a)));
				dl->AddRect(r0, r1, IM_COL32(220, 180, 110, static_cast<int>(200 * a)), 2.0f);
			}
			// icon: cached 3D sprite when there is one, vector icon otherwise
			const float  is = rowH - 8;
			const ImVec2 i0(r0.x + 4, y + 3), i1(i0.x + is, i0.y + is);
			const auto*  spr = cfg.inventory3DIcons ? cap->GetSprite(it.obj, true) : nullptr;
			if (spr && spr->srv) {
				dl->AddImage(spr->texId, i0, i1, spr->uv0, spr->uv1, IM_COL32(255, 255, 255, static_cast<int>(255 * a)));
			} else {
				const ImVec4 tint = HUD::DefaultIconTint(it.icon);
				icons->DrawIcon(dl, it.icon, ImVec2(i0.x + 2, i0.y + 2), ImVec2(i1.x - 2, i1.y - 2), Col(SkinInk(tint), a), a);
			}
			ImVec4 nameCol = it.quest ? ImVec4(1.0f, 0.78f, 0.30f, 1) : it.enchanted ? ImVec4(0.45f, 0.68f, 1.0f, 1) : ImVec4(0.93f, 0.91f, 0.86f, 1);
			std::string label = it.name;
			if (it.count > 1) label += std::format(" ({})", it.count);
			dl->PushClipRect(r0, ImVec2(r1.x - 70, r1.y), true);
			dl->AddText(ImVec2(i1.x + 8, y + (rowH - fs) * 0.5f - 1), Col(SkinInk(nameCol), a), label.c_str());
			dl->PopClipRect();
			// value / weight on the right
			const std::string vw = it.formId == kGoldId ? std::string{} : std::format("{}  {:.1f}", it.value, it.weight);
			const ImVec2      ts = ImGui::CalcTextSize(vw.c_str());
			dl->AddText(ImVec2(r1.x - ts.x - 6, y + (rowH - fs) * 0.5f - 1), Col(Theme::kMuted, a), vw.c_str());
			y += rowH;
		}
		if (n > rows) {
			// scroll indicator
			const float trackH = rowH * rows;
			const float th = std::max(10.0f, trackH * rows / n);
			const float ty = p0.y + headH + 4 + (trackH - th) * (static_cast<float>(scroll_) / std::max(1, n - rows));
			dl->AddRectFilled(ImVec2(p1.x - 4, ty), ImVec2(p1.x - 2, ty + th), IM_COL32(200, 170, 120, static_cast<int>(150 * a)), 1.0f);
		}

		// key hints
		const auto [kTake, kAll, kOpen] = KeyLabels();
		std::string hints = std::format("[{}] {}   [{}] {}   [{}] {}", kTake, Tr("Take", "Взять"), kAll, Tr("Take all", "Взять всё"), kOpen, Tr("Open", "Открыть"));
		dl->AddText(ImVec2(p0.x + 12, p1.y - footH + 2), Col(Theme::kMuted, a), hints.c_str());
	}
}

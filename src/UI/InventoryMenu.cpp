#include "UI/InventoryMenu.h"
#include "Utils/ThreadLog.h"
#include "Game/AlchemyModel.h"
#include "Game/EnchantModel.h"
#include "API/EleriumApiServer.h"
#include "Core/Config.h"
#include "Game/InventoryModel.h"
#include "Game/MagicModel.h"
#include "Game/QuickSlots.h"
#include "UI/MagicWindow.h"
#include "Game/CraftModel.h"
#include "Game/TemperModel.h"
#include "UI/CraftWindow.h"
#include "Game/PlayerPreview.h"
#include "HUD/ItemCapture.h"
#include "HUD/IconPrewarm.h"
#include "Utils/SafeStage.h"
#include "UI/InventoryWindow.h"
#include "UI/OverlayRenderer.h"
#include "UI/TweenWindow.h"
#include "UI/TutorialHints.h"
#include "UI/SleepWaitWindow.h"
#include "UI/Diagnostics.h"
#include "Core/MainTask.h"
#include "Utils/FormUtils.h"
#include "UI/Localization.h"
#include <RE/S/SendHUDMessage.h>

namespace Elerium::UI
{
	namespace
	{
		// Hand-crafting mods that play their own scene over the vanilla crafting menu at a bench (EvoDube's
		// Hearth* series): the DLL that owns this bench when it is loaded, else nullptr.
		const char* HandcraftModAt(const RE::TESFurniture* a_bench)
		{
			if (!a_bench) return nullptr;
			using T = RE::TESFurniture::WorkBenchData::BenchType;
			const auto  type = a_bench->workBenchData.benchType.get();
			const char* dll = nullptr;
			if (type == T::kAlchemy || type == T::kAlchemyExperiment) dll = "Hearthbrew.dll";
			else if (type == T::kSmithingWeapon) dll = "Hearthedging.dll";
			else if (type == T::kCreateObject && (a_bench->HasKeywordString("CraftingCookpot") || a_bench->HasKeywordString("BYOHCraftingOven"))) dll = "Hearthcooking.dll";
			return dll && ::GetModuleHandleA(dll) ? dll : nullptr;
		}

		void QueueUiMessage(const char* a_menu, RE::UI_MESSAGE_TYPE a_type)
		{
			if (auto* q = RE::UIMessageQueue::GetSingleton(); q) {
				q->AddMessage(a_menu, a_type, nullptr);
			}
		}
	}

	// Replaces the vanilla InventoryMenu when [Inventory] replace_vanilla_inventory = true.
	// The vanilla menu drives the same Inventory3DManager, so ours only opens once it has
	// fully closed.
	class InventoryMenu::MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
		{
			if (!a_event) return RE::BSEventNotifyControl::kContinue;
			InventoryMenu::TrackOtherMenu(*a_event);
			if (a_event->opening && a_event->menuName == MENU_NAME) Diagnostics::GetSingleton()->Opened();
			// what is said below about this opening decides whose hint is ours to close
			if (a_event->opening && !InventoryMenu::IsOpen() &&
			    (a_event->menuName == RE::BarterMenu::MENU_NAME || a_event->menuName == RE::FavoritesMenu::MENU_NAME || a_event->menuName == RE::CraftingMenu::MENU_NAME)) {
				TutorialHints::Replaced(TutorialHints::Menu::None);
			}
			if (InventoryMenu::VanillaMenus() && !InventoryMenu::IsOpen()) {
				// F11: the vanilla menus stay as they are (closing ours still has to be noticed below - nothing pending then)
				if (a_event->opening) {
					Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Switched);
					return RE::BSEventNotifyControl::kContinue;
				}
			}
			if (a_event->menuName == RE::InventoryMenu::MENU_NAME) {
				if (a_event->opening) {
					const auto cfg = Core::ConfigManager::GetSingleton()->Get();
					if (cfg.inventoryEnabled && cfg.replaceVanillaInventory && !InventoryMenu::IsOpen()) {
						Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
						pendingOpenAfterVanilla_.store(true, std::memory_order_release);
						QueueUiMessage(RE::InventoryMenu::MENU_NAME.data(), RE::UI_MESSAGE_TYPE::kHide);
					}
				} else if (pendingOpenAfterVanilla_.exchange(false, std::memory_order_acq_rel)) {
					QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
				}
			} else if (a_event->menuName == RE::ContainerMenu::MENU_NAME) {
				if (a_event->opening) {
					// Loot, steal and pickpocket; follower inventories (kNPCMode) keep the vanilla menu.
					const auto cfg = Core::ConfigManager::GetSingleton()->Get();
					const auto mode = RE::ContainerMenu::GetContainerMode();
					const bool pick = mode == RE::ContainerMenu::ContainerMode::kPickpocket;
					const bool mate = mode == RE::ContainerMenu::ContainerMode::kNPCMode;
					if (cfg.inventoryEnabled && !InventoryMenu::IsOpen() &&
					    (((cfg.replaceContainerMenu || cfg.lootMode == 3) &&
					         (mode == RE::ContainerMenu::ContainerMode::kLoot || mode == RE::ContainerMenu::ContainerMode::kSteal || (pick && cfg.replacePickpocketMenu))) ||
					        (mate && cfg.replaceFollowerMenu))) {
						RE::TESObjectREFRPtr ref;
						RE::TESObjectREFR::LookupByHandle(RE::ContainerMenu::GetTargetRefHandle(), ref);
						// only when ours can take it: otherwise the vanilla menu stays rather than nothing opening
						if (ref && Game::InventoryModel::IsOpenableContainer(ref.get())) {
							pendingContainer_ = ref->GetHandle();
							pendingPickpocket_ = pick && ref->As<RE::Actor>() != nullptr;
							pendingFollower_ = mate && ref->As<RE::Actor>() != nullptr;
							Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
							pendingContainerAfterVanilla_.store(true, std::memory_order_release);
							QueueUiMessage(RE::ContainerMenu::MENU_NAME.data(), RE::UI_MESSAGE_TYPE::kHide);
							logger::info("[InventoryMenu] container menu on {:08X} -> Elerium loot window.", ref->GetFormID());
						} else {
							Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::NoTarget);
							logger::info("[InventoryMenu] container menu kept vanilla (target {}).", ref ? "not a container" : "not found");
						}
					} else if (a_event->opening) {
						logger::info("[InventoryMenu] container menu kept vanilla (mode {}, enabled {}, ours open {}).", static_cast<int>(mode),
							cfg.inventoryEnabled && (cfg.replaceContainerMenu || cfg.lootMode == 3), InventoryMenu::IsOpen());
					}
				} else if (pendingContainerAfterVanilla_.exchange(false, std::memory_order_acq_rel)) {
					QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
				}
			} else if (a_event->menuName == RE::CraftingMenu::MENU_NAME) {
				if (a_event->opening) {
					const auto cfg = Core::ConfigManager::GetSingleton()->Get();
					// each bench kind has its own switch: turning the forge page off leaves tempering / alchemy replaced
					if (cfg.inventoryEnabled && (cfg.replaceCraftingMenu || cfg.replaceTemperingMenu || cfg.replaceAlchemyMenu || cfg.replaceEnchantingMenu) && !InventoryMenu::IsOpen()) {
						auto  menu = RE::UI::GetSingleton()->GetMenu<RE::CraftingMenu>();
						auto* sub = menu ? menu->GetCraftingSubMenu() : nullptr;
						auto* bench = sub ? sub->furniture : nullptr;
						if (!bench) bench = Game::CraftModel::OccupiedBench();  // the sub-menu may not be built yet
						logger::info("[InventoryMenu] crafting menu: sub-menu {}, bench {:08X} '{}', type {}, skill {}.", sub ? "yes" : "no",
							bench ? bench->GetFormID() : 0, bench ? FormUtils::GetDisplayName(bench) : std::string{},
							bench ? static_cast<int>(bench->workBenchData.benchType.underlying()) : -1,
							bench ? static_cast<int>(bench->workBenchData.usesSkill.underlying()) : -1);
						const char* yieldTo = cfg.yieldToHandcraftMods ? HandcraftModAt(bench) : nullptr;
						if (yieldTo) {
							// the mod plays its own scene over the vanilla menu here; both taking it at once
							// left two paused menus fighting over the keys (the game looked frozen)
							Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Yielded, yieldTo);
							logger::info("[InventoryMenu] bench {:08X} left vanilla for {} (yield_to_handcraft_mods).", bench->GetFormID(), yieldTo);
						} else if (bench && cfg.replaceCraftingMenu && Game::CraftModel::Handles(bench) && menu && menu->uiMovie) {
							// the vanilla menu stays open underneath, unseen, and closes with ours: the player
							// gets up from the bench the game's own way (closing it at once let animation mods
							// sit the player down again and the bench open again - no way out with Esc)
							TutorialHints::Replaced(TutorialHints::Menu::Crafting);
							pendingBench_ = bench->GetFormID();
							menu->uiMovie->SetVisible(false);
							pendingCraftHidden_ = true;
							Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
							QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
						} else if (bench && cfg.replaceCraftingMenu && Game::CraftModel::Handles(bench)) {
							TutorialHints::Replaced(TutorialHints::Menu::Crafting);
							pendingBench_ = bench->GetFormID();
							Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
							pendingCraftAfterVanilla_.store(true, std::memory_order_release);
							QueueUiMessage(RE::CraftingMenu::MENU_NAME.data(), RE::UI_MESSAGE_TYPE::kHide);
							logger::info("[InventoryMenu] crafting menu at {:08X} -> Elerium crafting page.", bench->GetFormID());
						} else if (bench && cfg.replaceAlchemyMenu && menu && menu->uiMovie &&
						           bench->workBenchData.benchType.get() == RE::TESFurniture::WorkBenchData::BenchType::kAlchemy) {
							// alchemy: as tempering, the vanilla menu mixes underneath, unseen
							TutorialHints::Replaced(TutorialHints::Menu::Crafting);
							menu->uiMovie->SetVisible(false);
							pendingAlchemy_ = true;
							Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
							QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
							logger::info("[InventoryMenu] alchemy at {:08X} -> Elerium page over the hidden vanilla menu.", bench->GetFormID());
						} else if (bench && cfg.replaceEnchantingMenu && menu && menu->uiMovie &&
						           (bench->workBenchData.benchType.get() == RE::TESFurniture::WorkBenchData::BenchType::kEnchanting ||
						            bench->workBenchData.benchType.get() == RE::TESFurniture::WorkBenchData::BenchType::kEnchantingExperiment)) {
							// enchanting: as tempering, the vanilla menu does it underneath, unseen
							TutorialHints::Replaced(TutorialHints::Menu::Crafting);
							menu->uiMovie->SetVisible(false);
							pendingEnchant_ = true;
							Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
							QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
							logger::info("[InventoryMenu] enchanting at {:08X} -> Elerium page over the hidden vanilla menu.", bench->GetFormID());
						} else if (bench && cfg.replaceTemperingMenu && menu && menu->uiMovie &&
						           (bench->workBenchData.benchType.get() == RE::TESFurniture::WorkBenchData::BenchType::kSmithingWeapon ||
						            bench->workBenchData.benchType.get() == RE::TESFurniture::WorkBenchData::BenchType::kSmithingArmor)) {
							// tempering: the vanilla menu stays open (it does the improving) but is not shown
							TutorialHints::Replaced(TutorialHints::Menu::Crafting);
							menu->uiMovie->SetVisible(false);
							pendingTemper_ = true;
							Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
							QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
							logger::info("[InventoryMenu] tempering at {:08X} -> Elerium page over the hidden vanilla menu.", bench->GetFormID());
						} else {
							logger::info("[InventoryMenu] crafting menu kept vanilla ({}).", bench ? "alchemy / enchanting, or switched off" : "no bench found");
						}
					}
				} else if (pendingCraftAfterVanilla_.exchange(false, std::memory_order_acq_rel)) {
					QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
				} else if (temperOpen_.load(std::memory_order_acquire) || alchemyOpen_.load(std::memory_order_acquire) || enchantOpen_.load(std::memory_order_acquire) || craftHiddenOpen_.load(std::memory_order_acquire)) {
					// the vanilla tempering menu went away under ours (a script, the game): ours goes too
					InventoryMenu::RequestClose();
				}
			} else if (a_event->menuName == RE::MagicMenu::MENU_NAME) {
				if (a_event->opening) {
					const auto cfg = Core::ConfigManager::GetSingleton()->Get();
					if (cfg.inventoryEnabled && cfg.replaceMagicMenu && !InventoryMenu::IsOpen()) {
						Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
						pendingMagicAfterVanilla_.store(true, std::memory_order_release);
						QueueUiMessage(RE::MagicMenu::MENU_NAME.data(), RE::UI_MESSAGE_TYPE::kHide);
						logger::info("[InventoryMenu] magic menu -> Elerium magic page.");
					}
				} else if (pendingMagicAfterVanilla_.exchange(false, std::memory_order_acq_rel)) {
					openOnMagic_.store(true, std::memory_order_release);
					QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
				}
			} else if (a_event->menuName == RE::FavoritesMenu::MENU_NAME) {
				if (a_event->opening) {
					const auto cfg = Core::ConfigManager::GetSingleton()->Get();
					if (cfg.inventoryEnabled && cfg.replaceFavoritesMenu && !InventoryMenu::IsOpen()) {
						Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
						TutorialHints::Replaced(TutorialHints::Menu::Favorites);
						pendingFavoritesAfterVanilla_.store(true, std::memory_order_release);
						QueueUiMessage(RE::FavoritesMenu::MENU_NAME.data(), RE::UI_MESSAGE_TYPE::kHide);
						logger::info("[InventoryMenu] favourites menu -> Elerium favourites panel.");
					}
				} else if (pendingFavoritesAfterVanilla_.exchange(false, std::memory_order_acq_rel)) {
					openOnFavorites_.store(true, std::memory_order_release);
					QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
				}
			} else if (a_event->menuName == RE::TweenMenu::MENU_NAME) {
				if (a_event->opening) {
					// the vanilla Tab menu stays open (skills, map and wait open through it), invisible; ours on top
					const auto cfg = Core::ConfigManager::GetSingleton()->Get();
					if (cfg.inventoryEnabled && cfg.replaceTweenMenu && !InventoryMenu::IsOpen() && !InventoryMenu::GamepadInUse()) {
						TweenWindow::GetSingleton()->SetVanillaVisible(false);
						Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
						InventoryMenu::RequestOpenTween();
					} else if (cfg.inventoryEnabled && cfg.replaceTweenMenu && InventoryMenu::GamepadInUse()) {
						Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Gamepad);
					}
				} else {
					TweenWindow::GetSingleton()->OnVanillaClosed();
					if (InventoryMenu::TweenOpen()) InventoryMenu::RequestClose();  // closed by the game or a script
				}
			} else if (a_event->menuName == RE::SleepWaitMenu::MENU_NAME) {
				if (a_event->opening) {
					// the vanilla menu stays open (it sleeps and waits), invisible; our panel on top
					const auto cfg = Core::ConfigManager::GetSingleton()->Get();
					if (cfg.inventoryEnabled && cfg.replaceSleepWaitMenu && !InventoryMenu::IsOpen() && !InventoryMenu::GamepadInUse()) {
						SleepWaitWindow::GetSingleton()->SetVanillaVisible(false);
						Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
						InventoryMenu::RequestOpenSleepWait();
					} else if (cfg.inventoryEnabled && cfg.replaceSleepWaitMenu && InventoryMenu::GamepadInUse()) {
						Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Gamepad);
					}
				} else if (InventoryMenu::SleepWaitOpen()) {
					InventoryMenu::RequestClose();  // done sleeping / waiting (or closed by the game)
				}
			} else if (a_event->menuName == RE::GiftMenu::MENU_NAME) {
				if (a_event->opening) {
					// the vanilla gift menu stays open, invisible, until ours closes: the script waiting on
					// it then gets the gifts' value as the vanilla menu would give it
					const auto cfg = Core::ConfigManager::GetSingleton()->Get();
					auto       menu = RE::UI::GetSingleton()->GetMenu<RE::GiftMenu>();
					if (cfg.inventoryEnabled && cfg.replaceGiftMenu && !InventoryMenu::IsOpen() && menu && menu->uiMovie) {
						const bool           giving = menu->IsPlayerGifting();
						RE::TESObjectREFRPtr other;
						RE::TESObjectREFR::LookupByHandle(giving ? RE::GiftMenu::GetReceiverRefHandle() : RE::GiftMenu::GetGifterRefHandle(), other);
						if (other && other->As<RE::Actor>() && (giving || menu->IsPlayerReceiving())) {
							auto* filter = RE::GiftMenu::GetFilterList();
							pendingGift_ = PendingGift{ other->GetHandle(), giving, filter ? filter->GetFormID() : 0, RE::GiftMenu::GetShowStolenItems() };
							menu->uiMovie->SetVisible(false);
							Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
							QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
							logger::info("[InventoryMenu] gift menu ({} {:08X}, filter {:08X}) -> Elerium gift window.", giving ? "to" : "from", other->GetFormID(),
								filter ? filter->GetFormID() : 0);
						} else {
							Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::NoTarget);
							logger::info("[InventoryMenu] gift menu kept vanilla (the other side not found).");
						}
					}
				} else if (InventoryMenu::GiftOpen()) {
					InventoryMenu::RequestClose();  // closed by a script or the game
				}
			} else if (a_event->menuName == RE::BarterMenu::MENU_NAME) {
				if (a_event->opening) {
					// The vanilla menu opens first (the game restocks the vendor chest then), and is
					// swapped for ours. Closing ours goes back to the conversation, as vanilla does.
					const auto cfg = Core::ConfigManager::GetSingleton()->Get();
					if (cfg.inventoryEnabled && cfg.replaceBarterMenu && !InventoryMenu::IsOpen()) {
						RE::TESObjectREFRPtr ref;
						RE::TESObjectREFR::LookupByHandle(RE::BarterMenu::GetTargetRefHandle(), ref);
						auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
						if (actor) {
							pendingMerchant_ = actor->GetHandle();
							Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::Ours);
							TutorialHints::Replaced(TutorialHints::Menu::Barter);
							pendingBarterAfterVanilla_.store(true, std::memory_order_release);
							QueueUiMessage(RE::BarterMenu::MENU_NAME.data(), RE::UI_MESSAGE_TYPE::kHide);
							logger::info("[InventoryMenu] barter menu with {:08X} -> Elerium trade window.", actor->GetFormID());
						} else {
							Diagnostics::GetSingleton()->Note(a_event->menuName.c_str(), Diagnostics::Menu::NoTarget);
							logger::info("[InventoryMenu] barter menu kept vanilla (no merchant found).");
						}
					}
				} else if (pendingBarterAfterVanilla_.exchange(false, std::memory_order_acq_rel)) {
					QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// ---- other menus over ours ----
	namespace
	{
		bool CountsAsOver(std::string_view a_name, const RE::IMenu* a_menu)
		{
			if (a_name == InventoryMenu::MENU_NAME || a_name.starts_with("Elerium") || a_name == RE::CursorMenu::MENU_NAME ||
			    a_name == RE::HUDMenu::MENU_NAME || a_name == RE::FaderMenu::MENU_NAME || a_name == RE::LoadingMenu::MENU_NAME) {
				return false;
			}
			// the game's own confirmations / hints always mean "wait for me"
			if (a_name == RE::MessageBoxMenu::MENU_NAME || a_name == RE::TutorialMenu::MENU_NAME) return true;
			return a_menu && (a_menu->UsesCursor() || a_menu->PausesGame() || a_menu->Modal());
		}
	}

	void InventoryMenu::TrackOtherMenu(const RE::MenuOpenCloseEvent& a_event)
	{
		const std::string name = a_event.menuName.c_str();
		if (name == MENU_NAME) {
			if (!a_event.opening) {
				others_.clear();
				otherOnTop_.store(false, std::memory_order_release);
			}
			return;
		}
		const auto it = std::find(others_.begin(), others_.end(), name);
		if (a_event.opening) {
			if (!IsOpen() || it != others_.end()) return;
			if (name == RE::TutorialMenu::MENU_NAME && TutorialHints::Hiding()) return;  // gone before it is seen
			auto* ui = RE::UI::GetSingleton();
			const auto menu = ui ? ui->GetMenu(a_event.menuName) : nullptr;
			if (!CountsAsOver(name, menu.get())) return;
			others_.push_back(name);
			logger::info("[InventoryMenu] '{}' opened over ours: ours steps aside until it closes.", name);
		} else if (it != others_.end()) {
			others_.erase(it);
			logger::info("[InventoryMenu] '{}' closed{}.", name, others_.empty() ? ": ours is back" : "");
		}
		otherOnTop_.store(!others_.empty(), std::memory_order_release);
	}

	void InventoryMenu::PruneOtherMenus()
	{
		// a menu taken off the stack without a close event must not leave ours hidden for good
		if (others_.empty()) return;
		auto* ui = RE::UI::GetSingleton();
		if (!ui) return;
		std::erase_if(others_, [ui](const std::string& a_n) { return !ui->IsMenuOpen(a_n); });
		otherOnTop_.store(!others_.empty(), std::memory_order_release);
	}

	void InventoryMenu::ToggleVanillaMenus()
	{
		SetVanillaMenus(!VanillaMenus());
	}

	void InventoryMenu::SetVanillaMenus(bool a_on)
	{
		if (vanillaMenus_.exchange(a_on, std::memory_order_acq_rel) == a_on) return;
		logger::info("[InventoryMenu] vanilla menus {}.", a_on ? "ON (Elerium leaves them alone)" : "off (Elerium replaces them again)");
		RE::SendHUDMessage::ShowHUDMessage(a_on ? Tr("Elerium: the vanilla menus (the same key switches back)", "Elerium: ванильные меню (та же клавиша - вернуть)")
		                         : Tr("Elerium: Elerium's menus again", "Elerium: снова меню Elerium"));
	}

	bool InventoryMenu::GamepadInUse()
	{
		// the Tab and sleep / wait panels are mouse-and-keyboard only: with a gamepad the vanilla ones stay
		auto* idm = RE::BSInputDeviceManager::GetSingleton();
		return idm && idm->IsGamepadEnabled();
	}

	void InventoryMenu::ResetSession()
	{
		// a save is loaded / a new game: nothing asked for in the last one may open now
		pendingOpenAfterVanilla_.store(false, std::memory_order_release);
		pendingContainerAfterVanilla_.store(false, std::memory_order_release);
		pendingBarterAfterVanilla_.store(false, std::memory_order_release);
		pendingMagicAfterVanilla_.store(false, std::memory_order_release);
		pendingFavoritesAfterVanilla_.store(false, std::memory_order_release);
		pendingCraftAfterVanilla_.store(false, std::memory_order_release);
		openOnMagic_.store(false, std::memory_order_release);
		openOnFavorites_.store(false, std::memory_order_release);
		openOnTween_.store(false, std::memory_order_release);
		openOnSleep_.store(false, std::memory_order_release);
		getUpCheckAt_.store(0, std::memory_order_release);
		pendingContainer_ = {};
		pendingMerchant_ = {};
		pendingPickpocket_ = pendingFollower_ = false;
		pendingTemper_ = pendingAlchemy_ = pendingEnchant_ = pendingCraftHidden_ = false;
		pendingGift_.reset();
		pendingBench_ = 0;
		TutorialHints::Replaced(TutorialHints::Menu::None);
		if (!IsOpen()) {
			others_.clear();
			otherOnTop_.store(false, std::memory_order_release);
		}
	}

	void InventoryMenu::Register()
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui) return;
		ui->Register(MENU_NAME, Creator);
		static MenuSink s_sink;
		ui->AddEventSink<RE::MenuOpenCloseEvent>(&s_sink);
		logger::info("[InventoryMenu] registered '{}'.", MENU_NAME);
	}

	bool InventoryMenu::CanOpenNow()
	{
		auto* ui = RE::UI::GetSingleton();
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!ui || !player || !player->Is3DLoaded()) return false;
		if (!Core::ConfigManager::GetSingleton()->Get().inventoryEnabled) return false;
		if (OverlayRenderer::GetSingleton()->IsEditorOpen()) return false;
		static constexpr std::string_view kBlocking[] = {
			RE::InventoryMenu::MENU_NAME, RE::ContainerMenu::MENU_NAME, RE::BarterMenu::MENU_NAME,
			RE::GiftMenu::MENU_NAME, RE::MagicMenu::MENU_NAME, RE::MapMenu::MENU_NAME,
			RE::DialogueMenu::MENU_NAME, RE::LoadingMenu::MENU_NAME, RE::MainMenu::MENU_NAME,
			RE::Console::MENU_NAME, RE::BookMenu::MENU_NAME, RE::LockpickingMenu::MENU_NAME,
			RE::FavoritesMenu::MENU_NAME, RE::CraftingMenu::MENU_NAME, RE::JournalMenu::MENU_NAME,
			RE::StatsMenu::MENU_NAME, RE::SleepWaitMenu::MENU_NAME, RE::RaceSexMenu::MENU_NAME,
			RE::TrainingMenu::MENU_NAME, RE::LevelUpMenu::MENU_NAME, RE::TweenMenu::MENU_NAME,
			// AE (1.6.x)
			"Marketplace Menu"sv, "Creation Club Menu"sv, "Mod Manager Menu"sv
		};
		for (const auto name : kBlocking) {
			if (ui->IsMenuOpen(name)) return false;
		}
		// a mod's menu that is not in the list above (a quest journal, a staff enchanter, a list or wheel
		// menu, a scene menu): one that pauses the game or is modal is not opened over
		const auto ours = ui->GetMenu(MENU_NAME);
		for (const auto& m : ui->menuStack) {
			if (!m || m == ours || m->menuFlags.all(RE::UI_MENU_FLAGS::kAlwaysOpen)) continue;
			if (m->menuFlags.any(RE::UI_MENU_FLAGS::kPausesGame, RE::UI_MENU_FLAGS::kModal)) return false;
		}
		return true;
	}

	void InventoryMenu::RequestOpen()
	{
		if (IsOpen() || !CanOpenNow()) return;
		QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
	}

	void InventoryMenu::RequestOpenForContainer(RE::ObjectRefHandle a_ref)
	{
		if (IsOpen() || !CanOpenNow()) return;
		pendingContainer_ = a_ref;
		QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
	}

	void InventoryMenu::RequestOpenMagic()
	{
		if (IsOpen() || !CanOpenNow()) return;
		openOnMagic_.store(true, std::memory_order_release);
		QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
	}

	void InventoryMenu::RequestOpenFavorites()
	{
		if (IsOpen() || !CanOpenNow()) return;
		openOnFavorites_.store(true, std::memory_order_release);
		QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
	}

	void InventoryMenu::OpenEmptyFavoritesSoon()
	{
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		if (!cfg.inventoryEnabled || !cfg.replaceFavoritesMenu || VanillaMenus() || IsOpen()) return;
		std::thread([]() {
			std::this_thread::sleep_for(std::chrono::milliseconds(200));
			Core::QueueMainTask([]() {
				auto* ui = RE::UI::GetSingleton();
				auto* cm = RE::ControlMap::GetSingleton();
				if (IsOpen() || VanillaMenus() || !ui || ui->IsMenuOpen(RE::FavoritesMenu::MENU_NAME) || pendingFavoritesAfterVanilla_.load() || openOnFavorites_.load()) return;
				if (!cm || !cm->IsMenuControlsEnabled() || !CanOpenNow()) return;
				// with favourites the game's menu would be up by now: it was kept shut by something else
				if (auto* mf = RE::MagicFavorites::GetSingleton(); mf && !mf->spells.empty()) return;
				const auto& items = Game::InventoryModel::GetSingleton()->Refresh(true).items;
				if (std::ranges::any_of(items, [](const Game::InvItem& i) { return i.favorite; })) return;
				logger::info("[InventoryMenu] favourites key, nothing marked: Elerium's panel opens empty.");
				RequestOpenFavorites();
			});
		}).detach();
	}

	void InventoryMenu::RequestOpenTween()
	{
		if (IsOpen() || openOnTween_.exchange(true, std::memory_order_acq_rel)) return;
		QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
	}

	void InventoryMenu::RequestOpenSleepWait()
	{
		if (IsOpen() || openOnSleep_.exchange(true, std::memory_order_acq_rel)) return;
		QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kShow);
	}

	void InventoryMenu::QuitVanillaCrafting()
	{
		Core::QueueMainTask([]() {
			auto* ui = RE::UI::GetSingleton();
			if (ui && ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME)) {
				if (auto menu = ui->GetMenu<RE::CraftingMenu>(); menu && menu->uiMovie) menu->uiMovie->SetVisible(true);
				RE::CraftingMenu::QuitMenu();
				logger::info("[InventoryMenu] the vanilla crafting menu quits (the player gets up).");
			}
			// should the player still sit there once it has gone, the watchdog gets them up
			getUpCheckAt_.store(::GetTickCount64() + 1500, std::memory_order_release);
		});
	}

	void InventoryMenu::Watchdog()
	{
		static std::uint64_t lastCheck = 0, oursSince = 0, craftSince = 0;
		const std::uint64_t  now = ::GetTickCount64();
		if (now - lastCheck < 250) return;
		lastCheck = now;
		auto* ui = RE::UI::GetSingleton();
		if (!ui) return;
		// after a bench: still seated with no crafting menu and no window of ours - get up
		if (const auto at = getUpCheckAt_.load(std::memory_order_acquire); at && now >= at) {
			getUpCheckAt_.store(0, std::memory_order_release);
			auto* p = RE::PlayerCharacter::GetSingleton();
			if (p && p->GetOccupiedFurniture() && !ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME) && !IsOpen()) {
				p->StopInteractingQuick(false);
				logger::warn("[InventoryMenu] still seated after the bench closed: got up.");
			}
		}
		if (now - lastWatch_ < 1000) return;
		lastWatch_ = now;
		// ours in the game's menu stack while we think it is closed
		if (!IsOpen() && ui->IsMenuOpen(MENU_NAME)) {
			if (!oursSince) oursSince = now;
			else if (now - oursSince > 2000) {
				logger::warn("[Watchdog] '{}' is open in the game but not shown: closing it (saving would stay off).", MENU_NAME);
				QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kForceHide);
				oursSince = 0;
			}
		} else {
			oursSince = 0;
		}
		// a hidden vanilla sleep / wait or gift menu with no window of ours over it: shown again
		{
			static std::uint64_t sleepSince = 0, giftSince = 0;
			auto check = [&](RE::GPtr<RE::IMenu> a_m, std::uint64_t& a_since, const char* a_what) {
				const bool hidden = a_m && a_m->uiMovie && !a_m->uiMovie->GetVisible();
				if (hidden && !IsOpen() && !openOnSleep_.load(std::memory_order_acquire) && !pendingGift_) {
					if (!a_since) a_since = now;
					else if (now - a_since > 2000) {
						logger::warn("[Watchdog] a hidden vanilla {} menu was left alone: shown again.", a_what);
						a_m->uiMovie->SetVisible(true);
						a_since = 0;
					}
				} else {
					a_since = 0;
				}
			};
			check(ui->GetMenu(RE::SleepWaitMenu::MENU_NAME), sleepSince, "sleep / wait");
			check(ui->GetMenu(RE::GiftMenu::MENU_NAME), giftSince, "gift");
		}
		// a hidden vanilla crafting menu with no window of ours over it
		auto menu = ui->GetMenu<RE::CraftingMenu>();
		const bool hiddenVanilla = menu && menu->uiMovie && !menu->uiMovie->GetVisible();
		if (hiddenVanilla && !IsOpen()) {
			if (!craftSince) craftSince = now;
			else if (now - craftSince > 2000) {
				logger::warn("[Watchdog] a hidden vanilla crafting menu was left open: closing it.");
				// as its own "Exit": it also gets the player up from the bench (a raw hide left them seated)
				QuitVanillaCrafting();
				craftSince = 0;
			}
		} else {
			craftSince = 0;
		}
	}

	void InventoryMenu::RequestClose()
	{
		if (!IsOpen()) return;
		QueueUiMessage(MENU_NAME, RE::UI_MESSAGE_TYPE::kHide);
	}

	void InventoryMenu::Toggle()
	{
		if (IsOpen()) RequestClose();
		else RequestOpen();
	}

	RE::IMenu* InventoryMenu::Creator()
	{
		return new InventoryMenu();
	}

	InventoryMenu::InventoryMenu()
	{
		using Flags = RE::UI_MENU_FLAGS;
		// kPausesGame is required: Inventory3DManager::Render() draws nothing while the game runs.
		// no kAllowSaving: a save made now would store the turned player and the locked camera controls
		menuFlags.set(Flags::kPausesGame, Flags::kDisablePauseMenu, Flags::kUsesMenuContext, Flags::kCustomRendering);
		depthPriority = 3;
	}

	InventoryMenu::~InventoryMenu()
	{
		if (shown_) OnHide();  // removed by the engine without a hide message
	}

	RE::UI_MESSAGE_RESULTS InventoryMenu::ProcessMessage(RE::UIMessage& a_message)
	{
		switch (*a_message.type) {
		case RE::UI_MESSAGE_TYPE::kShow:
			OnShow();
			return RE::UI_MESSAGE_RESULTS::kHandled;
		case RE::UI_MESSAGE_TYPE::kHide:
		case RE::UI_MESSAGE_TYPE::kForceHide:
			OnHide();
			break;
		default:
			break;
		}
		return RE::IMenu::ProcessMessage(a_message);
	}

	void InventoryMenu::OnShow()
	{
		Utils::LogThreadOnce("the menu's OnShow");
		if (shown_) return;
		shown_ = true;
		if (auto* cm = RE::ControlMap::GetSingleton()) menuControlsOn_ = cm->IsMenuControlsEnabled();
		open_.store(true, std::memory_order_release);
		if (openOnTween_.exchange(false, std::memory_order_acq_rel)) {
			// the Tab menu: no bag, no character view, no 3D icons
			tween_ = true;
			tweenOpen_.store(true, std::memory_order_release);
			InventoryWindow::GetSingleton()->SetPage(InventoryWindow::Page::Tween);
			TweenWindow::GetSingleton()->OnOpen();
			OverlayRenderer::GetSingleton()->SetInventoryOpen(true);
			return;
		}
		if (openOnSleep_.exchange(false, std::memory_order_acq_rel)) {
			// the sleep / wait panel: no bag, no character view, no 3D icons
			sleep_ = true;
			sleepOpen_.store(true, std::memory_order_release);
			InventoryWindow::GetSingleton()->SetPage(InventoryWindow::Page::SleepWait);
			SleepWaitWindow::GetSingleton()->OnOpen();
			OverlayRenderer::GetSingleton()->SetInventoryOpen(true);
			return;
		}
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		const auto gift = std::exchange(pendingGift_, std::nullopt);
		if (gift) {
			gift_ = true;
			giftOpen_.store(true, std::memory_order_release);
			pendingContainer_ = gift->other;
		}
		auto*      cap = HUD::ItemCapture::GetSingleton();
		cap->SetIconSize(cfg.inventoryIconSize);
		cap->SetBrightness(cfg.inventoryIconNormalize ? cfg.inventoryIconBrightness : 0.0f);
		const bool temper = std::exchange(pendingTemper_, false);
		const bool alchemy = std::exchange(pendingAlchemy_, false);
		const bool enchant = std::exchange(pendingEnchant_, false);
		const bool craftHidden = std::exchange(pendingCraftHidden_, false);
		// a hidden vanilla crafting menu underneath owns the 3D item scene; our icons come from the disk cache only
		// the hidden vanilla gift menu owns the 3D item scene too
		if (cfg.inventory3DIcons && !temper && !alchemy && !enchant && !craftHidden && !gift_) {
			cap->OnMenuOpen();
			// while the window is open and nothing on screen waits: icons for what is around (loot panel,
			// workbenches - neither can capture its own)
			if (cfg.inventoryIconPrewarm) Utils::SafeStage("IconPrewarm", 0, []() { HUD::IconPrewarm::OnMenuOpen(); });
		}
		if (gift_) {
			if (auto* mgr = RE::Inventory3DManager::GetSingleton()) mgr->UnloadInventoryItem();
		}
		if (craftHidden) {
			craftHiddenOpen_ = true;
			if (auto* mgr = RE::Inventory3DManager::GetSingleton()) mgr->UnloadInventoryItem();
		}
		{
			// transfer mode when opened for a container, plain inventory otherwise
			auto* model = Game::InventoryModel::GetSingleton();
			auto  merchantPtr = pendingMerchant_.get();
			pendingMerchant_ = {};
			auto  refPtr = pendingContainer_.get();
			pendingContainer_ = {};
			auto* ref = refPtr.get();
			barter_ = merchantPtr.get() != nullptr;
			{
				auto* bench = pendingBench_ ? RE::TESForm::LookupByID<RE::TESFurniture>(pendingBench_) : nullptr;
				pendingBench_ = 0;
				craft_ = bench != nullptr && !barter_;
				Game::CraftModel::GetSingleton()->SetBench(craft_ ? bench : nullptr);
				if (temper && !barter_ && Game::TemperModel::GetSingleton()->Attach()) {
					craft_ = true;
					temperOpen_ = true;
				}
				if (alchemy && !barter_ && Game::AlchemyModel::GetSingleton()->Attach()) {
					craft_ = true;
					alchemyOpen_ = true;
				}
				if (enchant && !barter_ && Game::EnchantModel::GetSingleton()->Attach()) {
					craft_ = true;
					enchantOpen_ = true;
				}
				if ((temper && !temperOpen_) || (alchemy && !alchemyOpen_) || (enchant && !enchantOpen_)) {
					// could not take the bench over: the vanilla menu comes back, ours goes
					if (auto menu = RE::UI::GetSingleton()->GetMenu<RE::CraftingMenu>(); menu && menu->uiMovie) menu->uiMovie->SetVisible(true);
					logger::warn("[InventoryMenu] could not attach to the {} menu: it stays vanilla.", temper ? "tempering" : alchemy ? "alchemy" : "enchanting");
					craft_ = true;  // at a bench all the same: no character view while ours goes
					RequestClose();
				}
			}
			if (barter_) {
				model->SetBarter(merchantPtr.get());
			} else {
				// a ref the game's own container menu opened is trusted (not loaded / remote storage too)
				const bool ok = ref && (Game::InventoryModel::IsLootable(ref) || Game::InventoryModel::IsOpenableContainer(ref));
				if (ref && !ok) logger::warn("[InventoryMenu] {:08X} cannot be looted here; plain inventory.", ref->GetFormID());
				model->SetContainer(ok ? ref : nullptr);
				// always set: the same NPC may be pickpocketed now and looted as a corpse later (same ref)
				model->SetPickpocket(ok && pendingPickpocket_ ? ref->As<RE::Actor>() : nullptr);
				model->SetFollower(ok && pendingFollower_ ? ref->As<RE::Actor>() : nullptr);
				if (gift) {
					auto* filter = gift->filter ? RE::TESForm::LookupByID<RE::BGSListForm>(gift->filter) : nullptr;
					model->SetGift(ok ? ref->As<RE::Actor>() : nullptr, gift->giving, filter, gift->showStolen);
				} else {
					model->SetGift(nullptr, true, nullptr, false);
				}
			}
			pendingPickpocket_ = false;
			pendingFollower_ = false;
			if (model->ContainerRefId()) model->RefreshContainer(true);
		}
		Game::InventoryModel::GetSingleton()->Refresh(true);
		InventoryWindow::GetSingleton()->OnOpen();
		{
			const bool magic = openOnMagic_.exchange(false, std::memory_order_acq_rel) && !barter_;
			favorites_ = openOnFavorites_.exchange(false, std::memory_order_acq_rel) && !barter_ && !craft_ && Game::InventoryModel::GetSingleton()->ContainerRefId() == 0;
			InventoryWindow::GetSingleton()->SetPage(craft_ ? InventoryWindow::Page::Craft : favorites_ ? InventoryWindow::Page::Favorites
			                                         : magic ? InventoryWindow::Page::Magic : InventoryWindow::Page::Items);
			MagicWindow::GetSingleton()->OnOpen();
			CraftWindow::GetSingleton()->OnOpen();
			Game::MagicModel::GetSingleton()->Refresh(true);
		}
		// trading happens in a conversation: its camera stays (the stage shows the merchant)
		if (!barter_ && !craft_ && !favorites_ && !gift_) Game::PlayerPreview::GetSingleton()->Begin();
		OverlayRenderer::GetSingleton()->SetInventoryOpen(true);
		API::EmitUiEvent(EleriumAPI::UiEventType::MenuOpened, 0, -1, static_cast<std::int32_t>(InventoryWindow::GetSingleton()->GetPage()));
		RE::PlaySound("UIMenuOK");
	}

	void InventoryMenu::OnHide()
	{
		if (!shown_) return;
		shown_ = false;
		open_.store(false, std::memory_order_release);
		TutorialHints::Replaced(TutorialHints::Menu::None);
		if (std::exchange(tween_, false)) {
			tweenOpen_.store(false, std::memory_order_release);
			InventoryWindow::GetSingleton()->SetPage(InventoryWindow::Page::Items);
			OverlayRenderer::GetSingleton()->SetInventoryOpen(false);
			TweenWindow::GetSingleton()->OnClosed();
			return;
		}
		if (std::exchange(sleep_, false)) {
			sleepOpen_.store(false, std::memory_order_release);
			InventoryWindow::GetSingleton()->SetPage(InventoryWindow::Page::Items);
			OverlayRenderer::GetSingleton()->SetInventoryOpen(false);
			SleepWaitWindow::GetSingleton()->OnClosed();
			return;
		}
		InventoryWindow::GetSingleton()->OnClose();
		if (!barter_ && !craft_ && !favorites_ && !gift_) Game::PlayerPreview::GetSingleton()->End();
		if (std::exchange(gift_, false)) {
			// the vanilla gift menu closes now: the script gets the value of what changed hands
			giftOpen_.store(false, std::memory_order_release);
			auto*              model = Game::InventoryModel::GetSingleton();
			const std::int32_t value = model->GiftValue();
			model->SetGift(nullptr, true, nullptr, false);
			model->SetContainer(nullptr);
			if (auto menu = RE::UI::GetSingleton()->GetMenu<RE::GiftMenu>(); menu) {
				menu->GetRuntimeData().totalValueTransferred = value;
				if (menu->uiMovie) menu->uiMovie->SetVisible(true);
				QueueUiMessage(RE::GiftMenu::MENU_NAME.data(), RE::UI_MESSAGE_TYPE::kHide);
			}
			logger::info("[Gift] closed, value {}.", value);
		}
		favorites_ = false;
		const bool wasCraft = std::exchange(craft_, false);
		if (wasCraft) Game::CraftModel::GetSingleton()->SetBench(nullptr);
		// Ours was over a hidden vanilla crafting menu: that one quits as its own "Exit? Yes" does
		// (CraftingMenu::QuitMenu - it also gets the player up from the bench). A raw hide message
		// left the player seated, and the next key opened the bench again.
		const bool atBench = craftHiddenOpen_.exchange(false, std::memory_order_acq_rel) | alchemyOpen_.exchange(false, std::memory_order_acq_rel) |
		                     temperOpen_.exchange(false, std::memory_order_acq_rel) | enchantOpen_.exchange(false, std::memory_order_acq_rel);
		Game::EnchantModel::GetSingleton()->Detach();
		Game::AlchemyModel::GetSingleton()->Detach();
		Game::TemperModel::GetSingleton()->Detach();
		if (atBench) QuitVanillaCrafting();
		else if (wasCraft) getUpCheckAt_.store(::GetTickCount64() + 1500, std::memory_order_release);  // the vanilla menu went first: still seated?
		if (barter_) Game::InventoryModel::GetSingleton()->SetContainer(nullptr);  // the bag's prices go
		barter_ = false;
		HUD::ItemCapture::GetSingleton()->OnMenuClose();
		Game::InventoryModel::GetSingleton()->ClearNewFlags();
		OverlayRenderer::GetSingleton()->SetInventoryOpen(false);
		API::EmitUiEvent(EleriumAPI::UiEventType::MenuClosed);
		Core::ConfigManager::GetSingleton()->FlushIfDirty();
		RE::PlaySound("UIMenuCancel");
		// a book / poison asked for while open runs now that the vanilla menu can be on top
		if (auto fn = Game::InventoryModel::TakeAfterClose()) Core::QueueMainTask(std::move(fn));
	}

	void InventoryMenu::AdvanceMovie(float a_interval, std::uint32_t a_currentTime)
	{
		Utils::LogThreadOnce("the menu's AdvanceMovie");
		// Menus keep advancing while the game is paused: this is our main-thread tick.
		// Equips are queued by the engine and fire no container event, so also refresh twice a second.
		refreshTimer_ += a_interval;
		PruneOtherMenus();
		// Game.DisablePlayerControls(abMenu = true) is how scripts shut the vanilla inventory / magic menu
		// (an item used from it that spawns something, starts a scene...); the script then waits for the
		// menus to be gone. Ours goes the same way. Only on the change, and not over the benches, the
		// sleep / wait panel, the Tab menu or gifts (those follow their vanilla menu, which is still open).
		// another menu over ours (a script's box, a mod's list) may switch the menu controls off for itself:
		// that is judged once it has gone (menuControlsOn_ is kept as it was until then)
		if (auto* cm = RE::ControlMap::GetSingleton(); cm && !OtherMenuOnTop()) {
			const bool on = cm->IsMenuControlsEnabled();
			if (menuControlsOn_ && !on && !sleep_ && !tween_ && !gift_ && !craft_ && !temperOpen_.load(std::memory_order_relaxed) &&
			    !alchemyOpen_.load(std::memory_order_relaxed) && !enchantOpen_.load(std::memory_order_relaxed) && !craftHiddenOpen_.load(std::memory_order_relaxed) &&
			    !OverlayRenderer::GetSingleton()->IsEditorOpen() && !OverlayRenderer::GetSingleton()->IsSetupOpen()) {
				logger::info("[InventoryMenu] the menu controls were turned off (a script): closing, as the vanilla menu does.");
				RequestClose();
			}
			menuControlsOn_ = on;
		}
		if (sleep_) {
			RE::IMenu::AdvanceMovie(a_interval, a_currentTime);
			return;
		}
		if (tween_) {
			// the Tab menu: only its header (the clock, the XP) - once a second
			if (refreshTimer_ >= 1.0f) {
				refreshTimer_ = 0.0f;
				TweenWindow::GetSingleton()->UpdateHeader();
			}
			RE::IMenu::AdvanceMovie(a_interval, a_currentTime);
			return;
		}
		const bool periodic = refreshTimer_ >= 0.5f;
		if (periodic) refreshTimer_ = 0.0f;
		auto* model = Game::InventoryModel::GetSingleton();
		model->Refresh(periodic || model->ConsumeBurst());
		if (model->ContainerRefId()) model->RefreshContainer(periodic);
		// the magic pane, and the spells in the doll's hands, read it whichever page is up
		Game::MagicModel::GetSingleton()->Refresh(false);
		Game::QuickSlots::GetSingleton()->RequestRefresh();
		if (craft_) Game::CraftModel::GetSingleton()->Refresh(false);
		if (temperOpen_.load(std::memory_order_relaxed)) Game::TemperModel::GetSingleton()->Refresh(false);
		if (alchemyOpen_.load(std::memory_order_relaxed)) Game::AlchemyModel::GetSingleton()->Refresh(false);
		if (enchantOpen_.load(std::memory_order_relaxed)) Game::EnchantModel::GetSingleton()->Refresh(false);
		if (!OtherMenuOnTop()) Game::PlayerPreview::GetSingleton()->Tick(a_interval);  // the camera is left alone under another menu
		RE::IMenu::AdvanceMovie(a_interval, a_currentTime);
	}

	void InventoryMenu::PostDisplay()
	{
		Utils::LogThreadOnce("the menu's PostDisplay (icon captures)");
		// under another menu (a book, a container a script opened) its 3D scene is not ours to draw in
		if (!tween_ && !sleep_ && !gift_ && !OtherMenuOnTop() && Core::ConfigManager::GetSingleton()->IsInventory3DIconsFast()) {
			HUD::ItemCapture::GetSingleton()->PostDisplay();
			Utils::SafeStage("IconPrewarm.Tick", 0, []() { HUD::IconPrewarm::Tick(); });
		}
	}
}

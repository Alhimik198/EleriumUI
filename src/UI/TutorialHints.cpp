#include "UI/TutorialHints.h"

namespace Elerium::UI::TutorialHints
{
	namespace
	{
		std::atomic<Menu> g_replaced{ Menu::None };
		std::atomic<Menu> g_shown{ Menu::None };  // whose hint is open now
		std::atomic<bool> g_hiding{ false };

		// The menu whose hint this message is. The inventory, containers and magic have none in the game.
		Menu MenuOf(const RE::TESForm* a_message)
		{
			using Id = RE::DefaultObjectID;  // right for every runtime, DEFAULT_OBJECT is not
			static constexpr std::pair<Id, Menu> kHints[] = {
				{ Id::kHelpBarter, Menu::Barter },
				{ Id::kHelpFavorites, Menu::Favorites },
				{ Id::kHelpBasicForging, Menu::Crafting },
				{ Id::kHelpBasicCooking, Menu::Crafting },
				{ Id::kHelpBasicSmelting, Menu::Crafting },
				{ Id::kHelpBasicTanning, Menu::Crafting },
				{ Id::kHelpBasicObjectCreation, Menu::Crafting },
				{ Id::kHelpBasicSmithingWeapon, Menu::Crafting },
				{ Id::kHelpBasicSmithingArmor, Menu::Crafting },
				{ Id::kHelpBasicAlchemy, Menu::Crafting },
				{ Id::kHelpBasicEnchanting, Menu::Crafting },
			};
			auto* objects = RE::BGSDefaultObjectManager::GetSingleton();
			if (!objects || !a_message) return Menu::None;
			for (const auto& [id, menu] : kHints) {
				const auto* form = objects->GetObject(id);
				if (form && *form == a_message) return menu;
			}
			return Menu::None;
		}

		// Opened and closed as the game does it, only never seen.
		void Hide(RE::TutorialMenu* a_menu)
		{
			if (g_hiding.exchange(true, std::memory_order_acq_rel)) return;
			if (a_menu && a_menu->uiMovie) a_menu->uiMovie->SetVisible(false);
			if (auto* queue = RE::UIMessageQueue::GetSingleton()) queue->AddMessage(RE::TutorialMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr);
			logger::info("[TutorialHints] the hint for a menu Elerium replaced, closed.");
		}

		struct ProcessMessageHook
		{
			static RE::UI_MESSAGE_RESULTS thunk(RE::TutorialMenu* a_this, RE::UIMessage& a_message)
			{
				const auto type = a_message.type.get();
				if (type == RE::UI_MESSAGE_TYPE::kHide || type == RE::UI_MESSAGE_TYPE::kForceHide) {
					g_shown.store(Menu::None, std::memory_order_release);
					g_hiding.store(false, std::memory_order_release);
					return orig(a_this, a_message);
				}
				if (type != RE::UI_MESSAGE_TYPE::kShow) return orig(a_this, a_message);

				// read first: the data goes back to its pool with the message
				const auto* data = static_cast<const RE::TESFormUIData*>(a_message.data);
				const auto  menu = data ? MenuOf(data->data) : Menu::None;
				const auto  result = orig(a_this, a_message);
				g_hiding.store(false, std::memory_order_release);  // a new hint, whatever became of the last one
				g_shown.store(menu, std::memory_order_release);
				if (menu != Menu::None && menu == g_replaced.load(std::memory_order_acquire)) Hide(a_this);
				return result;
			}
			static inline REL::Relocation<decltype(thunk)> orig;
		};
	}

	void Install()
	{
		static bool s_done = false;
		if (std::exchange(s_done, true)) return;
		REL::Relocation<std::uintptr_t> vt{ RE::VTABLE_TutorialMenu[0] };
		ProcessMessageHook::orig = vt.write_vfunc(0x04, ProcessMessageHook::thunk);
	}

	void Replaced(Menu a_menu)
	{
		g_replaced.store(a_menu, std::memory_order_release);
		// the hint may have come before we took the menu
		if (a_menu == Menu::None || g_shown.load(std::memory_order_acquire) != a_menu) return;
		auto*      ui = RE::UI::GetSingleton();
		const auto menu = ui ? ui->GetMenu<RE::TutorialMenu>() : nullptr;
		if (menu) Hide(menu.get());
	}

	bool Hiding() noexcept { return g_hiding.load(std::memory_order_acquire); }
}

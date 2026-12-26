#include "Game/CraftConfirm.h"
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "UI/InventoryMenu.h"
#include "UI/InventoryWindow.h"
#include "Utils/FormUtils.h"

namespace Elerium::Game::CraftConfirm
{
	namespace
	{
		std::string g_text;  // main thread

		bool Ours(const RE::MessageBoxData* a_data)
		{
			if (!a_data || !a_data->callback.get() || !UI::InventoryMenu::IsOpen()) return false;
			if (UI::InventoryWindow::GetSingleton()->GetPage() != UI::InventoryWindow::Page::Craft) return false;
			if (Core::ConfigManager::GetSingleton()->Get().confirmCrafting) return false;
			static const std::array<std::uintptr_t, 3> s_vtables{
				REL::Relocation<std::uintptr_t>{ RE::VTABLE_CraftingSubMenus__ConstructibleObjectMenu__CreationConfirmCallback[0] }.address(),
				REL::Relocation<std::uintptr_t>{ RE::VTABLE_CraftingSubMenus__SmithingMenu__SmithingConfirmCallback[0] }.address(),
				REL::Relocation<std::uintptr_t>{ RE::VTABLE_CraftingSubMenus__AlchemyMenu__CraftItemCallback[0] }.address()
			};
			return std::ranges::find(s_vtables, *reinterpret_cast<const std::uintptr_t*>(a_data->callback.get())) != s_vtables.end();
		}

		using Queue_t = void (*)(RE::MessageBoxData*);
		Queue_t g_queue = nullptr;

		// instead of MessageBoxData::QueueMessage
		void Thunk(RE::MessageBoxData* a_data)
		{
			if (!Ours(a_data)) {
				g_queue(a_data);
				return;
			}
			g_text = a_data->bodyText.c_str() ? FormUtils::Trim(a_data->bodyText.c_str()) : std::string{};
			logger::info("[Craft] the game asks '{}': answered for the player.", g_text);
			// as the box does it: not inside the call that asks, the menu is still at it
			Core::QueueMainTask([callback = a_data->callback]() {
				auto* ui = RE::UI::GetSingleton();
				if (callback.get() && ui && ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME)) callback->Run(0);
			});
			delete a_data;
		}
	}

	std::string TakeText() { return std::exchange(g_text, {}); }

	void Install()
	{
		if (REL::Module::IsVR()) return;
		static bool s_done = false;
		if (std::exchange(s_done, true)) return;
		const auto queue = REL::Relocation<std::uintptr_t>{ RELOCATION_ID(51422, 52271) }.address();
		g_queue = reinterpret_cast<Queue_t>(queue);
		// where the three menus ask: a call, or a jump at a function's end. {SE id, AE id}, SE 0: only AE
		const bool ae = REL::Module::IsAE();
		const std::array<std::uint64_t, 4> places = ae ? std::array<std::uint64_t, 4>{ 51357, 51356, 51354, 0 } : std::array<std::uint64_t, 4>{ 50451, 50452, 50449, 0 };
		int hooked = 0;
		for (const auto id : places) {
			if (!id) continue;
			const auto from = REL::Relocation<std::uintptr_t>{ REL::ID(id) }.address();
			for (auto p = from; p < from + 0x1000; ++p) {
				const auto op = *reinterpret_cast<const std::uint8_t*>(p);
				if (op != 0xE8 && op != 0xE9) continue;
				std::int32_t rel = 0;
				std::memcpy(&rel, reinterpret_cast<const void*>(p + 1), sizeof(rel));
				if (p + 5 + rel != queue) continue;
				if (op == 0xE8) SKSE::GetTrampoline().write_call<5>(p, Thunk);
				else SKSE::GetTrampoline().write_branch<5>(p, Thunk);
				++hooked;
				break;
			}
		}
		if (hooked == 3) logger::info("[Craft] the crafting menus' own question can be answered for the player.");
		else logger::warn("[Craft] {} of 3 crafting questions found: the others still ask.", hooked);
	}
}

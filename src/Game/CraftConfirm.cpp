#include "Game/CraftConfirm.h"
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "Game/EnchantModel.h"
#include "UI/InventoryMenu.h"
#include "UI/InventoryWindow.h"
#include "Utils/FormUtils.h"

namespace Elerium::Game::CraftConfirm
{
	namespace
	{
		std::string g_text;  // main thread

		enum class Question
		{
			Leave,  // the game asks
			Craft,
			Enchant,
			Learn
		};

		Question Which(const RE::MessageBoxData* a_data)
		{
			if (!a_data || !a_data->callback.get() || !UI::InventoryMenu::IsOpen()) return Question::Leave;
			if (UI::InventoryWindow::GetSingleton()->GetPage() != UI::InventoryWindow::Page::Craft) return Question::Leave;
			const auto vtable = *reinterpret_cast<const std::uintptr_t*>(a_data->callback.get());
			static const auto s_enchant = REL::Relocation<std::uintptr_t>{ RE::VTABLE_CraftingSubMenus__EnchantConstructMenu__EnchantMenuCraftCallback[0] }.address();
			static const auto s_learn = REL::Relocation<std::uintptr_t>{ RE::VTABLE_CraftingSubMenus__EnchantConstructMenu__EnchantMenuDisenchantCallback[0] }.address();
			if (vtable == s_enchant) return EnchantModel::GetSingleton()->TakeAgreed(false) ? Question::Enchant : Question::Leave;
			if (vtable == s_learn) return EnchantModel::GetSingleton()->TakeAgreed(true) ? Question::Learn : Question::Leave;
			if (Core::ConfigManager::GetSingleton()->Get().confirmCrafting) return Question::Leave;
			static const std::array<std::uintptr_t, 3> s_vtables{
				REL::Relocation<std::uintptr_t>{ RE::VTABLE_CraftingSubMenus__ConstructibleObjectMenu__CreationConfirmCallback[0] }.address(),
				REL::Relocation<std::uintptr_t>{ RE::VTABLE_CraftingSubMenus__SmithingMenu__SmithingConfirmCallback[0] }.address(),
				REL::Relocation<std::uintptr_t>{ RE::VTABLE_CraftingSubMenus__AlchemyMenu__CraftItemCallback[0] }.address()
			};
			return std::ranges::find(s_vtables, vtable) != s_vtables.end() ? Question::Craft : Question::Leave;
		}

		// Only the three menus' own calls come here (Install), and of those only the ones that wait for the answers
		// above: a box another mod puts up is never seen by this.
		using Queue_t = void (*)(RE::MessageBoxData*);
		Queue_t g_queue = nullptr;

		std::string Words(const RE::MessageBoxData* a_data) { return a_data->bodyText.c_str() ? FormUtils::PlainText(a_data->bodyText.c_str(), true) : std::string{}; }

		// "You learned ... from destroying this item", with an OK: the words are shown on our page instead
		void LearntThunk(RE::MessageBoxData* a_data)
		{
			if (!a_data || a_data->callback.get() || !UI::InventoryMenu::IsOpen() || !EnchantModel::GetSingleton()->Learning() || Core::ConfigManager::GetSingleton()->Get().confirmCrafting) {
				g_queue(a_data);
				return;
			}
			g_text = Words(a_data);
			logger::info("[Craft] the game tells '{}': shown on the page.", g_text);
			delete a_data;
		}

		// instead of MessageBoxData::QueueMessage
		void Thunk(RE::MessageBoxData* a_data)
		{
			const auto question = Which(a_data);
			if (question == Question::Leave) {
				g_queue(a_data);
				return;
			}
			const std::string text = Words(a_data);
			g_text = question == Question::Craft ? text : std::string{};  // enchanting: a question, no result
			logger::info("[Craft] the game asks '{}': answered for the player.", text);
			// as the box does it: not inside the call that asks, the menu is still at it
			Core::QueueMainTask([callback = a_data->callback, question]() {
				auto* ui = RE::UI::GetSingleton();
				if (!callback.get() || !ui || !ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME)) return;
				const bool same = question == Question::Craft || EnchantModel::GetSingleton()->StillAt(question == Question::Learn);
				if (!same) logger::warn("[Craft] the menu is at something else by now: answered no.");
				callback->Run(same ? 0 : 1);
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
		struct Place
		{
			std::uint64_t se, ae;
			int           questions;  // how many it asks (the enchanting menu's keys: to leave, to enchant)
			Queue_t       thunk{ Thunk };
		};
		static constexpr Place kPlaces[] = { { 50451, 51357, 1 }, { 50452, 51356, 1 }, { 50449, 51354, 1 }, { 50440, 51344, 1 }, { 50487, 51379, 2 }, { 50459, 51363, 1, LearntThunk } };
		constexpr int          kAll = 7;
		int                    hooked = 0;
		for (const auto& place : kPlaces) {
			const auto id = REL::Module::IsAE() ? place.ae : place.se;
			int        left = place.questions;
			const auto from = REL::Relocation<std::uintptr_t>{ REL::ID(id) }.address();
			for (auto p = from; p < from + 0x1000; ++p) {
				const auto op = *reinterpret_cast<const std::uint8_t*>(p);
				if (op != 0xE8 && op != 0xE9) continue;
				std::int32_t rel = 0;
				std::memcpy(&rel, reinterpret_cast<const void*>(p + 1), sizeof(rel));
				if (p + 5 + rel != queue) continue;
				if (op == 0xE8) SKSE::GetTrampoline().write_call<5>(p, place.thunk);
				else SKSE::GetTrampoline().write_branch<5>(p, place.thunk);
				++hooked;
				if (--left == 0) break;
				p += 4;
			}
		}
		if (hooked == kAll) logger::info("[Craft] the crafting menus' own question can be answered for the player.");
		else logger::warn("[Craft] {} of {} crafting questions found: the others still ask.", hooked, kAll);
	}
}

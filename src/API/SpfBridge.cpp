#include "API/SpfBridge.h"

#include "API/SpfPluginApi.h"
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "Game/CombatTracker.h"
#include "Game/InventoryModel.h"
#include "HUD/HudLayoutEngine.h"
#include "UI/InventoryMenu.h"
#include "UI/InventoryWindow.h"
#include "Utils/FormUtils.h"
#include "Utils/ThreadLog.h"

#include <future>

// SPF calls a command on its Python thread. The model belongs to the main thread, so a command is
// queued there and waited for; the model's own actions queue themselves once more, and what they
// did is read by a third task behind them (the queue is first in, first out).

namespace Elerium::API::SpfBridge
{
	namespace
	{
		using json = nlohmann::json;
		using Game::InvCategory;
		using Game::InventoryModel;
		using Game::InvItem;
		using UI::InventoryMenu;
		using UI::InventoryWindow;

		constexpr const char* kPluginId = "EleriumUI";
		constexpr int         kProtocol = 1;
		constexpr int         kPageLimit = 100;
		constexpr std::size_t kReplyRoom = 1024;  // of the reply buffer: all but the items
		constexpr auto        kStartWait = 1500ms;
		constexpr auto        kFinishWait = 1500ms;
		constexpr auto        kMenuWait = 2000ms;

		struct Error
		{
			std::string code;
			std::string text;
		};

		[[noreturn]] void Fail(std::string a_code, std::string a_text) { throw Error{ std::move(a_code), std::move(a_text) }; }

		bool OnMainThread() { return ::GetCurrentThreadId() == Utils::MainThreadId().load(); }

		std::string Dump(const json& a_json) { return a_json.dump(-1, ' ', false, json::error_handler_t::replace); }

		// ------------------------------------------------------------------ the main thread

		enum JobState : int
		{
			kWaiting,
			kRunning,
			kGivenUp
		};

		struct Job
		{
			std::atomic<int>      state{ kWaiting };
			std::promise<json>    result;
			std::function<json()> fn;
		};

		// Runs on the main thread and brings back what it returned or threw. Given up before it began,
		// it never runs: "timeout" means nothing was done.
		json OnMain(std::function<json()> a_fn)
		{
			if (OnMainThread()) return a_fn();
			auto job = std::make_shared<Job>();
			job->fn = std::move(a_fn);
			auto future = job->result.get_future();
			Core::QueueMainTask([job]() {
				int expected = kWaiting;
				if (!job->state.compare_exchange_strong(expected, kRunning)) return;
				try {
					job->result.set_value(job->fn());
				} catch (...) {
					job->result.set_exception(std::current_exception());
				}
			});
			if (future.wait_for(kStartWait) != std::future_status::ready) {
				int expected = kWaiting;
				if (job->state.compare_exchange_strong(expected, kGivenUp)) Fail("timeout", "the game did not answer in time; nothing was done");
				if (future.wait_for(kFinishWait) != std::future_status::ready) Fail("no_answer", "it began but did not end in time; read the state again");
			}
			return future.get();
		}

		// ------------------------------------------------------------------ arguments

		std::int64_t Integer(const json& a_args, const char* a_name, std::int64_t a_default, std::int64_t a_min, std::int64_t a_max)
		{
			const auto it = a_args.find(a_name);
			if (it == a_args.end() || it->is_null()) return a_default;
			if (!it->is_number_integer()) Fail("bad_args", std::format("'{}' must be a whole number", a_name));
			// a number past int64 is unsigned here and would come out negative
			const bool huge = it->is_number_unsigned() && it->get<std::uint64_t>() > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
			const auto v = huge ? 0 : it->get<std::int64_t>();
			if (huge || v < a_min || v > a_max) Fail("bad_args", std::format("'{}' must be from {} to {}", a_name, a_min, a_max));
			return v;
		}

		std::optional<bool> Flag(const json& a_args, const char* a_name)
		{
			const auto it = a_args.find(a_name);
			if (it == a_args.end() || it->is_null()) return std::nullopt;
			if (!it->is_boolean()) Fail("bad_args", std::format("'{}' must be true or false", a_name));
			return it->get<bool>();
		}

		constexpr std::int64_t kMaxU32 = std::numeric_limits<std::uint32_t>::max();

		struct Which
		{
			RE::FormID                   id{ 0 };
			std::optional<std::uint32_t> sig;
			std::int32_t                 count{ 1 };
		};

		Which ReadWhich(const json& a_args)
		{
			Which w;
			w.id = static_cast<RE::FormID>(Integer(a_args, "form_id", 0, 0, kMaxU32));
			if (!w.id) Fail("bad_args", "'form_id' is missing");
			if (const auto it = a_args.find("sig"); it != a_args.end() && !it->is_null()) w.sig = static_cast<std::uint32_t>(Integer(a_args, "sig", 0, 0, kMaxU32));
			w.count = static_cast<std::int32_t>(Integer(a_args, "count", 1, 1, std::numeric_limits<std::int32_t>::max()));
			return w;
		}

		// ------------------------------------------------------------------ what is open (main thread)

		enum class Mode
		{
			Closed,
			Bag,
			Container,
			Barter,
			Pickpocket,
			Follower,
			GiftGive,
			GiftTake,
			Other
		};

		const char* ModeName(Mode a_mode)
		{
			switch (a_mode) {
			case Mode::Closed: return "closed";
			case Mode::Bag: return "bag";
			case Mode::Container: return "container";
			case Mode::Barter: return "barter";
			case Mode::Pickpocket: return "pickpocket";
			case Mode::Follower: return "follower";
			case Mode::GiftGive: return "gift_give";
			case Mode::GiftTake: return "gift_take";
			default: return "other";
			}
		}

		// The model keeps the container of the loot panel (what is under the crosshair) too: it only
		// counts while the window is open on the items.
		Mode CurrentMode()
		{
			if (!InventoryMenu::IsOpen()) return Mode::Closed;
			if (InventoryWindow::GetSingleton()->GetPage() != InventoryWindow::Page::Items) return Mode::Other;
			auto* model = InventoryModel::GetSingleton();
			if (model->ContainerRefId() == 0) return Mode::Bag;
			const auto& c = model->Container();
			if (c.barter) return Mode::Barter;
			if (c.pickpocket) return Mode::Pickpocket;
			if (c.gift != 0) return c.gift == 1 ? Mode::GiftGive : Mode::GiftTake;
			if (c.follower) return Mode::Follower;
			return Mode::Container;
		}

		bool HasOtherSide(Mode a_mode) { return a_mode != Mode::Closed && a_mode != Mode::Bag && a_mode != Mode::Other; }

		const char* PageName()
		{
			if (!InventoryMenu::IsOpen()) return "closed";
			switch (InventoryWindow::GetSingleton()->GetPage()) {
			case InventoryWindow::Page::Items: return "items";
			case InventoryWindow::Page::Magic: return "magic";
			case InventoryWindow::Page::Craft: return "craft";
			case InventoryWindow::Page::Favorites: return "favorites";
			case InventoryWindow::Page::Tween: return "tween";
			case InventoryWindow::Page::SleepWait: return "sleep_wait";
			default: return "other";
			}
		}

		void NeedGame()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* ui = RE::UI::GetSingleton();
			if (!player || !ui || !player->Is3DLoaded() || ui->IsMenuOpen(RE::MainMenu::MENU_NAME) || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)) {
				Fail("not_in_game", "no game is being played");
			}
		}

		// Another menu over ours has the player's attention (a question, a book): nothing moves under it.
		void NeedUncovered()
		{
			if (InventoryMenu::IsOpen() && InventoryMenu::OtherMenuOnTop()) Fail("covered", "another menu is open over the window");
		}

		Mode NeedMode(std::initializer_list<Mode> a_allowed)
		{
			const auto mode = CurrentMode();
			if (std::ranges::find(a_allowed, mode) == a_allowed.end()) {
				if (mode == Mode::Closed) Fail("window_closed", "Elerium's window is not open");
				Fail("wrong_mode", std::format("not possible in mode '{}'", ModeName(mode)));
			}
			NeedUncovered();
			return mode;
		}

		// ------------------------------------------------------------------ items (main thread)

		const char* CategoryKey(InvCategory a_cat)
		{
			// not CategoryName: that one is in the player's language
			switch (a_cat) {
			case InvCategory::Weapons: return "weapons";
			case InvCategory::Armor: return "armor";
			case InvCategory::Clothing: return "clothing";
			case InvCategory::Jewelry: return "jewelry";
			case InvCategory::Potions: return "potions";
			case InvCategory::Food: return "food";
			case InvCategory::Ingredients: return "ingredients";
			case InvCategory::Books: return "books";
			case InvCategory::Scrolls: return "scrolls";
			case InvCategory::SoulGems: return "soul_gems";
			case InvCategory::Ammo: return "ammo";
			case InvCategory::Keys: return "keys";
			default: return "misc";
			}
		}

		// Bag: neither worn nor kept for an outfit or a quick slot. Merchant: not their own clothes.
		std::int32_t Available(const InvItem& a_item, bool a_bag, Mode a_mode)
		{
			if (a_bag) return InventoryModel::BagCount(a_item, false);
			return a_mode == Mode::Barter ? std::max(0, a_item.count - a_item.wornCount) : a_item.count;
		}

		// a fraction the game may hand over as inf / nan is not JSON
		double Num(float a_v) { return std::isfinite(a_v) ? std::round(static_cast<double>(a_v) * 1000.0) / 1000.0 : 0.0; }

		json ItemJson(const InvItem& a_item, bool a_bag, Mode a_mode)
		{
			return json{
				{ "form_id", a_item.formId },
				{ "sig", a_item.sig },
				{ "name", a_item.name },
				{ "category", CategoryKey(a_item.category) },
				{ "count", a_item.count },
				{ "available", Available(a_item, a_bag, a_mode) },
				{ "worn", a_item.worn },
				{ "worn_left", a_item.wornLeft },
				{ "favorite", a_item.favorite },
				{ "stolen", a_item.stolen },
				{ "quest", a_item.quest },
				{ "enchanted", a_item.enchanted },
				{ "value", a_item.value },
				{ "weight", Num(a_item.weight) },
				{ "rating", Num(a_item.rating) },
				{ "price", a_mode == Mode::Barter ? a_item.price : 0 },
				{ "tradable", a_item.tradable },
				{ "pick_chance", a_item.pickChance }
			};
		}

		InvItem Find(const Which& a_which, bool a_bag, Mode a_mode)
		{
			auto*       model = InventoryModel::GetSingleton();
			const auto& items = a_bag ? model->Refresh(true).items : model->RefreshContainer(true).items;
			const InvItem* found = nullptr;
			for (const auto& it : items) {
				if (it.formId != a_which.id || (a_which.sig && it.sig != *a_which.sig)) continue;
				if (!found) found = &it;
				// no copy named: one that can be moved rather than one that is worn
				if (a_which.sig || Available(it, a_bag, a_mode) > 0) {
					found = &it;
					break;
				}
			}
			if (!found) Fail("no_item", std::format("no such item {:08X} {}", a_which.id, a_bag ? "in the bag" : "on the other side"));
			return *found;
		}

		std::int32_t CountIn(RE::TESObjectREFR* a_ref, RE::FormID a_id)
		{
			std::int32_t n = 0;
			if (a_ref) {
				for (const auto& [obj, count] : a_ref->GetInventoryCounts([a_id](RE::TESBoundObject& a_o) { return a_id == 0 || a_o.GetFormID() == a_id; })) n += count;
			}
			return n;
		}

		// ------------------------------------------------------------------ commands

		json State(const json&, std::size_t)
		{
			return OnMain([]() {
				NeedGame();
				auto*       model = InventoryModel::GetSingleton();
				const auto  mode = CurrentMode();
				const auto& bag = model->Refresh(true);
				json        out{
					{ "protocol", kProtocol },
					{ "version", ELERIUM_VERSION_STRING },
					{ "open", InventoryMenu::IsOpen() },
					{ "page", PageName() },
					{ "mode", ModeName(mode) },
					{ "covered", InventoryMenu::IsOpen() && InventoryMenu::OtherMenuOnTop() },
					{ "vanilla_menus", InventoryMenu::VanillaMenus() },
					{ "container_id", 0 },
					{ "container_name", "" },
					{ "owned", false },
					{ "merchant_id", 0 },
					{ "merchant_gold", 0 },
					{ "gold", bag.gold },
					{ "carry", Num(bag.carry) },
					{ "carry_max", Num(bag.carryMax) }
				};
				if (HasOtherSide(mode)) {
					const auto& c = model->RefreshContainer(true);
					out["container_id"] = c.refId;
					out["container_name"] = c.name;
					out["owned"] = c.owned;
					if (c.barter) {
						const auto merchant = c.merchant.get();
						out["merchant_id"] = merchant ? merchant->GetFormID() : 0;
						out["merchant_gold"] = c.merchantGold;
					}
				}
				return out;
			});
		}

		// Waits on the calling thread for the window to come or go (a menu message is handled later).
		// On the main thread it cannot wait: the answer is how things are now.
		bool WaitOpen(bool a_open)
		{
			if (!OnMainThread()) {
				const auto end = std::chrono::steady_clock::now() + kMenuWait;
				while (InventoryMenu::IsOpen() != a_open && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(20ms);
			}
			return InventoryMenu::IsOpen();
		}

		json Open(const json& a_args, std::size_t)
		{
			const auto id = static_cast<RE::FormID>(Integer(a_args, "ref", 0, 0, kMaxU32));
			OnMain([id]() -> json {
				NeedGame();
				if (InventoryMenu::IsOpen()) {
					if (id) Fail("already_open", "the window is open; close it first");
					return {};
				}
				auto* ref = id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(id) : nullptr;
				if (id && !InventoryModel::IsLootable(ref)) Fail("not_lootable", std::format("{:08X} is no loaded, unlocked container or body", id));
				if (!InventoryMenu::CanOpenNow()) Fail("cannot_open", "another menu is open, or Elerium's inventory is switched off");
				if (ref) InventoryMenu::RequestOpenForContainer(ref->GetHandle());
				else InventoryMenu::RequestOpen();
				return {};
			});
			return json{ { "open", WaitOpen(true) } };
		}

		json Close(const json&, std::size_t)
		{
			OnMain([]() -> json {
				InventoryMenu::RequestClose();
				return {};
			});
			return json{ { "open", WaitOpen(false) } };
		}

		json VanillaMenus(const json& a_args, std::size_t)
		{
			const auto on = Flag(a_args, "on");
			return OnMain([on]() {
				if (on) InventoryMenu::SetVanillaMenus(*on);
				return json{ { "on", InventoryMenu::VanillaMenus() } };
			});
		}

		json Items(const json& a_args, std::size_t a_room)
		{
			std::string side = "bag";
			if (const auto it = a_args.find("side"); it != a_args.end() && !it->is_null()) {
				if (!it->is_string()) Fail("bad_args", "'side' must be \"bag\" or \"other\"");
				side = it->get<std::string>();
			}
			if (side != "bag" && side != "other") Fail("bad_args", "'side' must be \"bag\" or \"other\"");
			const auto offset = static_cast<std::size_t>(Integer(a_args, "offset", 0, 0, std::numeric_limits<std::int32_t>::max()));
			const auto limit = static_cast<std::size_t>(Integer(a_args, "limit", kPageLimit, 1, kPageLimit));
			return OnMain([side, offset, limit, a_room]() {
				NeedGame();
				const bool  bag = side == "bag";
				const auto  mode = CurrentMode();
				if (!bag && !HasOtherSide(mode)) Fail("wrong_mode", std::format("there is no other side in mode '{}'", ModeName(mode)));
				// the first page is fresh; the next ones go on with the same list unless something changed
				auto*                       model = InventoryModel::GetSingleton();
				const std::vector<InvItem>* items = nullptr;
				std::uint64_t               revision = 0;
				if (bag) {
					const auto& snap = model->Refresh(offset == 0);
					items = &snap.items;
					revision = snap.revision;
				} else {
					const auto& snap = model->RefreshContainer(offset == 0);
					items = &snap.items;
					revision = snap.revision;
				}
				json        list = json::array();
				std::size_t used = kReplyRoom;
				std::size_t at = offset;
				for (; at < items->size() && list.size() < limit; ++at) {
					auto line = ItemJson((*items)[at], bag, mode);
					used += Dump(line).size() + 1;
					if (used > a_room && !list.empty()) break;  // the rest on the next page
					list.push_back(std::move(line));
				}
				return json{
					{ "side", side },
					{ "total", items->size() },
					{ "offset", offset },
					{ "next_offset", at < items->size() ? json(at) : json(nullptr) },
					{ "revision", revision },
					{ "items", std::move(list) }
				};
			});
		}

		json Use(const json& a_args, std::size_t)
		{
			const auto which = ReadWhich(a_args);
			const bool left = Flag(a_args, "left").value_or(false);
			return OnMain([which, left]() {
				NeedGame();
				NeedUncovered();
				const auto  item = Find(which, true, CurrentMode());
				const auto* book = item.obj ? item.obj->As<RE::TESObjectBOOK>() : nullptr;
				const auto* alch = item.obj ? item.obj->As<RE::AlchemyItem>() : nullptr;
				// as InventoryModel::Use: these wait until the window has closed - with none open they would wait for the next one
				const bool closes = (book && !book->TeachesSpell()) || (alch && alch->IsPoison());
				if (closes && !InventoryMenu::IsOpen()) Fail("window_closed", "books and poisons are used from the open window");
				InventoryModel::GetSingleton()->Use(item, left);
				return json{ { "queued", true }, { "closes_window", closes } };
			});
		}

		json Favorite(const json& a_args, std::size_t)
		{
			const auto which = ReadWhich(a_args);
			const auto on = Flag(a_args, "on");
			return OnMain([which, on]() {
				NeedGame();
				NeedUncovered();
				const auto item = Find(which, true, CurrentMode());
				const bool want = on.value_or(!item.favorite);
				const bool change = want != item.favorite;
				if (change) InventoryModel::GetSingleton()->ToggleFavorite(item);
				return json{ { "favorite", want }, { "queued", change } };
			});
		}

		enum class Move
		{
			Take,
			Store,
			Buy,
			Sell,
			Drop
		};

		// Refuses with a reason a script can read. The model checks the gold again when the deal is made.
		void CheckDeal(const InvItem& a_item, std::int32_t a_count, bool a_buy)
		{
			auto* model = InventoryModel::GetSingleton();
			if (a_buy) {
				const auto gold = model->Refresh(true).gold;  // Find looked at the merchant's side only
				const auto total = InventoryModel::BuyTotal(a_item, a_count);
				if (gold < total) Fail("not_enough_gold", std::format("{} gold needed, the player has {}", total, gold));
			} else {
				if (!a_item.tradable) Fail("not_tradable", "this merchant does not buy it");
				const auto gold = model->RefreshContainer(true).merchantGold;
				const auto total = InventoryModel::SellTotal(a_item, a_count);
				if (gold < total) Fail("merchant_no_gold", std::format("{} gold needed, the merchant has {}", total, gold));
			}
			if (const char* why = model->BarterBlock(a_item, a_count, a_buy)) Fail("not_tradable", why);
		}

		json MoveItem(const json& a_args, Move a_move)
		{
			const auto which = ReadWhich(a_args);
			const bool fromBag = a_move == Move::Store || a_move == Move::Sell || a_move == Move::Drop;
			json       out = OnMain([which, a_move, fromBag]() {
				NeedGame();
				Mode mode = CurrentMode();
				switch (a_move) {
				case Move::Take:
					mode = NeedMode({ Mode::Container, Mode::Follower, Mode::Pickpocket, Mode::GiftGive, Mode::GiftTake });
					break;
				case Move::Store:
					mode = NeedMode({ Mode::Container, Mode::Follower, Mode::Pickpocket, Mode::GiftGive });
					break;
				case Move::Buy:
				case Move::Sell:
					mode = NeedMode({ Mode::Barter });
					break;
				case Move::Drop:
					NeedUncovered();
					break;
				}
				const auto item = Find(which, fromBag, mode);
				if (fromBag && item.quest) Fail("quest_item", "quest items stay with the player");
				const auto count = std::min(which.count, Available(item, fromBag, mode));
				if (count <= 0) Fail("not_available", "worn, or kept for an outfit or a quick slot");
				json reply{ { "form_id", item.formId }, { "sig", item.sig }, { "requested", count }, { "moved", nullptr } };
				if (a_move == Move::Buy || a_move == Move::Sell) {
					const bool buy = a_move == Move::Buy;
					CheckDeal(item, count, buy);
					reply["total"] = buy ? InventoryModel::BuyTotal(item, count) : InventoryModel::SellTotal(item, count);
				}
				reply["before"] = CountIn(RE::PlayerCharacter::GetSingleton(), item.formId);
				auto* model = InventoryModel::GetSingleton();
				switch (a_move) {
				case Move::Take:
				case Move::Buy:
					model->TakeFromContainer(item, count);
					break;
				case Move::Store:
				case Move::Sell:
					model->StoreInContainer(item, count);
					break;
				case Move::Drop:
					model->Drop(item, count);
					break;
				}
				return reply;
			});
			const auto before = out["before"].get<std::int32_t>();
			const auto id = out["form_id"].get<RE::FormID>();
			out.erase("before");
			if (OnMainThread()) return out;  // the move itself is still in the queue
			try {
				const auto now = OnMain([id]() { return json(CountIn(RE::PlayerCharacter::GetSingleton(), id)); }).get<std::int32_t>();
				out["moved"] = std::max(0, fromBag ? before - now : now - before);
			} catch (const Error&) {
				// it was asked for all the same: "moved" stays null
			}
			return out;
		}

		json TakeAll(const json&, std::size_t)
		{
			const json start = OnMain([]() {
				NeedGame();
				NeedMode({ Mode::Container, Mode::Follower, Mode::GiftGive, Mode::GiftTake });
				auto*      model = InventoryModel::GetSingleton();
				const auto before = CountIn(RE::PlayerCharacter::GetSingleton(), 0);
				model->RefreshContainer(true);
				model->TakeAllFromContainer();
				return json(before);
			});
			json out{ { "moved", nullptr } };
			if (OnMainThread()) return out;
			try {
				const auto now = OnMain([]() { return json(CountIn(RE::PlayerCharacter::GetSingleton(), 0)); }).get<std::int32_t>();
				out["moved"] = std::max(0, now - start.get<std::int32_t>());
			} catch (const Error&) {
			}
			return out;
		}

		// "#RRGGBB"
		std::optional<ImVec4> Color(const json& a_args, const char* a_name)
		{
			const auto it = a_args.find(a_name);
			if (it == a_args.end() || it->is_null()) return std::nullopt;
			const auto    text = it->is_string() ? it->get<std::string>() : std::string();
			std::uint32_t rgb = 0;
			const char*   end = text.data() + text.size();
			if (text.size() != 7 || text[0] != '#' || std::from_chars(text.data() + 1, end, rgb, 16).ptr != end) Fail("bad_args", std::format("'{}' must be \"#RRGGBB\"", a_name));
			return ImVec4(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, 1.0f);
		}

		// Words for the notification feed. Not through the main thread: the feed's queue has a lock of its
		// own, and a script that only talks need not wait for a slow frame.
		json Notify(const json& a_args, std::size_t)
		{
			constexpr std::size_t kMost = 400;  // characters
			const auto it = a_args.find("text");
			if (it == a_args.end() || !it->is_string()) Fail("bad_args", "'text' must be a string");
			std::string text;
			std::size_t chars = 0;
			bool        cut = false;
			for (const char c : it->get<std::string>()) {
				if (c == '\r') continue;
				if ((static_cast<unsigned char>(c) & 0xC0) != 0x80 && ++chars > kMost) {
					cut = true;
					break;
				}
				const bool control = static_cast<unsigned char>(c) < 0x20 && c != '\n';
				text.push_back(control ? ' ' : c);
			}
			text = FormUtils::Trim(text);
			if (text.empty()) Fail("bad_args", "'text' is empty");
			if (cut) text += "…";

			float seconds = std::clamp(3.5f + static_cast<float>(std::min(chars, kMost)) * 0.05f, 4.5f, 20.0f);  // time to read it
			if (const auto s = a_args.find("seconds"); s != a_args.end() && !s->is_null()) {
				if (!s->is_number()) Fail("bad_args", "'seconds' must be a number");
				const auto v = s->get<double>();
				if (!(v >= 0.5 && v <= 60.0)) Fail("bad_args", "'seconds' must be from 0.5 to 60");
				seconds = static_cast<float>(v);
			}
			const auto color = Color(a_args, "color");

			if (!Core::ConfigManager::GetSingleton()->IsHudEnabledFast()) Fail("hud_off", "Elerium's HUD is switched off");
			const auto pub = HUD::HudLayoutEngine::GetSingleton()->GetPublished();
			if (!pub || std::ranges::none_of(pub->preset.widgets, [](const HUD::HudWidgetConfig& w) { return w.enabled && w.kind == HUD::WidgetKind::NotificationFeed; })) {
				Fail("feed_off", "the notification feed is not on the screen in this HUD preset");
			}
			if (!Game::CombatTracker::GetSingleton()->PushMessage(std::move(text), seconds, color)) Fail("busy", "too many messages are waiting");
			return json{ { "ok", true }, { "seconds", Num(seconds) }, { "truncated", cut } };
		}

		// ------------------------------------------------------------------ the table

		using Handler = json (*)(const json& a_args, std::size_t a_room);

		struct Command
		{
			const char* name;
			const char* doc;
			const char* signature;
			Handler     run;
		};

#define ELERIUM_ITEM_ARGS R"("form_id":"int","sig":"int?","count":"int?")"
		constexpr Command kCommands[] = {
			{ "state", "What is open, whose container it is, and the gold on both sides.", "{}", &State },
			{ "open", "Open the inventory, or the loot window on a container or a body.", R"({"ref":"int?"})", &Open },
			{ "close", "Close the window.", "{}", &Close },
			{ "vanilla_menus", "Leave the game's own menus alone (as F11), or replace them again.", R"({"on":"bool?"})", &VanillaMenus },
			{ "items", "A page of the bag or of the other side.", R"({"side":"str?","offset":"int?","limit":"int?"})", &Items },
			{ "use", "Equip, take off, eat, drink or read an item of the bag.", R"({"form_id":"int","sig":"int?","left":"bool?"})", &Use },
			{ "drop", "Drop from the bag to the ground.", "{" ELERIUM_ITEM_ARGS "}", [](const json& a, std::size_t) { return MoveItem(a, Move::Drop); } },
			{ "notify", "Show words in the notification feed.", R"({"text":"str","seconds":"float?","color":"str?"})", &Notify },
			{ "favorite", "Mark or unmark a favourite.", R"({"form_id":"int","sig":"int?","on":"bool?"})", &Favorite },
			{ "take", "Take out of the open container (never a purchase).", "{" ELERIUM_ITEM_ARGS "}", [](const json& a, std::size_t) { return MoveItem(a, Move::Take); } },
			{ "take_all", "Take everything out of the open container.", "{}", &TakeAll },
			{ "store", "Put into the open container (never a sale).", "{" ELERIUM_ITEM_ARGS "}", [](const json& a, std::size_t) { return MoveItem(a, Move::Store); } },
			{ "buy", "Buy from the merchant, at once.", "{" ELERIUM_ITEM_ARGS "}", [](const json& a, std::size_t) { return MoveItem(a, Move::Buy); } },
			{ "sell", "Sell to the merchant, at once.", "{" ELERIUM_ITEM_ARGS "}", [](const json& a, std::size_t) { return MoveItem(a, Move::Sell); } },
		};
#undef ELERIUM_ITEM_ARGS

		bool Reply(const json& a_json, bool a_ok, char* a_out, std::uint32_t a_cap)
		{
			auto text = Dump(a_json);
			if (text.size() + 1 > a_cap) {
				text = R"({"code":"failed","error":"failed: the answer does not fit"})";
				a_ok = false;
				if (text.size() + 1 > a_cap) text.clear();
			}
			std::memcpy(a_out, text.c_str(), text.size() + 1);
			return a_ok;
		}

		// The C callback of every command; a_user is its row. No exception leaves it.
		bool Run(const char* a_args, char* a_out, std::uint32_t a_cap, void* a_user)
		{
			if (!a_out || a_cap == 0 || !a_user) return false;
			a_out[0] = '\0';
			const auto& cmd = *static_cast<const Command*>(a_user);
			try {
				Error error;
				try {
					const auto args = json::parse(a_args && *a_args ? a_args : "{}", nullptr, false);
					if (!args.is_object()) Fail("bad_args", "the arguments must be a JSON object");
					return Reply(cmd.run(args, a_cap), true, a_out, a_cap);
				} catch (Error& e) {
					error = std::move(e);
				} catch (const std::exception& e) {
					logger::error("[SPF] {}: {}", cmd.name, e.what());
					error = { "failed", e.what() };
				}
				return Reply(json{ { "code", error.code }, { "error", error.code + ": " + error.text } }, false, a_out, a_cap);
			} catch (...) {
				return false;
			}
		}
	}

	void Request()
	{
		// to everyone: its name is of no matter, and nobody answers when SPF is not there
		if (const auto* messaging = SKSE::GetMessagingInterface()) messaging->Dispatch(SPF_MSG_REQUEST_API, nullptr, 0, nullptr);
	}

	bool OnMessage(const SKSE::MessagingInterface::Message& a_msg)
	{
		if (a_msg.type != SPF_MSG_REQUEST_API) return false;
		// another plugin's own request comes without a table
		if (!a_msg.data || a_msg.dataLen < sizeof(SPF_PluginApiV1)) return true;
		const auto* api = static_cast<const SPF_PluginApiV1*>(a_msg.data);
		if (api->api_version < SPF_PLUGIN_API_VERSION || !api->register_plugin || !api->register_command) return true;
		static bool s_done = false;
		if (std::exchange(s_done, true)) return true;
		std::size_t count = 0;
		if (api->register_plugin(kPluginId, ELERIUM_VERSION_STRING)) {
			for (const auto& c : kCommands) {
				if (api->register_command(kPluginId, c.name, c.doc, c.signature, &Run, const_cast<Command*>(&c))) ++count;
			}
		}
		logger::info("[SPF] The Elder Python Scrolls found: {} of {} commands registered.", count, std::size(kCommands));
		return true;
	}
}

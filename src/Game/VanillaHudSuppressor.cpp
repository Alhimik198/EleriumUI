#include "Game/VanillaHudSuppressor.h"
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "Game/CombatTracker.h"
#include "HUD/HudLayoutEngine.h"
#include "Utils/SafeStage.h"

namespace Elerium::Game
{
	namespace
	{
		bool ResolveClipPath(RE::GFxValue& a_root, std::string_view a_dotPath, RE::GFxValue& a_out)
		{
			RE::GFxValue cur = a_root;
			std::size_t  start = 0;
			while (start <= a_dotPath.size()) {
				const auto dot = a_dotPath.find('.', start);
				const auto segView = (dot == std::string_view::npos)
					                     ? a_dotPath.substr(start)
					                     : a_dotPath.substr(start, dot - start);
				if (segView.empty() || !cur.IsObject() || segView.size() >= 127) return false;
				char segBuf[128];
				std::memcpy(segBuf, segView.data(), segView.size());
				segBuf[segView.size()] = '\0';

				RE::GFxValue next;
				if (!cur.GetMember(segBuf, &next) || next.IsUndefined() || next.IsNull()) {
					return false;
				}
				cur = next;
				if (dot == std::string_view::npos) break;
				start = dot + 1;
			}
			a_out = cur;
			return true;
		}

		// Instance names as hudmenu.swf (Skyrim - Interface.bsa, SE) places them under HUDMovieBaseInstance,
		// read from the file itself. The older guesses stay as fallbacks for edited HUD movies.
		struct ClipSet
		{
			bool HUD::VanillaHudFlags::*flag;
			std::array<const char*, 4>    paths;
		};
		constexpr ClipSet kClips[] = {
			{ &HUD::VanillaHudFlags::hideHealth, { "Health" } },
			{ &HUD::VanillaHudFlags::hideMagicka, { "Magica", "Magicka" } },  // "Magica": the movie's own spelling
			{ &HUD::VanillaHudFlags::hideStamina, { "Stamina" } },
			{ &HUD::VanillaHudFlags::hideCompass, { "CompassShoutMeterHolder.Compass" } },
			{ &HUD::VanillaHudFlags::hideShout, { "CompassShoutMeterHolder.ShoutMeterInstance", "CompassShoutMeterHolder.ShoutWarningInstance", "ShoutMeterInstance" } },
			{ &HUD::VanillaHudFlags::hideStealth, { "StealthMeterInstance" } },
			{ &HUD::VanillaHudFlags::hideCrosshair, { "Crosshair", "CrosshairInstance", "CrosshairAlert" } },
			{ &HUD::VanillaHudFlags::hideEnemyHealth, { "EnemyHealth_mc", "EnemyHealth" } },
			{ &HUD::VanillaHudFlags::hideChargeMeters, { "BottomLeftLockInstance.LeftHandChargeMeterInstance", "BottomRightLockInstance.RightHandChargeMeterInstance", "LeftChargeMeter", "RightChargeMeter" } },
			{ &HUD::VanillaHudFlags::hideActivatePrompt, { "ActivateButton_tf", "RolloverNameInstance", "RolloverInfoInstance" } },
			{ &HUD::VanillaHudFlags::hideSubtitles, { "SubtitleTextHolder" } },
			{ &HUD::VanillaHudFlags::hideNotifications, { "MessagesBlock" } },
			{ &HUD::VanillaHudFlags::hideQuestUpdates, { "QuestUpdateBaseInstance.*" } },  // all but the level meter: SkyHUD and Norden UI have clips of their own names there, and letters come and go
			{ &HUD::VanillaHudFlags::hideLevelMeter, { "QuestUpdateBaseInstance.LevelMeterBaseInstance" } },
			{ &HUD::VanillaHudFlags::hideLocationName, { "LocationLockBase" } },
			{ &HUD::VanillaHudFlags::hideArrowCount, { "ArrowInfoInstance" } },
			{ &HUD::VanillaHudFlags::hideQuestMarker, { "FloatingQuestMarkerInstance" } },
			{ &HUD::VanillaHudFlags::hideTutorials, { "TutorialLockInstance" } },
		};
		static_assert(std::size(kClips) <= 18);

		// menus that are the game's own (or ours) and never offered as "another mod's HUD"
		bool IsKnownMenu(std::string_view a_name)
		{
			static const std::unordered_set<std::string_view> kKnown = {
				"HUD Menu", "Cursor Menu", "Fader Menu", "Loading Menu", "Main Menu", "Console", "Console Native UI Menu",
				"Dialogue Menu", "InventoryMenu", "ContainerMenu", "BarterMenu", "MagicMenu", "MapMenu", "Journal Menu",
				"TweenMenu", "StatsMenu", "FavoritesMenu", "Crafting Menu", "Lockpicking Menu", "Sleep/Wait Menu",
				"MessageBoxMenu", "Book Menu", "GiftMenu", "Training Menu", "LevelUp Menu", "RaceSex Menu", "Tutorial Menu",
				"Kinect Menu", "Mist Menu", "Credits Menu", "Creation Club Menu", "Mod Manager Menu",
				"StreamingInstallMenu", "SafeZoneMenu", "TitleSequence Menu", "Top Menu", "Overlay Menu", "Overlay Interaction Menu",
				"CustomMenu", "EleriumInventoryMenu" };
			return kKnown.contains(a_name);
		}

		// a menu's root clip is not hidden (by us, see ApplyExternal)
		bool RootShown(RE::GFxMovieView* a_movie)
		{
			RE::GFxValue root, v;
			if (!a_movie || !a_movie->GetVariable(&root, "_root") || !root.IsDisplayObject()) return true;
			if (root.GetMember("_visible", &v) && v.IsBool() && !v.GetBool()) return false;
			return !(root.GetMember("_alpha", &v) && v.IsNumber()) || v.GetNumber() > 1.0;
		}

		std::string BaseName(std::string_view a_url)
		{
			const auto p = a_url.find_last_of("/\\");
			return std::string(p == std::string_view::npos ? a_url : a_url.substr(p + 1));
		}

		std::string LowerCopy(std::string_view a_s)
		{
			std::string r(a_s);
			for (auto& c : r) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			return r;
		}

		std::string UrlDecode(std::string_view a_s)
		{
			std::string r;
			r.reserve(a_s.size());
			for (std::size_t i = 0; i < a_s.size(); ++i) {
				if (a_s[i] == '%' && i + 2 < a_s.size() && std::isxdigit(static_cast<unsigned char>(a_s[i + 1])) && std::isxdigit(static_cast<unsigned char>(a_s[i + 2]))) {
					r.push_back(static_cast<char>(std::stoi(std::string(a_s.substr(i + 1, 2)), nullptr, 16)));
					i += 2;
				} else {
					r.push_back(a_s[i]);
				}
			}
			return r;
		}

		// the .swf a clip was loaded from, if it is not the HUD movie itself: the clip, its "widget"
		// child (SkyUI's holder), or one level of its display children
		std::string OwnSwf(RE::GFxValue& a_clip, const std::string& a_hostLower)
		{
			auto urlOf = [&](RE::GFxValue& a_o) -> std::string {
				RE::GFxValue url;
				if (!a_o.GetMember("_url", &url) || !url.IsString() || !url.GetString()) return {};
				const std::string base = BaseName(UrlDecode(url.GetString()));
				const std::string low = LowerCopy(base);
				if (base.empty() || low == "hudmenu.swf" || low == a_hostLower) return {};
				return base;
			};
			RE::GFxValue inner;
			if (a_clip.GetMember("widget", &inner) && inner.IsDisplayObject()) {
				if (auto u = urlOf(inner); !u.empty()) return u;
			}
			if (auto u = urlOf(a_clip); !u.empty()) return u;
			std::string found;
			a_clip.VisitMembers([&](const char*, const RE::GFxValue& a_v) {
				if (!found.empty() || !a_v.IsDisplayObject()) return;
				RE::GFxValue v = a_v;
				found = urlOf(v);
			});
			return found;
		}

		// SkyUI widgets: _root.WidgetContainer.<n> in the HUD movie. Each gets a key of its own:
		// "skyui:<swf>" when its .swf is known and only one widget has it, "skyui:<swf>#<n>" for one of
		// several of the same .swf, "skyui:#<n>" when the movie does not tell its .swf (an edited HUD
		// may report its own url for every child) - one key for several clips moved them all to one place.
		template <class F>
		void ForEachSkyUIWidget(RE::GFxMovieView* a_hud, F&& a_fn)
		{
			if (!a_hud) return;
			RE::GFxValue container;
			if (!a_hud->GetVariable(&container, "_root.WidgetContainer") || !container.IsDisplayObject()) return;
			std::string  hostLower;
			RE::GFxValue hostUrl;
			if (a_hud->GetVariable(&hostUrl, "_root._url") && hostUrl.IsString() && hostUrl.GetString()) hostLower = LowerCopy(BaseName(UrlDecode(hostUrl.GetString())));
			struct Kid
			{
				std::string  name, swf;
				RE::GFxValue clip;
			};
			std::vector<Kid> kids;
			container.VisitMembers([&](const char* a_name, const RE::GFxValue& a_v) {
				if (a_v.IsDisplayObject()) kids.push_back({ a_name ? a_name : "", {}, a_v });
			});
			std::unordered_map<std::string, int> count;
			for (auto& k : kids) {
				k.swf = OwnSwf(k.clip, hostLower);
				if (!k.swf.empty()) ++count[LowerCopy(k.swf)];
			}
			std::ranges::sort(kids, [](const Kid& a, const Kid& b) {
				return a.name.size() != b.name.size() ? a.name.size() < b.name.size() : a.name < b.name;
			});
			for (auto& k : kids) {
				std::string id;
				if (k.swf.empty()) id = "#" + k.name;
				else if (count[LowerCopy(k.swf)] > 1) id = k.swf + "#" + k.name;
				else id = k.swf;
				a_fn(id, k.clip);
			}
		}
	}

	VanillaHudSuppressor* VanillaHudSuppressor::GetSingleton()
	{
		// never destroyed: the GFxValues it holds point into the HUD movie, which Scaleform has already
		// freed when the plugin's statics go at exit (releasing them then crashed on quitting)
		static auto* instance = new VanillaHudSuppressor();
		return instance;
	}

	namespace
	{
		// a message of the game into the feed, when that stands in the vanilla block's place
		void ToFeed(const char* a_text)
		{
			if (!Core::ConfigManager::GetSingleton()->IsHudEnabledFast()) return;
			const auto pub = HUD::HudLayoutEngine::GetSingleton()->GetPublished();
			if (!pub || !pub->preset.vanillaHud.hideNotifications) return;
			if (std::ranges::none_of(pub->preset.widgets, [](const HUD::HudWidgetConfig& w) { return w.enabled && w.kind == HUD::WidgetKind::NotificationFeed; })) return;
			try {
				auto*       gs = RE::GameSettingCollection::GetSingleton();
				const auto* added = gs ? gs->GetSetting("sAddItemtoInventory") : nullptr;
				CombatTracker::GetSingleton()->PushGameMessage(a_text, added && added->GetString() ? added->GetString() : "");
			} catch (const std::exception& e) {
				logger::warn("[VanillaHud] a message was not taken: {}", e.what());
			}
		}

		// The game has a fixed number of HUDData for one frame (its crosshair, subtitles... use them too). When they
		// run out, ShowHUDMessage sends a message without its words, and they are lost, on the vanilla HUD as well.
		struct MakeMessageHook
		{
			static RE::HUDData* thunk(std::uint32_t a_type, const char* a_text)
			{
				auto* data = orig(a_type, a_text);
				if (!data && a_type == 1 && a_text && *a_text) ToFeed(a_text);
				return data;
			}
			static inline REL::Relocation<decltype(thunk)> orig;

			static void Install()
			{
				// in ShowHUDMessage: mov ecx, 1 / call <make> / mov r9, rax
				const auto from = REL::Relocation<std::uintptr_t>{ RELOCATION_ID(52050, 52933) }.address();
				const auto make = REL::Relocation<std::uintptr_t>{ RELOCATION_ID(51905, 52843) }.address();
				for (std::uintptr_t p = from; p < from + 0x400; ++p) {
					const auto* c = reinterpret_cast<const std::uint8_t*>(p);
					if (c[0] != 0xB9 || c[1] != 1 || c[2] || c[3] || c[4] || c[5] != 0xE8 || c[10] != 0x4C || c[11] != 0x8B || c[12] != 0xC8) continue;
					std::int32_t rel = 0;
					std::memcpy(&rel, c + 6, sizeof(rel));
					if (p + 10 + rel != make) continue;
					orig = SKSE::GetTrampoline().write_call<5>(p + 5, thunk);
					return;
				}
				logger::warn("[VanillaHud] ShowHUDMessage is not as expected: several messages in one frame may be lost, as in the game.");
			}
		};

		struct HudMessageHook
		{
			static RE::UI_MESSAGE_RESULTS thunk(RE::HUDMenu* a_this, RE::UIMessage& a_message)
			{
				if (a_message.type == RE::UI_MESSAGE_TYPE::kUpdate && a_message.data) Look(a_message.data);
				return orig(a_this, a_message);  // always: the movie goes on as before, only out of sight
			}
			static void Look(RE::IUIMessageData* a_data)
			{
				// only the game's own HUDData: other data may come with an update too
				static const std::uintptr_t s_vtbl = REL::Relocation<std::uintptr_t>{ RE::HUDData::VTABLE[0] }.address();
				if (*reinterpret_cast<const std::uintptr_t*>(a_data) != s_vtbl) return;
				const auto* data = static_cast<const RE::HUDData*>(a_data);
				if (data->type != RE::HUD_MESSAGE_TYPE::kNotification || !data->text.c_str() || !*data->text.c_str()) return;
				ToFeed(data->text.c_str());
			}
			static inline REL::Relocation<decltype(thunk)> orig;
		};
	}

	void VanillaHudSuppressor::InstallMessageHook()
	{
		if (REL::Module::IsVR()) return;
		static bool s_done = false;
		if (std::exchange(s_done, true)) return;
		REL::Relocation<std::uintptr_t> vt{ RE::HUDMenu::VTABLE[0] };
		HudMessageHook::orig = vt.write_vfunc(0x4, HudMessageHook::thunk);
		MakeMessageHook::Install();
		logger::info("[VanillaHud] the HUD's messages are listened to.");
	}

	void VanillaHudSuppressor::InstallMenuSink()
	{
		class Sink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (a_e && !a_e->opening && a_e->menuName == RE::HUDMenu::MENU_NAME) {
					// the movie is still alive here: let go of its clips now, not after it is gone. The game itself
					// takes the menu apart at this moment, so its movie is not being advanced
					auto*            self = VanillaHudSuppressor::GetSingleton();
					std::scoped_lock lk(self->workLock_);
					self->ResetCache();
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		static Sink s_sink;
		if (auto* ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(&s_sink);
	}

	// The HUD movie may outlive a load. Forgetting what was hidden while its clips still are would take the
	// hidden state for their own the next time, and they could never be shown again (moved elements would
	// move twice as far). So all of it is given back first; the next frame hides it anew.
	void VanillaHudSuppressor::PutBack()
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui || !hasApplied_) return;
		const auto hud = ui->GetMenu<RE::HUDMenu>();
		auto*      movie = hud && hud->uiMovie && hud->uiMovie.get() == lastMovie_ ? hud->uiMovie.get() : nullptr;
		if (movie) {
			for (std::size_t i = 0; i < std::size(kClips); ++i) {
				if (slotHidden_[i]) ShowSlot(cachedSlots_[i]);
			}
			std::vector<std::string> menus;  // those stay hidden, see ResetCache
			for (const auto& k : externalHidden_) {
				if (k.starts_with("menu:")) menus.push_back(k);
			}
			ApplyExternal(movie, menus, false);
		}
		if (!bases_.empty()) ApplyTransforms(movie, {});
	}

	void VanillaHudSuppressor::FindClips(RE::GFxValue& a_root, std::span<const char* const> a_paths, CachedSlot& a_slot)
	{
		CachedSlot found;
		const auto add = [&](std::string a_name, const RE::GFxValue& a_clip) {
			if (found.count >= CachedSlot::kMost || !a_clip.IsDisplayObject()) return;
			const auto k = found.count++;
			for (std::uint8_t o = 0; o < a_slot.count; ++o) {
				if (a_slot.names[o] != a_name) continue;
				found.origVisible[k] = a_slot.origVisible[o];
				found.origAlpha[k] = a_slot.origAlpha[o];
				found.haveOrig[k] = a_slot.haveOrig[o];
			}
			found.clips[k] = a_clip;
			found.names[k] = std::move(a_name);
		};
		for (const char* p : a_paths) {
			if (!p) continue;
			const std::string_view path = p;
			RE::GFxValue           clip;
			if (!path.ends_with(".*")) {
				if (ResolveClipPath(a_root, path, clip)) add(std::string(path), clip);
				continue;
			}
			// every clip inside, but for the level meter (it has a switch of its own)
			const auto inside = path.substr(0, path.size() - 2);
			if (!ResolveClipPath(a_root, inside, clip) || !clip.IsDisplayObject()) continue;
			RE::GFxValue own;
			const std::string at = clip.GetMember("_target", &own) && own.IsString() && own.GetString() ? std::string(own.GetString()) + "/" : std::string{};
			clip.VisitMembers([&](const char* a_name, const RE::GFxValue& a_v) {
				if (!a_name || !a_v.IsDisplayObject() || std::string_view(a_name).starts_with("LevelMeter")) return;
				RE::GFxValue v = a_v, target;  // a variable may point at a clip elsewhere: only the ones that lie inside
				if (!at.empty() && v.GetMember("_target", &target) && target.IsString() && target.GetString() && !std::string_view(target.GetString()).starts_with(at)) return;
				if (std::string_view(target.IsString() && target.GetString() ? target.GetString() : "").contains("LevelMeter")) return;
				add(std::string(inside) + "." + a_name, a_v);
			});
		}
		found.resolved = true;
		a_slot = std::move(found);
	}

	void VanillaHudSuppressor::ShowSlot(CachedSlot& a_slot)
	{
		for (std::uint8_t k = 0; k < a_slot.count; ++k) {
			auto& clip = a_slot.clips[k];
			if (!clip.IsDisplayObject()) continue;
			// as it was (another mod may keep it hidden: Better Third Person Selection's prompt)
			clip.SetMember("_visible", RE::GFxValue(a_slot.haveOrig[k] ? a_slot.origVisible[k] : true));
			clip.SetMember("_alpha", RE::GFxValue(a_slot.haveOrig[k] ? a_slot.origAlpha[k] : 100.0));
			a_slot.haveOrig[k] = false;
		}
	}

	void VanillaHudSuppressor::ResetCache()
	{
		Utils::SafeStage("VanillaHud.PutBack", 0, [&]() { PutBack(); });
		lastMovie_ = nullptr;
		lastApplied_ = {};
		hasApplied_ = false;
		reassertTick_ = 0;
		slotHidden_ = {};
		// SkyUI widgets go with the HUD movie; other mods' menus live on with their roots still hidden, so
		// they stay on the list - else one no longer wanted hidden after this would never be shown again
		std::erase_if(externalHidden_, [](const std::string& a_k) { return !a_k.starts_with("menu:"); });
		hiddenMovies_.clear();
		bases_.clear();  // other mods' widgets are made anew with the HUD: their places are read again
		{
			std::scoped_lock lk(scanLock_);
			bounds_.clear();
		}
		for (auto& slot : cachedSlots_) {
			for (auto& c : slot.clips) c.SetUndefined();
			slot.count = 0;
			slot.resolved = false;
			slot.haveOrig = {};
		}
	}

	std::vector<VanillaHudSuppressor::ExternalElement> VanillaHudSuppressor::LastScan() const
	{
		std::scoped_lock lk(scanLock_);
		return scan_;
	}

	std::vector<VanillaHudSuppressor::ExternalElement> VanillaHudSuppressor::ListExternal(const HUD::VanillaHudFlags& a_flags) const
	{
		auto out = LastScan();
		auto add = [&](const std::string& a_key) {
			if (std::ranges::find(out, a_key, &ExternalElement::key) == out.end()) out.push_back({ a_key, a_key, false, IsWorking(a_key) });
		};
		for (const auto& k : a_flags.hiddenExternal) add(k);
		for (const auto& t : a_flags.movedExternal) add(t.key);
		return out;
	}

	bool VanillaHudSuppressor::IsWorking(std::string_view a_key)
	{
		if (!a_key.starts_with("menu:")) return false;
		// menus and prompts whose flags look like a widget's: OStim's scene menus, the choice of Better Third
		// Person Selection, SkyParkour's prompt, a spinner of the loading, QuickLoot's list
		static constexpr std::string_view kNames[] = { "ostim", "btps", "skyparkour", "loadwaitspinner", "lootmenu" };
		const std::string low = LowerCopy(a_key.substr(5));
		return std::ranges::any_of(kNames, [&](std::string_view n) { return low.find(n) != std::string::npos; });
	}

	void VanillaHudSuppressor::HideAllExternal(HUD::VanillaHudFlags& a_flags, bool a_hide) const
	{
		std::vector<std::string> keys;
		if (a_hide) {
			for (const auto& e : ListExternal(a_flags)) {
				if (!e.working || std::ranges::find(a_flags.hiddenExternal, e.key) != a_flags.hiddenExternal.end()) keys.push_back(e.key);
			}
		}
		a_flags.hiddenExternal = std::move(keys);
	}

	void VanillaHudSuppressor::Scan(RE::GFxMovieView* a_hud)
	{
		std::vector<ExternalElement> out;
		ForEachSkyUIWidget(a_hud, [&](const std::string& a_swf, RE::GFxValue& a_clip) {
			RE::GFxValue vis;
			const bool   v = !a_clip.GetMember("_visible", &vis) || !vis.IsBool() || vis.GetBool();
			out.push_back({ "skyui:" + a_swf, a_swf.starts_with('#') ? "SkyUI widget " + a_swf : "SkyUI widget: " + a_swf, v });
		});
		if (auto* ui = RE::UI::GetSingleton()) {
			for (auto& [name, entry] : ui->menuMap) {
				const std::string_view n = name.c_str() ? std::string_view(name.c_str()) : std::string_view{};
				if (n.empty() || IsKnownMenu(n) || !entry.menu || !entry.menu->uiMovie) continue;
				const std::string key = "menu:" + std::string(n);
				using F = RE::UI_MENU_FLAGS;
				const bool working = entry.menu->menuFlags.any(F::kPausesGame, F::kUsesCursor, F::kModal, F::kUsesMenuContext) || IsWorking(key);
				out.push_back({ key, "Menu: " + std::string(n), entry.menu->uiMovie->GetVisible() && RootShown(entry.menu->uiMovie.get()), working });
			}
		}
		std::ranges::sort(out, {}, &ExternalElement::key);
		const auto twice = std::ranges::unique(out, {}, &ExternalElement::key);  // the movie may list a widget twice
		out.erase(twice.begin(), twice.end());
		logger::info("[VanillaHud] scan: {} element(s) of other mods on the HUD.", out.size());
		std::scoped_lock lk(scanLock_);
		scan_ = std::move(out);
	}

	void VanillaHudSuppressor::ApplyExternal(RE::GFxMovieView* a_hud, const std::vector<std::string>& a_hidden, bool a_force)
	{
		auto wants = [&](const std::string& a_key) { return std::ranges::find(a_hidden, a_key) != a_hidden.end(); };
		// show again what is no longer on the list
		std::vector<std::string> release;
		for (const auto& k : externalHidden_) {
			if (!wants(k)) release.push_back(k);
		}
		if (!a_force && release.empty() && a_hidden == externalHidden_) return;

		// what an element looked like before it was first hidden here: a widget that had hidden itself
		// stays hidden when it is let go, instead of being forced on
		auto remember = [&](const std::string& a_key, bool a_visible) {
			if (std::ranges::find(externalHidden_, a_key) == externalHidden_.end()) externalWasVisible_.try_emplace(a_key, a_visible);
		};
		auto restoreTo = [&](const std::string& a_key) {
			const auto it = externalWasVisible_.find(a_key);
			return it == externalWasVisible_.end() || it->second;
		};
		auto setMenu = [&](std::string_view a_name, bool a_hide, const std::string& a_key) {
			auto* ui = RE::UI::GetSingleton();
			if (!ui) return;
			for (auto& [name, entry] : ui->menuMap) {
				if (!name.c_str() || a_name != name.c_str() || !entry.menu || !entry.menu->uiMovie) continue;
				// The movie's root is hidden, not the movie: a mod may show its movie again on every frame
				// (STB Widgets, STB Active Effects do, from the player's update), which undid it before
				// the next frame was drawn. The root is nobody else's, so it stays as we set it.
				auto* movie = entry.menu->uiMovie.get();
				if (a_hide) hiddenMovies_[a_key] = movie;
				RE::GFxValue root;
				if (!movie->GetVariable(&root, "_root") || !root.IsDisplayObject()) continue;
				if (a_hide) {
					RE::GFxValue vis, alpha;
					remember(a_key, !root.GetMember("_visible", &vis) || !vis.IsBool() || vis.GetBool());
					externalWasAlpha_.try_emplace(a_key, root.GetMember("_alpha", &alpha) && alpha.IsNumber() ? alpha.GetNumber() : 100.0);
					root.SetMember("_visible", RE::GFxValue(false));
					root.SetMember("_alpha", RE::GFxValue(0.0));
				} else {
					const auto it = externalWasAlpha_.find(a_key);
					root.SetMember("_visible", RE::GFxValue(restoreTo(a_key)));
					root.SetMember("_alpha", RE::GFxValue(it != externalWasAlpha_.end() ? it->second : 100.0));
				}
			}
		};
		for (const auto& k : release) {
			if (k.starts_with("menu:")) setMenu(std::string_view(k).substr(5), false, k);
		}
		ForEachSkyUIWidget(a_hud, [&](const std::string& a_swf, RE::GFxValue& a_clip) {
			const std::string key = "skyui:" + a_swf;
			if (wants(key)) {
				RE::GFxValue vis;
				if (std::ranges::find(externalHidden_, key) == externalHidden_.end() && !externalWasAlpha_.contains(key)) {
					RE::GFxValue a;
					externalWasAlpha_[key] = a_clip.GetMember("_alpha", &a) && a.IsNumber() ? a.GetNumber() : 100.0;
				}
				remember(key, !a_clip.GetMember("_visible", &vis) || !vis.IsBool() || vis.GetBool());
				// SkyUI widgets sit in the HUD's own element list: a change of HUD mode (weapon drawn,
				// sneaking) sets _visible again, so the alpha keeps them out of sight in between
				a_clip.SetMember("_visible", RE::GFxValue(false));
				a_clip.SetMember("_alpha", RE::GFxValue(0.0));
			} else if (std::ranges::find(release, key) != release.end()) {
				a_clip.SetMember("_visible", RE::GFxValue(restoreTo(key)));
				const auto it = externalWasAlpha_.find(key);
				a_clip.SetMember("_alpha", RE::GFxValue(it != externalWasAlpha_.end() ? it->second : 100.0));
			}
		});
		for (const auto& k : a_hidden) {
			if (k.starts_with("menu:")) setMenu(std::string_view(k).substr(5), true, k);
		}
		for (const auto& k : release) {
			externalWasVisible_.erase(k);
			externalWasAlpha_.erase(k);
			hiddenMovies_.erase(k);
		}
		externalHidden_ = a_hidden;
	}

	// a hidden menu that was closed and opened again has a new movie, shown: it is hidden at once
	bool VanillaHudSuppressor::HiddenMovieReplaced() const
	{
		if (hiddenMovies_.empty()) return false;
		auto* ui = RE::UI::GetSingleton();
		if (!ui) return false;
		for (const auto& k : externalHidden_) {
			if (!k.starts_with("menu:")) continue;
			const auto menu = ui->GetMenu(std::string_view(k).substr(5));
			if (!menu || !menu->uiMovie) continue;
			const auto it = hiddenMovies_.find(k);
			if (it == hiddenMovies_.end() || it->second != menu->uiMovie.get()) return true;
		}
		return false;
	}

	std::unordered_map<std::string, ImVec4> VanillaHudSuppressor::ExternalBounds() const
	{
		std::scoped_lock lk(scanLock_);
		return bounds_;
	}

	// Other mods' elements, moved and scaled from Studio: the clip of a SkyUI widget, or the root of a
	// mod's own HUD menu, gets its position and scale set over the mod's own (kept, to put it back).
	// Re-set every call: a mod may place its widget again (on a load, from its MCM).
	void VanillaHudSuppressor::ApplyTransforms(RE::GFxMovieView* a_hud, const std::vector<HUD::ExternalTransform>& a_moved)
	{
		auto find = [&](const std::string& a_key) -> const HUD::ExternalTransform* {
			for (const auto& t : a_moved) {
				if (t.key == a_key) return &t;
			}
			return nullptr;
		};
		auto num = [](RE::GFxValue& a_o, const char* a_m, double a_def) {
			RE::GFxValue v;
			return a_o.GetMember(a_m, &v) && v.IsNumber() ? v.GetNumber() : a_def;
		};
		std::unordered_map<std::string, ImVec4> bounds;
		// one display object: base kept, transform set, its bounds on the screen measured
		auto handle = [&](const std::string& a_key, RE::GFxValue& a_obj, RE::GFxValue* a_boundsSpace, const RE::GRectF& a_frame, double a_parentSx, double a_parentSy,
		                  bool a_shown) {
			const float fw = std::max(1.0f, a_frame.right - a_frame.left), fh = std::max(1.0f, a_frame.bottom - a_frame.top);
			const double psx = a_parentSx > 0.001 ? a_parentSx : 1.0, psy = a_parentSy > 0.001 ? a_parentSy : 1.0;
			const auto* t = find(a_key);
			auto        b = bases_.find(a_key);
			if (t) {
				if (b == bases_.end()) b = bases_.emplace(a_key, Base{ num(a_obj, "_x", 0), num(a_obj, "_y", 0), num(a_obj, "_xscale", 100), num(a_obj, "_yscale", 100) }).first;
				// the offset is a share of the screen; the clip's _x / _y are in its parent's space
				a_obj.SetMember("_x", RE::GFxValue(b->second.x + t->x * fw / psx));
				a_obj.SetMember("_y", RE::GFxValue(b->second.y + t->y * fh / psy));
				a_obj.SetMember("_xscale", RE::GFxValue(b->second.xs * t->scale));
				a_obj.SetMember("_yscale", RE::GFxValue(b->second.ys * t->scale));
			} else if (b != bases_.end()) {
				// no longer moved: back where the mod had it
				a_obj.SetMember("_x", RE::GFxValue(b->second.x));
				a_obj.SetMember("_y", RE::GFxValue(b->second.y));
				a_obj.SetMember("_xscale", RE::GFxValue(b->second.xs));
				a_obj.SetMember("_yscale", RE::GFxValue(b->second.ys));
				bases_.erase(b);
			}
			// where it is now, for Studio's frame around it - only what is on the screen now
			if (!a_shown || !measuring_.load(std::memory_order_acquire)) return;
			RE::GFxValue r;
			if (a_boundsSpace) {
				RE::GFxValue arg = *a_boundsSpace;
				if (a_obj.Invoke("getBounds", &r, &arg, 1) && r.IsObject()) {
					const float x0 = static_cast<float>(num(r, "xMin", 0)), x1 = static_cast<float>(num(r, "xMax", 0));
					const float y0 = static_cast<float>(num(r, "yMin", 0)), y1 = static_cast<float>(num(r, "yMax", 0));
					if (x1 > x0 && y1 > y0 && x1 - x0 < 1e6f) {
						bounds[a_key] = ImVec4((x0 - a_frame.left) / fw, (y0 - a_frame.top) / fh, (x1 - a_frame.left) / fw, (y1 - a_frame.top) / fh);
					}
				}
			} else {
				// a menu's root: its content's own bounds, carried by the root's transform
				if (a_obj.Invoke("getBounds", &r, &a_obj, 1) && r.IsObject()) {
					const double sx = num(a_obj, "_xscale", 100) / 100.0, sy = num(a_obj, "_yscale", 100) / 100.0;
					const double ox = num(a_obj, "_x", 0), oy = num(a_obj, "_y", 0);
					const double x0 = ox + num(r, "xMin", 0) * sx, x1 = ox + num(r, "xMax", 0) * sx;
					const double y0 = oy + num(r, "yMin", 0) * sy, y1 = oy + num(r, "yMax", 0) * sy;
					if (x1 > x0 && y1 > y0 && x1 - x0 < 1e6) {
						bounds[a_key] = ImVec4(static_cast<float>((x0 - a_frame.left) / fw), static_cast<float>((y0 - a_frame.top) / fh),
							static_cast<float>((x1 - a_frame.left) / fw), static_cast<float>((y1 - a_frame.top) / fh));
					}
				}
			}
		};
		if (a_hud) {
			RE::GFxValue root;
			a_hud->GetVariable(&root, "_root");
			const auto frame = a_hud->GetVisibleFrameRect();
			RE::GFxValue container;
			double       csx = 1.0, csy = 1.0;
			bool         containerShown = true;
			if (a_hud->GetVariable(&container, "_root.WidgetContainer") && container.IsDisplayObject()) {
				csx = num(container, "_xscale", 100) / 100.0;
				csy = num(container, "_yscale", 100) / 100.0;
				RE::GFxValue v;
				containerShown = !(container.GetMember("_visible", &v) && v.IsBool() && !v.GetBool()) && num(container, "_alpha", 100) > 1.0;
			}
			ForEachSkyUIWidget(a_hud, [&](const std::string& a_swf, RE::GFxValue& a_clip) {
				RE::GFxValue v;
				const bool   shown = containerShown && !(a_clip.GetMember("_visible", &v) && v.IsBool() && !v.GetBool()) && num(a_clip, "_alpha", 100) > 1.0;
				handle("skyui:" + a_swf, a_clip, &root, frame, csx, csy, shown);
			});
		}
		if (auto* ui = RE::UI::GetSingleton()) {
			for (auto& [name, entry] : ui->menuMap) {
				const std::string_view n = name.c_str() ? std::string_view(name.c_str()) : std::string_view{};
				if (n.empty() || IsKnownMenu(n) || !entry.menu || !entry.menu->uiMovie) continue;
				const std::string key = "menu:" + std::string(n);
				if (!find(key) && !bases_.contains(key)) {
					// not moved: only measured, for Studio (cheap enough: a few menus)
				}
				RE::GFxValue root;
				if (!entry.menu->uiMovie->GetVariable(&root, "_root") || !root.IsDisplayObject()) continue;
				// a menu counts as on the screen only while it is open and its movie is shown
				const bool shown = ui->IsMenuOpen(n) && entry.menu->uiMovie->GetVisible() && RootShown(entry.menu->uiMovie.get());
				if (!shown && !find(key) && !bases_.contains(key)) continue;  // nothing to set, nothing to measure
				handle(key, root, nullptr, entry.menu->uiMovie->GetVisibleFrameRect(), 1.0, 1.0, shown);
			}
		}
		std::scoped_lock lk(scanLock_);
		bounds_ = std::move(bounds);
	}

	void VanillaHudSuppressor::RequestWatch(int a_frames)
	{
		{
			std::scoped_lock lk(scanLock_);
			watchDone_.reset();
		}
		watchNew_.store(true, std::memory_order_release);
		watchLeft_.store(a_frames, std::memory_order_release);
	}

	std::optional<std::vector<VanillaHudSuppressor::Watched>> VanillaHudSuppressor::WatchResult() const
	{
		std::scoped_lock lk(scanLock_);
		return watchDone_;
	}

	void VanillaHudSuppressor::Watch(RE::GFxMovieView* a_hud, const HUD::VanillaHudFlags& a_eff)
	{
		if (watchNew_.exchange(false, std::memory_order_acq_rel)) watch_.clear();
		auto seen = [](RE::GFxValue& a_clip) {
			RE::GFxValue v;
			if (a_clip.GetMember("_visible", &v) && v.IsBool() && !v.GetBool()) return false;
			return !(a_clip.GetMember("_alpha", &v) && v.IsNumber()) || v.GetNumber() > 1.0;
		};
		auto count = [&](const std::string& a_key, bool HUD::VanillaHudFlags::*a_flag, bool a_shown) {
			auto it = std::ranges::find_if(watch_, [&](const Watched& w) { return w.flag == a_flag && w.key == a_key; });
			if (it == watch_.end()) it = watch_.insert(watch_.end(), Watched{ a_key, a_flag });
			++it->frames;
			it->shown += a_shown;
		};
		for (std::size_t i = 0; i < std::size(kClips); ++i) {
			if (!(a_eff.*(kClips[i].flag)) || !slotHidden_[i]) continue;
			auto& slot = cachedSlots_[i];
			bool  any = false, shown = false;
			for (std::uint8_t k = 0; k < slot.count; ++k) {
				if (!slot.clips[k].IsDisplayObject()) continue;
				any = true;
				shown |= seen(slot.clips[k]);
			}
			if (any) count({}, kClips[i].flag, shown);
		}
		if (a_eff.hiddenExternal.empty()) return;
		auto wants = [&](const std::string& a_key) { return std::ranges::find(a_eff.hiddenExternal, a_key) != a_eff.hiddenExternal.end(); };
		ForEachSkyUIWidget(a_hud, [&](const std::string& a_swf, RE::GFxValue& a_clip) {
			if (const std::string key = "skyui:" + a_swf; wants(key)) count(key, nullptr, seen(a_clip));
		});
		if (auto* ui = RE::UI::GetSingleton()) {
			for (const auto& k : a_eff.hiddenExternal) {
				if (!k.starts_with("menu:")) continue;
				const auto name = std::string_view(k).substr(5);
				const auto menu = ui->GetMenu(name);
				if (!menu || !menu->uiMovie || !ui->IsMenuOpen(name)) continue;
				count(k, nullptr, menu->uiMovie->GetVisible() && RootShown(menu->uiMovie.get()));
			}
		}
	}

	void VanillaHudSuppressor::Update(const HUD::VanillaHudFlags& a_flags, bool a_masterHudEnabled)
	{
		{
			std::scoped_lock lk(wantedLock_);
			if (!haveWanted_ || wanted_ != a_flags) wanted_ = a_flags;
			wantedMaster_ = a_masterHudEnabled;
			haveWanted_ = true;
		}
		PostWork();
	}

	void VanillaHudSuppressor::RequestReset()
	{
		resetWanted_.store(true, std::memory_order_release);
		PostWork();
	}

	void VanillaHudSuppressor::PostWork()
	{
		if (!SKSE::GetTaskInterface() || workQueued_.exchange(true, std::memory_order_acq_rel)) return;
		Core::QueueUiTask([]() { GetSingleton()->Work(); });
	}

	void VanillaHudSuppressor::Work()
	{
		workQueued_.store(false, std::memory_order_release);  // first: what is asked for from here on gets a task of its own
		HUD::VanillaHudFlags flags;
		bool                 master = false, have = false;
		{
			std::scoped_lock lk(wantedLock_);
			flags = wanted_;
			master = wantedMaster_;
			have = haveWanted_;
		}
		std::scoped_lock lk(workLock_);
		if (resetWanted_.exchange(false, std::memory_order_acq_rel)) ResetCache();
		if (have) Apply(flags, master);
	}

	void VanillaHudSuppressor::Apply(const HUD::VanillaHudFlags& a_flags, bool a_masterHudEnabled)
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui) return;

		const auto hudMenu = ui->GetMenu<RE::HUDMenu>();
		if (!hudMenu || !hudMenu->uiMovie) {
			ResetCache();
			return;
		}

		RE::GFxMovieView*          movie = hudMenu->uiMovie.get();
		const HUD::VanillaHudFlags eff = a_masterHudEnabled ? a_flags : HUD::VanillaHudFlags{};
		const bool                 movieChanged = (movie != lastMovie_) || !hasApplied_;

		if (movieChanged) {
			for (auto& slot : cachedSlots_) {
				for (auto& c : slot.clips) c.SetUndefined();
				slot.count = 0;
				slot.resolved = false;
				slot.haveOrig = {};
			}
			slotHidden_ = {};
			reassertTick_ = 0;
		}

		if (scanRequested_.exchange(false, std::memory_order_acq_rel)) {
			Utils::SafeStage("VanillaHud.Scan", 0, [&]() { Scan(movie); });
		}
		// other mods' elements moved in Studio: set often enough to follow a drag, rarely otherwise
		{
			const bool measuring = measuring_.load(std::memory_order_acquire);  // Studio shows the frames of other mods' elements
			const bool moved = !eff.movedExternal.empty() || !bases_.empty();
			if ((measuring || moved) && (++transformTick_ % (measuring ? 2u : 15u)) == 0) {
				Utils::SafeStage("VanillaHud.Transforms", 0, [&]() { ApplyTransforms(movie, eff.movedExternal); });
			}
		}

		const bool flagsChanged = (eff != lastApplied_);
		const bool again = hideAgain_.exchange(false, std::memory_order_acq_rel);
		const bool periodicReassert = ((++reassertTick_ % 10) == 0) || again;
		if (const int left = watchLeft_.load(std::memory_order_acquire); left > 0 && !movieChanged && !flagsChanged) {
			// a frame in which something was just hidden or let go says nothing: skipped above
			Utils::SafeStage("VanillaHud.Watch", 0, [&]() { Watch(movie, eff); });
			if (left == 1) {
				std::scoped_lock lk(scanLock_);
				watchDone_ = watch_;
			}
			watchLeft_.store(left - 1, std::memory_order_release);
		}
		bool       anyHidden = !eff.hiddenExternal.empty();
		for (const auto& c : kClips) anyHidden |= eff.*(c.flag);

		const bool menuReplaced = !eff.hiddenExternal.empty() && HiddenMovieReplaced();

		if (!movieChanged && !flagsChanged && !menuReplaced && (!periodicReassert || !anyHidden)) {
			return;
		}

		Utils::SafeStage("VanillaHud.Apply", 0, [&]() {
			auto& rt = hudMenu->GetRuntimeData();
			if (!rt.root.IsDisplayObject()) return;
			RE::GFxValue root = rt.root;

			for (std::size_t i = 0; i < std::size(kClips); ++i) {
				const bool hide = eff.*(kClips[i].flag);
				const bool was = slotHidden_[i];
				// a clip is only ever touched once it was hidden: what we never hid stays the movie's own
				const bool needApply = hide ? (movieChanged || !was || periodicReassert) : was;
				if (!needApply) continue;
				auto& slot = cachedSlots_[i];
				// found again now and then while hidden: a mod (Infinity UI, Compass Navigation Overhaul) may
				// put its own clip in the place after we first looked, and the old one is gone
				if (!slot.resolved || (hide && periodicReassert)) {
					FindClips(root, kClips[i].paths, slot);
				}
				if (!hide) ShowSlot(slot);
				for (std::uint8_t k = 0; hide && k < slot.count; ++k) {
					auto& clip = slot.clips[k];
					if (!clip.IsDisplayObject()) continue;
					if (!slot.haveOrig[k]) {
						RE::GFxValue v, a;
						slot.origVisible[k] = !clip.GetMember("_visible", &v) || !v.IsBool() || v.GetBool();
						slot.origAlpha[k] = clip.GetMember("_alpha", &a) && a.IsNumber() ? a.GetNumber() : 100.0;
						slot.haveOrig[k] = true;
					}
					clip.SetMember("_visible", RE::GFxValue(false));
					clip.SetMember("_alpha", RE::GFxValue(0.0));
				}
				slotHidden_[i] = hide;
			}
			ApplyExternal(movie, eff.hiddenExternal, movieChanged || periodicReassert || menuReplaced);
		});

		lastMovie_ = movie;
		lastApplied_ = eff;
		hasApplied_ = true;
	}
}

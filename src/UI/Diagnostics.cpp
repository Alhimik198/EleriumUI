#include "UI/Diagnostics.h"
#include "Core/Config.h"
#include "Core/MainTask.h"
#include "Core/PerfMonitor.h"
#include "Core/SessionManager.h"
#include "Game/VanillaHudSuppressor.h"
#include "HUD/HudLayoutEngine.h"
#include "UI/Bundles.h"
#include "UI/InventoryMenu.h"
#include "UI/MenuSkin.h"
#include "UI/ScreenElements.h"
#include "UI/Theme.h"
#include "Utils/FormUtils.h"
#include "Utils/UserFiles.h"

#include <psapi.h>
#include <winver.h>
#pragma comment(lib, "version.lib")

namespace Elerium::UI
{
	namespace fs = std::filesystem;

	namespace
	{
		constexpr int kWatchFrames = 60;

		// the game's menus Elerium replaces, as the player calls them
		struct MenuName
		{
			std::string_view         menu;
			TrPair                   name;
			bool Core::PluginConfig::*on;
		};
		constexpr MenuName kMenus[] = {
			{ "InventoryMenu", TrP("Inventory (I / Tab)", "Инвентарь (I / Tab)"), &Core::PluginConfig::replaceVanillaInventory },
			{ "ContainerMenu", TrP("Containers and bodies", "Контейнеры и трупы"), &Core::PluginConfig::replaceContainerMenu },
			{ "BarterMenu", TrP("Trading", "Торговля"), &Core::PluginConfig::replaceBarterMenu },
			{ "MagicMenu", TrP("Magic (P)", "Магия (P)"), &Core::PluginConfig::replaceMagicMenu },
			{ "FavoritesMenu", TrP("Favourites (Q)", "Избранное (Q)"), &Core::PluginConfig::replaceFavoritesMenu },
			{ "Crafting Menu", TrP("Crafting (forge, tanning, cooking)", "Крафт (кузня, дубильня, готовка)"), &Core::PluginConfig::replaceCraftingMenu },
			{ "GiftMenu", TrP("Gifts", "Подарки"), &Core::PluginConfig::replaceGiftMenu },
			{ "TweenMenu", TrP("The Tab menu", "Меню Tab"), &Core::PluginConfig::replaceTweenMenu },
			{ "Sleep/Wait Menu", TrP("Sleep / wait", "Сон / ожидание"), &Core::PluginConfig::replaceSleepWaitMenu },
		};

		std::string ReadFile(const fs::path& a_p)
		{
			std::ifstream in(a_p, std::ios::binary);
			return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		}

		enum class JsonState
		{
			Good,
			Missing,
			Broken
		};
		JsonState LookAtJson(const fs::path& a_p)
		{
			std::error_code ec;
			if (!fs::is_regular_file(a_p, ec)) return JsonState::Missing;
			return nlohmann::json::accept(ReadFile(a_p), true) ? JsonState::Good : JsonState::Broken;
		}

		void ReplaceAll(std::string& a_s, std::string_view a_what, std::string_view a_with)
		{
			if (a_what.empty()) return;
			std::string out;
			std::size_t from = 0;
			// no regard to case: Windows paths are written either way
			const auto same = [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); };
			for (;;) {
				const auto it = std::search(a_s.begin() + static_cast<std::ptrdiff_t>(from), a_s.end(), a_what.begin(), a_what.end(), same);
				if (it == a_s.end()) break;
				const auto at = static_cast<std::size_t>(it - a_s.begin());
				out.append(a_s, from, at - from).append(a_with);
				from = at + a_what.size();
			}
			if (from) a_s = out.append(a_s, from, std::string::npos);
		}

		std::string Env(const wchar_t* a_name)
		{
			std::wstring buf(32768, L'\0');
			const DWORD  n = ::GetEnvironmentVariableW(a_name, buf.data(), static_cast<DWORD>(buf.size()));
			if (n == 0 || n >= buf.size()) return {};
			buf.resize(n);
			return FormUtils::PathToUtf8(fs::path(buf));
		}

		// what tells who plays is taken out: the Windows user's folder and name, the game's folder, the character
		struct Private
		{
			std::vector<std::pair<std::string, std::string>> words;

			void Add(std::string a_what, const char* a_with, bool a_path)
			{
				if (a_what.size() < 3) return;
				if (a_path) {
					std::string slashes = a_what;
					std::ranges::replace(slashes, '\\', '/');
					if (slashes != a_what) words.emplace_back(slashes, a_with);
				}
				words.emplace_back(std::move(a_what), a_with);
			}
			std::string Clean(std::string a_s) const
			{
				for (const auto& [what, with] : words) ReplaceAll(a_s, what, with);
				return a_s;
			}
		};

		Private WhatIsPrivate()
		{
			Private      p;
			std::wstring exe(32768, L'\0');
			exe.resize(::GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size())));
			p.Add(FormUtils::PathToUtf8(fs::path(exe).parent_path()), "<game>", true);
			p.Add(Env(L"USERPROFILE"), "<user>", true);
			p.Add(Env(L"USERNAME"), "<user>", false);
			if (auto* pc = ::GetModuleHandleW(L"SkyrimSE.exe") ? RE::PlayerCharacter::GetSingleton() : nullptr) {
				if (const char* n = pc->GetName(); n && *n) p.Add(n, "<character>", false);
			}
			return p;
		}

		std::string FileVersion(const std::wstring& a_path)
		{
			DWORD       handle = 0;
			const DWORD size = ::GetFileVersionInfoSizeW(a_path.c_str(), &handle);
			if (!size) return "-";
			std::vector<std::byte> data(size);
			VS_FIXEDFILEINFO*      info = nullptr;
			UINT                   len = 0;
			if (!::GetFileVersionInfoW(a_path.c_str(), 0, size, data.data()) || !::VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &len) || !info) return "-";
			return std::format("{}.{}.{}.{}", HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS), HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
		}

		// the SKSE plugins in the game now, with their versions
		std::string LoadedPlugins()
		{
			std::vector<HMODULE> mods(2048);
			DWORD                need = 0;
			if (!::K32EnumProcessModules(::GetCurrentProcess(), mods.data(), static_cast<DWORD>(mods.size() * sizeof(HMODULE)), &need)) return "?\n";
			mods.resize(std::min<std::size_t>(mods.size(), need / sizeof(HMODULE)));
			std::vector<std::string> lines;
			for (const auto m : mods) {
				std::wstring path(4096, L'\0');
				path.resize(::GetModuleFileNameW(m, path.data(), static_cast<DWORD>(path.size())));
				// a mod manager gives the mod's own folder here, but the end of the path is the same
				if (!FormUtils::IContains(FormUtils::PathToUtf8(fs::path(path)), "\\skse\\plugins\\")) continue;
				if (!FormUtils::EndsWithIgnoreCase(FormUtils::PathToUtf8(fs::path(path)), ".dll")) continue;  // a plugin's own Python modules and the like
				lines.push_back(std::format("  {}  {}\n", FormUtils::PathToUtf8(fs::path(path).filename()), FileVersion(path)));
			}
			std::ranges::sort(lines, {}, [](const std::string& s) { return FormUtils::ToLower(s); });
			std::string out;
			for (const auto& l : lines) out += l;
			return out;
		}

		std::string LastLogLines(std::size_t a_n)
		{
			const auto dir = logger::log_directory();
			if (!dir) return {};
			const std::string text = ReadFile(*dir / "EleriumUI.log");
			std::size_t       at = text.size();
			for (std::size_t n = 0; at > 0; --at) {
				if (text[at - 1] == '\n' && at != text.size() && ++n == a_n) break;
			}
			return text.substr(at);
		}

		ImVec4 ColorOf(Diagnostics::Level a_l) { return a_l == Diagnostics::Level::Good ? Theme::kGood : a_l == Diagnostics::Level::Look ? Theme::kWarn : Theme::kBad; }
	}

	Diagnostics* Diagnostics::GetSingleton()
	{
		static Diagnostics instance;
		return &instance;
	}

	void Diagnostics::SetVersions(std::string a_text)
	{
		std::scoped_lock lk(lock_);
		versions_ = std::move(a_text);
	}

	void Diagnostics::Note(std::string_view a_menu, Menu a_what, std::string_view a_who)
	{
		std::scoped_lock lk(lock_);
		menus_[std::string(a_menu)] = { a_what, std::string(a_who), false, Clock::now() };
	}

	void Diagnostics::Opened()
	{
		std::scoped_lock lk(lock_);
		for (auto& [name, n] : menus_) {
			if (n.what == Menu::Ours) n.opened = true;
		}
	}

	void Diagnostics::Check()
	{
		checking_ = true;
		begun_ = Clock::now();
		StartFiles();
		Game::VanillaHudSuppressor::GetSingleton()->RequestWatch(kWatchFrames);
	}

	// ------------------------------------------------------------------ what is looked at
	void Diagnostics::AddHiding(Group& a_g)
	{
		auto*      sup = Game::VanillaHudSuppressor::GetSingleton();
		auto*      engine = HUD::HudLayoutEngine::GetSingleton();
		const auto preset = engine->GetPresetCopy();
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		if (!cfg.hudEnabled) {
			a_g.rows.push_back({ Level::Look, Tr("Elerium's HUD is off: nothing of the game's or other mods' is hidden.", "HUD Elerium выключен: ничего игрового и чужого не скрыто."), {},
				{ { Tr("Turn it on", "Включить"), []() { Core::SessionManager::GetSingleton()->ToggleHudMaster(); } } } });
			return;
		}
		// drawn twice
		for (const auto& e : ScreenElements()) {
			if (GetScreenState(preset, e) != ScreenState::Both) continue;
			const auto* p = &e;
			a_g.rows.push_back({ Level::Look, std::format("{}: {}", e.name(), Tr("drawn twice, by Elerium and by the game", "рисуется дважды, и Elerium, и игрой")), {},
				{ { Tr("Keep Elerium's", "Оставить Elerium"), [p]() { SetScreenState(*p, ScreenState::Elerium); } },
					{ Tr("Keep the game's", "Оставить игру"), [p]() { SetScreenState(*p, ScreenState::Game); } } } });
		}
		// hidden, though one works with it: "hide all" once took these too
		{
			std::vector<std::string> keys;
			std::string              names;
			for (const auto& e : sup->ListExternal(preset.vanillaHud)) {
				if (!e.working || std::ranges::find(preset.vanillaHud.hiddenExternal, e.key) == preset.vanillaHud.hiddenExternal.end()) continue;
				keys.push_back(e.key);
				names += (names.empty() ? "" : ", ") + e.key.substr(e.key.find(':') + 1);
			}
			if (!keys.empty()) {
				a_g.rows.push_back({ Level::Look, Tr("Menus and prompts of other mods are hidden: they can't be used", "Скрыты рабочие меню и подсказки других модов: ими нельзя пользоваться"), names,
					{ { Tr("Show them", "Показать их"), [engine, keys]() {
						engine->WithPresetWrite([&](HUD::HudPreset& p) {
							std::erase_if(p.vanillaHud.hiddenExternal, [&](const std::string& k) { return std::ranges::find(keys, k) != keys.end(); });
						});
					} } } });
			}
		}
		// hidden, and is it so
		const auto watch = sup->WatchResult();
		if (!watch) {
			a_g.rows.push_back({ Level::Look, Tr("What is hidden can be checked only in the game, with a save loaded.", "Проверить скрытое можно только в игре, с загруженным сохранением."), {}, {} });
			return;
		}
		int         fine = 0;
		std::string fineNames;
		for (const auto& w : *watch) {
			if (w.frames == 0) continue;  // not on the screen at all now: nothing to hide
			std::string name = w.key;
			for (const auto& e : ScreenElements()) {
				if (w.flag && e.flag == w.flag) name = e.name();
			}
			if (w.shown == 0) {
				++fine;
				fineNames += (fineNames.empty() ? "" : ", ") + name;
				continue;
			}
			const bool still = w.shown * 2 >= w.frames;
			a_g.rows.push_back({ still ? Level::Broken : Level::Look,
				std::format("{}: {}", name, still ? Tr("should be hidden, but is seen", "должно быть скрыто, но видно") : Tr("hidden, but something shows it again now and then", "скрыто, но что-то время от времени показывает его снова")),
				std::vformat(Tr("Seen in {} frames of {}.", "Видно в кадрах: {} из {}."), std::make_format_args(w.shown, w.frames)),
				{ { Tr("Hide again", "Скрыть заново"), [sup]() { sup->HideAgain(); } } } });
		}
		if (fine > 0) a_g.rows.push_back({ Level::Good, std::vformat(Tr("Hidden, as it should be: {}", "Скрыто, как и должно быть: {}"), std::make_format_args(fine)), {}, {}, fineNames });
		if (a_g.rows.empty()) a_g.rows.push_back({ Level::Good, Tr("Nothing is set to be hidden, nothing is drawn twice.", "Ничего не скрывается и не двоится."), {}, {} });
	}

	void Diagnostics::AddMenus(Group& a_g)
	{
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		if (!cfg.inventoryEnabled) {
			a_g.rows.push_back({ Level::Look, Tr("Elerium's inventory and menus are off: every menu is the game's own.", "Инвентарь и меню Elerium выключены: все меню игровые."), {},
				{ { Tr("Turn it on", "Включить"), []() { Core::ConfigManager::GetSingleton()->Update([](Core::PluginConfig& c) { c.inventoryEnabled = true; }); } } } });
			return;
		}
		if (InventoryMenu::VanillaMenus()) {
			a_g.rows.push_back({ Level::Look, Tr("The game's own menus are on for a while (a key switched it).", "Временно включены ванильные меню (переключено клавишей)."),
				{}, { { Tr("Elerium's menus again", "Вернуть меню Elerium"), []() { Core::QueueMainTask([]() { if (InventoryMenu::VanillaMenus()) InventoryMenu::ToggleVanillaMenus(); }); } } } });
		}
		std::map<std::string, MenuNote> notes;
		{
			std::scoped_lock lk(lock_);
			notes = menus_;
		}
		std::string off, unseen;
		int         on = 0, seen = 0;
		auto        add = [](std::string& a_to, const char* a_name) { a_to += (a_to.empty() ? "" : ", ") + std::string(a_name); };
		for (const auto& m : kMenus) {
			// containers: looting with Elerium's window replaces the menu too
			const bool container = m.menu == "ContainerMenu";
			if (!(cfg.*m.on) && !(container && cfg.lootMode == 3)) {
				add(off, m.name());
				continue;
			}
			++on;
			const auto it = notes.find(std::string(m.menu));
			if (it == notes.end()) {
				add(unseen, m.name());
				continue;
			}
			seen += it->second.what == Menu::Ours && it->second.opened;
			const auto& n = it->second;
			switch (n.what) {
			case Menu::Ours:
				if (!n.opened && Clock::now() - n.at > 3s) {
					a_g.rows.push_back({ Level::Broken, std::format("{}: {}", m.name(), Tr("Elerium's window did not open the last time", "в последний раз окно Elerium не открылось")), {}, {} });
				}
				break;
			case Menu::Switched: break;  // said above, while it lasts
			case Menu::Yielded:
				a_g.rows.push_back({ Level::Good, std::format("{}: {} {}", m.name(), Tr("the last bench was left to", "последний станок уступлен моду"), n.who),
					Tr("Set by \"Leave benches to hand-crafting mods\", page Menus and looting.", "Так задано в «Уступать станки модам ручного крафта», раздел «Меню и лут»."), {} });
				break;
			case Menu::Gamepad:
				a_g.rows.push_back({ Level::Good, std::format("{}: {}", m.name(), Tr("the game's own, as a gamepad is in use", "игровое, потому что подключён геймпад")), {}, {} });
				break;
			case Menu::NoTarget:
				a_g.rows.push_back({ Level::Look, std::format("{}: {}", m.name(), Tr("the game's own the last time: Elerium could not tell what was opened", "в последний раз игровое: Elerium не понял, что открыто")), {}, {} });
				break;
			}
		}
		// a setting says what should be; only a menu that was opened says what is
		std::string detail;
		if (!unseen.empty()) detail = std::format("{}: {}", Tr("Not opened yet, so not checked", "Ещё не открывались, поэтому не проверены"), unseen);
		if (!off.empty()) detail += std::format("{}{}: {}", detail.empty() ? "" : "\n", Tr("Left to the game in the settings", "Оставлены игре в настройках"), off);
		a_g.rows.push_back({ Level::Good, std::vformat(Tr("Menus set to Elerium's: {}; opened and working since the game was started: {}", "Меню, порученных Elerium: {}; открывались и работают с начала игры: {}"), std::make_format_args(on, seen)),
			detail, {} });
	}

	void Diagnostics::AddFiles(Group& a_g, const std::string& a_folder)
	{
		const auto cfg = Core::ConfigManager::GetSingleton()->Get();
		const auto preset = HUD::HudLayoutEngine::GetSingleton()->GetPresetCopy();
		const auto root = UserFiles::Root();
		{
			static std::atomic<int> s_probe{ 0 };  // two checks may run at once
			const auto probe = root / std::format(".write_test{}", ++s_probe);
			const bool can = FormUtils::WriteTextFileAtomic(probe, "x");
			std::error_code ec;
			if (can) fs::remove(probe, ec);
			const auto& shown = a_folder;
			if (!can) {
				a_g.rows.push_back({ Level::Broken, Tr("Your folder can't be written to: changes will be lost", "В вашу папку нельзя писать: изменения пропадут"), shown, {} });
			} else {
				const bool inMod = root == UserFiles::ModRoot();
				a_g.rows.push_back({ inMod ? Level::Look : Level::Good,
					inMod ? Tr("Documents can't be used: your files are in the mod's folder, an update may remove them", "Папка «Документы» недоступна: ваши файлы лежат в папке мода, обновление может их удалить")
					      : Tr("Your folder can be written to", "Ваша папка доступна для записи"),
					shown, { { Tr("Open the folder", "Открыть папку"), [root]() { UserFiles::OpenFolder(root); }, false } } });
			}
		}
		// what is in use
		int  good = 0;
		auto used = [&](const char* a_what, const char* a_sub, const std::string& a_name, std::vector<Fix> a_fixes) {
			if (a_name.empty()) return;
			const auto state = LookAtJson(UserFiles::Find(UserFiles::Json(a_sub, FormUtils::SanitizeFilename(a_name))));
			if (state == JsonState::Good) {
				++good;
				return;
			}
			a_g.rows.push_back({ Level::Broken, std::format("{} \"{}\": {}", a_what, a_name, state == JsonState::Missing ? Tr("the file is not there", "файла нет") : Tr("the file is damaged", "файл повреждён")),
				std::format("{}/{}.json", a_sub, FormUtils::SanitizeFilename(a_name)), std::move(a_fixes) });
		};
		used(Tr("HUD preset", "Пресет HUD"), "Presets", cfg.activePreset, {});
		used(Tr("HUD skin", "Скин HUD"), "Skins", preset.activeSkin, {});
		used(Tr("Window skin", "Скин окна"), "MenuSkins", cfg.menuSkin, {});
		used(Tr("The Tab menu's skin", "Скин меню Tab"), "MenuSkins", cfg.tweenSkin, {});
		used(Tr("Inventory layout", "Макет инвентаря"), "InventoryLayouts", cfg.inventoryLayout,
			{ { Tr("Automatic layout", "Автоматический макет"), []() { Core::ConfigManager::GetSingleton()->Update([](Core::PluginConfig& c) { c.inventoryLayout.clear(); }); } } });
		if (!cfg.iconPack.empty()) {
			std::error_code ec;
			if (fs::is_directory(UserFiles::ModRoot() / "IconPacks" / FormUtils::Utf8ToPath(cfg.iconPack), ec)) {
				++good;
			} else {
				a_g.rows.push_back({ Level::Broken, std::format("{} \"{}\": {}", Tr("Icon pack", "Пак значков"), cfg.iconPack, Tr("the folder is not there", "папки нет")), {},
					{ { Tr("Use the plain icons", "Взять обычные значки"), []() { BundleManager::SetIconPack(""); } } } });
			}
		}
		if (good > 0) a_g.rows.push_back({ Level::Good, std::vformat(Tr("Files in use, all readable: {}", "Используемые файлы читаются: {}"), std::make_format_args(good)), {}, {} });
		// the player's other files
		for (const char* sub : { "Presets", "Skins", "MenuSkins", "InventoryLayouts", "" }) {
			const fs::path  dir = *sub ? root / sub : root;
			std::error_code ec;
			for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
				if (!FormUtils::EndsWithIgnoreCase(FormUtils::PathToUtf8(it->path().extension()), ".json") || LookAtJson(it->path()) != JsonState::Broken) continue;
				a_g.rows.push_back({ Level::Look, std::format("{}: {}", FormUtils::PathToUtf8(it->path().filename()), Tr("the file is damaged", "файл повреждён")), *sub ? std::string(sub) + "/" : std::string{}, {} });
			}
		}
		// EleriumUI.ini as it was read at start
		std::string odd;
		for (const auto& n : Core::ConfigManager::GetSingleton()->IniNotes()) odd += (odd.empty() ? "" : "\n") + n;
		if (!odd.empty()) a_g.rows.push_back({ Level::Look, Tr("EleriumUI.ini had lines that were not understood", "В EleriumUI.ini были строки, которые не разобрались"), odd, {} });
		else a_g.rows.push_back({ Level::Good, Tr("EleriumUI.ini was read in full", "EleriumUI.ini прочитан полностью"), {}, {} });
		{
			std::scoped_lock lk(lock_);
			a_g.rows.push_back({ Level::Good, std::format("Elerium UI {}{}{}", ELERIUM_VERSION_STRING, versions_.empty() ? "" : ", ", versions_), {}, {} });
		}
	}

	void Diagnostics::AddSmoothness(Group& a_g)
	{
		const auto s = Core::PerfMonitor::GetSingleton()->GetSlow();
		if (s.count == 0) {
			a_g.rows.push_back({ Level::Good, Tr("No slow frames of Elerium since the game was started", "Медленных кадров Elerium с начала игры не было"), {}, {} });
			return;
		}
		const double worst = static_cast<double>(s.worst.front().us) / 1000.0;
		std::string  more;
		for (const auto& f : s.worst) more += std::format("{}{}  {:.1f} ms: {}", more.empty() ? "" : "\n", f.when, f.us / 1000.0, f.where);
		// a few (a window opened, a first show) are nobody's trouble
		a_g.rows.push_back({ s.count > 60 ? Level::Look : Level::Good,
			std::vformat(Tr("Slow frames of Elerium since the game was started: {}, the longest {:.1f} ms", "Медленных кадров Elerium с начала игры: {}, самый долгий {:.1f} мс"), std::make_format_args(s.count, worst)),
			s.worst.front().where, {}, more });
	}

	void Diagnostics::StartFiles()
	{
		std::promise<Group> p;
		files_ = p.get_future();
		// the character's name is asked of the game: here, not on the thread
		std::thread([this, p = std::move(p), folder = WhatIsPrivate().Clean(FormUtils::PathToUtf8(UserFiles::Root()))]() mutable {
			Group g{ Tr("Files", "Файлы"), {} };
			try {
				AddFiles(g, folder);
			} catch (const std::exception& e) {
				g.rows.push_back({ Level::Broken, Tr("This could not be checked", "Это проверить не удалось"), e.what(), {} });
			}
			Sort(g);
			p.set_value(std::move(g));
		}).detach();
	}

	void Diagnostics::Sort(Group& a_g)
	{
		std::ranges::stable_sort(a_g.rows, std::ranges::greater{}, [](const Row& r) { return static_cast<int>(r.level); });
	}

	void Diagnostics::Build()
	{
		groups_.clear();
		auto add = [&](const char* a_name, void (Diagnostics::*a_fn)(Group&)) {
			Group g{ a_name, {} };
			try {
				(this->*a_fn)(g);
			} catch (const std::exception& e) {
				g.rows.push_back({ Level::Broken, Tr("This could not be checked", "Это проверить не удалось"), e.what(), {} });
			}
			Sort(g);
			groups_.push_back(std::move(g));
		};
		add(Tr("On the screen", "На экране"), &Diagnostics::AddHiding);
		add(Tr("Menus", "Меню"), &Diagnostics::AddMenus);
		if (!files_.valid()) StartFiles();
		if (files_.wait_for(checking_ ? 0s : 10s) == std::future_status::ready) groups_.push_back(files_.get());
		else groups_.push_back({ Tr("Files", "Файлы"), { { Level::Broken, Tr("This could not be checked", "Это проверить не удалось"), {}, {} } } });
		add(Tr("Smoothness", "Плавность"), &Diagnostics::AddSmoothness);
	}

	// ------------------------------------------------------------------ the page
	void Diagnostics::Draw()
	{
		const double now = ImGui::GetTime();
		if (now - std::exchange(lastDrawn_, now) > 1.0) Check();  // the page was just opened
		const bool read = !files_.valid() || files_.wait_for(0s) == std::future_status::ready || Clock::now() - begun_ > 30s;
		if (checking_ && read && (!Game::VanillaHudSuppressor::GetSingleton()->WatchBusy() || Clock::now() - begun_ > 4s)) {
			Build();
			checking_ = false;
		}
		int broken = 0, look = 0;
		for (const auto& g : groups_) {
			for (const auto& r : g.rows) {
				broken += r.level == Level::Broken;
				look += r.level == Level::Look;
			}
		}
		if (groups_.empty()) {
			ImGui::TextColored(Theme::kMuted, "%s", Tr("Looking...", "Проверяю..."));
			return;
		}
		if (!broken && !look) {
			ImGui::TextColored(Theme::kGood, "%s", Tr("Everything is in order.", "Всё в порядке."));
		} else {
			ImGui::TextColored(broken ? Theme::kBad : Theme::kWarn, "%s",
				std::vformat(Tr("Not working: {}. Worth a look: {}.", "Не работает: {}. Стоит посмотреть: {}."), std::make_format_args(broken, look)).c_str());
		}
		ImGui::BeginDisabled(checking_);
		if (ImGui::Button(checking_ ? Tr("Looking...###again", "Проверяю...###again") : Tr("Check again###again", "Проверить снова###again"))) Check();
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button(Tr("Save a report", "Сохранить отчёт"))) SaveReport();
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("%s", Tr("A text file in your folder: this page, the versions, the loaded SKSE plugins, the settings, the end of the log.\nWithout your Windows name and the character's. It is not sent anywhere.",
				"Текстовый файл в вашей папке: эта страница, версии, загруженные плагины SKSE, настройки, конец журнала.\nБез имени пользователя Windows и имени персонажа. Никуда не отправляется."));
		}
		ImGui::SameLine();
		if (ImGui::Button(Tr("Open the folder", "Открыть папку"))) UserFiles::OpenFolder(UserFiles::Root());

		std::optional<Fix> chosen;
		int                id = 0;
		for (const auto& g : groups_) {
			ImGui::SeparatorText(g.name.c_str());
			for (const auto& r : g.rows) {
				ImGui::PushID(id++);
				const float  h = ImGui::GetTextLineHeight();
				const ImVec2 p = ImGui::GetCursorScreenPos();
				ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + h * 0.5f, p.y + h * 0.55f), h * 0.27f, ImGui::ColorConvertFloat4ToU32(ColorOf(r.level)));
				ImGui::Indent(h * 1.3f);
				ImGui::PushTextWrapPos(0.0f);
				ImGui::TextUnformatted(r.text.c_str());
				if (!r.more.empty() && ImGui::IsItemHovered()) {
					ImGui::BeginTooltip();
					ImGui::PushTextWrapPos(ImGui::GetFontSize() * 40.0f);
					ImGui::TextUnformatted(r.more.c_str());
					ImGui::PopTextWrapPos();
					ImGui::EndTooltip();
				}
				if (!r.detail.empty()) ImGui::TextColored(Theme::kMuted, "%s", r.detail.c_str());
				ImGui::PopTextWrapPos();
				for (std::size_t i = 0; i < r.fixes.size(); ++i) {
					if (i) ImGui::SameLine();
					ImGui::PushID(static_cast<int>(i));
					if (ImGui::SmallButton(r.fixes[i].label.c_str())) chosen = r.fixes[i];
					ImGui::PopID();
				}
				ImGui::Unindent(h * 1.3f);
				ImGui::PopID();
			}
		}
		if (chosen) {  // after the rows: it may change them
			chosen->run();
			if (chosen->recheck) Check();
		}
	}

	// ------------------------------------------------------------------ the report
	std::string Diagnostics::ReportText() const
	{
		std::string out = std::format("Elerium UI {} - {}\n", ELERIUM_VERSION_STRING, FormUtils::FormatTimestampNow());
		constexpr const char* kMark[] = { "[ok]  ", "[look]", "[BAD] " };
		for (const auto& g : groups_) {
			out += std::format("\n== {}\n", g.name);
			for (const auto& r : g.rows) {
				out += std::format("{} {}\n", kMark[static_cast<int>(r.level)], r.text);
				for (const auto* s : { &r.detail, &r.more }) {
					std::istringstream in(*s);
					for (std::string l; std::getline(in, l);) out += "         " + l + "\n";
				}
			}
		}
		return out;
	}

	void Diagnostics::SaveReport()
	{
		if (groups_.empty()) Build();
		std::time_t t = std::time(nullptr);
		std::tm     tm{};
		localtime_s(&tm, &t);
		const auto file = UserFiles::Root() / std::format("Elerium-report-{:04}-{:02}-{:02}_{:02}-{:02}-{:02}.txt", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
		const std::string done = Tr("Report saved:", "Отчёт сохранён:"), failed = Tr("The file could not be written.", "Не удалось записать файл.");
		// versions of a few hundred DLLs are read from the disk: not in the frame
		std::thread([file, head = ReportText(), priv = WhatIsPrivate(), ini = Core::ConfigManager::GetSingleton()->IniText(), done, failed]() {
			try {
				std::string text = head;
				text += "\n== SKSE plugins\n" + LoadedPlugins();
				text += "\n== EleriumUI.ini\n" + ini;
				text += "\n== EleriumUI.log (the end)\n" + LastLogLines(200);
				const bool ok = FormUtils::WriteTextFileAtomic(file, priv.Clean(std::move(text)));
				logger::info("[Diagnostics] report {}.", ok ? "saved" : "NOT saved");
				Core::SessionManager::GetSingleton()->SetStatusToast(ok ? done + " " + FormUtils::PathToUtf8(file.filename()) : failed);
			} catch (const std::exception& e) {
				logger::error("[Diagnostics] report: {}", e.what());
			}
		}).detach();
	}
}

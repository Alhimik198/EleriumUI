#include "Game/ProfileAutoSwitcher.h"
#include "Game/GameTelemetry.h"
#include "HUD/HudLayoutEngine.h"
#include "Utils/FormUtils.h"
#include "Utils/UserFiles.h"
#include "Utils/SafeStage.h"
#include "UI/Localization.h"

namespace Elerium::Game
{
	const char* CombatBuildSlotName(CombatBuildSlot a_slot)
	{
		switch (a_slot) {
		case CombatBuildSlot::Exploration: return UI::Tr("Exploration (Out of Combat)", "Исследование (вне боя)");
		case CombatBuildSlot::Melee: return UI::Tr("Melee Combat", "Ближний бой");
		case CombatBuildSlot::Archer: return UI::Tr("Archer (Bow / Crossbow)", "Лучник (лук / арбалет)");
		case CombatBuildSlot::Mage: return UI::Tr("Mage (Spell / Staff)", "Маг (заклинание / посох)");
		case CombatBuildSlot::Stealth: return UI::Tr("Stealth / Sneaking", "Скрытность");
		case CombatBuildSlot::Beastform: return UI::Tr("Vampire Lord / Werewolf", "Лорд-вампир / оборотень");
		default: return UI::Tr("Exploration", "Исследование");
		}
	}

	ProfileAutoSwitcher* ProfileAutoSwitcher::GetSingleton()
	{
		static ProfileAutoSwitcher instance;
		return &instance;
	}

	std::filesystem::path ProfileAutoSwitcher::GetConfigPath()
	{
		return "AutoProfiles.json";  // UserFiles
	}

	void ProfileAutoSwitcher::Load()
	{
		const auto path = UserFiles::Find(GetConfigPath());
		std::error_code ec;
		if (!std::filesystem::exists(path, ec)) {
			return;
		}
		std::ifstream ifs(path, std::ios::binary);
		if (!ifs.is_open()) return;

		std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
		const auto j = nlohmann::json::parse(raw, nullptr, false, true);
		if (!j.is_object()) return;

		AutoProfileConfig loaded;
		try {
		loaded.enableCharacterBinding = j.value("enableCharacterBinding", true);
		loaded.enableBuildAutoSwitch = j.value("enableBuildAutoSwitch", false);
		loaded.debounceSeconds = std::clamp(j.value("debounceSeconds", 1.0f), 0.2f, 5.0f);

		if (j.contains("characterPresets") && j["characterPresets"].is_object()) {
			for (auto it = j["characterPresets"].begin(); it != j["characterPresets"].end(); ++it) {
				if (it.value().is_string()) {
					loaded.characterPresets[it.key()] = it.value().get<std::string>();
				}
			}
		}
		if (j.contains("buildPresets") && j["buildPresets"].is_array()) {
			const auto& arr = j["buildPresets"];
			for (std::size_t i = 0; i < loaded.buildPresets.size() && i < arr.size(); ++i) {
				if (arr[i].is_string()) {
					loaded.buildPresets[i] = arr[i].get<std::string>();
				}
			}
		}
		} catch (const nlohmann::json::exception& e) {
			logger::error("[ProfileAutoSwitcher] AutoProfiles.json has a value of the wrong type ({}); ignored.", e.what());
			return;
		}

		std::scoped_lock lk(mutex_);
		config_ = std::move(loaded);
		logger::info("[ProfileAutoSwitcher] Loaded AutoProfiles.json ({} character bindings).",
			config_.characterPresets.size());
	}

	void ProfileAutoSwitcher::Save() const
	{
		AutoProfileConfig copy;
		{
			std::scoped_lock lk(mutex_);
			copy = config_;
		}

		nlohmann::json charObj = nlohmann::json::object();
		for (const auto& [name, preset] : copy.characterPresets) {
			charObj[name] = preset;
		}
		nlohmann::json buildArr = nlohmann::json::array();
		for (const auto& p : copy.buildPresets) {
			buildArr.push_back(p);
		}

		const nlohmann::json out = {
			{ "format", "EleriumUI-AutoProfiles" },
			{ "version", 1 },
			{ "enableCharacterBinding", copy.enableCharacterBinding },
			{ "enableBuildAutoSwitch", copy.enableBuildAutoSwitch },
			{ "debounceSeconds", HUD::RoundFloatJson(copy.debounceSeconds) },
			{ "characterPresets", std::move(charObj) },
			{ "buildPresets", std::move(buildArr) }
		};

		const auto path = UserFiles::Own(GetConfigPath());
		FormUtils::WriteTextFileAtomic(path, out.dump(2));
	}

	AutoProfileConfig ProfileAutoSwitcher::GetConfigCopy() const
	{
		std::scoped_lock lk(mutex_);
		return config_;
	}

	void ProfileAutoSwitcher::SetConfig(const AutoProfileConfig& a_cfg)
	{
		{
			std::scoped_lock lk(mutex_);
			config_ = a_cfg;
			config_.debounceSeconds = std::clamp(config_.debounceSeconds, 0.2f, 5.0f);
		}
		Save();
	}

	void ProfileAutoSwitcher::OnPreLoadGame()
	{
		std::scoped_lock lk(mutex_);
		activeCharacterName_.clear();
		pendingCharacterApply_ = false;
		candidateStableSec_ = 0.0f;
		appliedBuild_ = CombatBuildSlot::Count;
	}

	void ProfileAutoSwitcher::OnCharacterLoaded()
	{
		std::scoped_lock lk(mutex_);
		pendingCharacterApply_ = true;
		candidateStableSec_ = 0.0f;
		appliedBuild_ = CombatBuildSlot::Count;
	}

	CombatBuildSlot ProfileAutoSwitcher::DetectBuild(RE::PlayerCharacter* a_player, const HudTelemetrySnapshot& a_snap)
	{
		if (a_player) {
			if (const auto* race = a_player->GetRace(); race) {
				const char* edid = race->GetFormEditorID();
				const std::string_view sv = edid ? edid : "";
				if (FormUtils::IContains(sv, "VampireBeast") ||
					FormUtils::IContains(sv, "Werewolf") ||
					FormUtils::IContains(sv, "VampireLord")) {
					return CombatBuildSlot::Beastform;
				}
			}
		}
		if (a_snap.isSneaking) {
			return CombatBuildSlot::Stealth;
		}
		if (a_snap.rightHand.valid &&
			(a_snap.rightHand.categoryTag == "Bow" || a_snap.rightHand.categoryTag == "Crossbow")) {
			return CombatBuildSlot::Archer;
		}
		if (a_snap.rightHand.isSpell || a_snap.leftHand.isSpell ||
			a_snap.rightHand.categoryTag == "Staff" || a_snap.leftHand.categoryTag == "Staff") {
			if (a_snap.isWeaponDrawn || a_snap.isInCombat) {
				return CombatBuildSlot::Mage;
			}
		}
		if (a_snap.isWeaponDrawn || a_snap.isInCombat) {
			return CombatBuildSlot::Melee;
		}
		return CombatBuildSlot::Exploration;
	}

	void ProfileAutoSwitcher::UpdateOnMainThread(float a_dt, const HudTelemetrySnapshot& a_snap, bool a_editorOpen)
	{
		if (!a_snap.inGame) return;

		std::string charPresetToLoad;
		std::string buildPresetToLoad;

		// what the game is asked, without the lock; what is made of it, under it
		bool wantName = false;
		{
			std::scoped_lock lk(mutex_);
			wantName = activeCharacterName_.empty() || pendingCharacterApply_;
		}
		CombatBuildSlot currentBuild{};
		std::string     name;
		bool            havePlayer = false;
		const bool ok = Utils::SafeStage("ProfileAutoSwitcher.Tick", 0, [&]() {
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) return;
			currentBuild = DetectBuild(player, a_snap);
			if (wantName) {
				name = FormUtils::GetDisplayName(player);
				if (name.empty() && player->GetDisplayFullName()) name = player->GetDisplayFullName();
			}
			havePlayer = true;
		});
		if (ok && havePlayer) {
			detectedBuild_.store(currentBuild, std::memory_order_release);

			std::scoped_lock lk(mutex_);
			if (wantName) {
				if (!name.empty() && !name.starts_with('<')) {
					activeCharacterName_ = name;
					if (pendingCharacterApply_) {
						pendingCharacterApply_ = false;
						if (config_.enableCharacterBinding) {
							if (const auto it = config_.characterPresets.find(activeCharacterName_);
								it != config_.characterPresets.end() && !it->second.empty()) {
								charPresetToLoad = it->second;
							}
						}
					}
				}
			}

			if (config_.enableBuildAutoSwitch && !a_editorOpen && !a_snap.isPaused) {
				if (currentBuild != candidateBuild_) {
					candidateBuild_ = currentBuild;
					candidateStableSec_ = 0.0f;
				} else {
					candidateStableSec_ += a_dt;
					if (candidateStableSec_ >= config_.debounceSeconds && appliedBuild_ != candidateBuild_) {
						appliedBuild_ = candidateBuild_;
						const auto& mapped = config_.buildPresets[static_cast<std::size_t>(candidateBuild_)];
						if (!mapped.empty()) {
							buildPresetToLoad = mapped;
						}
					}
				}
			}
		}

		auto* engine = HUD::HudLayoutEngine::GetSingleton();
		const std::string curPresetName = engine->GetPublished() ? engine->GetPublished()->preset.name : std::string{};
		std::string       msg;

		if (!charPresetToLoad.empty() && !FormUtils::IEquals(charPresetToLoad, curPresetName)) {
			if (engine->LoadPreset(charPresetToLoad, msg)) {
				logger::info("[ProfileAutoSwitcher] Auto-loaded character preset '{}'.", charPresetToLoad);
			}
		} else if (!buildPresetToLoad.empty() && !FormUtils::IEquals(buildPresetToLoad, curPresetName)) {
			if (engine->LoadPreset(buildPresetToLoad, msg)) {
				logger::info("[ProfileAutoSwitcher] Auto-switched preset -> '{}' ({}).",
					buildPresetToLoad, CombatBuildSlotName(candidateBuild_));
			}
		}
	}

	bool ProfileAutoSwitcher::BindCurrentPresetToCharacter(std::string& a_outMsg)
	{
		const auto pub = HUD::HudLayoutEngine::GetSingleton()->GetPublished();
		if (!pub || pub->preset.name.empty()) {
			a_outMsg = "No active preset.";
			return false;
		}
		std::string charName = GetActiveCharacterName();
		if (charName.empty()) {
			if (auto* player = RE::PlayerCharacter::GetSingleton(); player) {
				charName = FormUtils::GetDisplayName(player);
			}
		}
		if (charName.empty()) {
			a_outMsg = "Load a save game first to identify character.";
			return false;
		}

		{
			std::scoped_lock lk(mutex_);
			activeCharacterName_ = charName;
			config_.characterPresets[charName] = pub->preset.name;
		}
		Save();
		a_outMsg = std::format("Bound '{}' -> character '{}'.", pub->preset.name, charName);
		return true;
	}

	bool ProfileAutoSwitcher::UnbindCurrentCharacter(std::string& a_outMsg)
	{
		const std::string charName = GetActiveCharacterName();
		if (charName.empty()) {
			a_outMsg = "No active character loaded.";
			return false;
		}
		bool erased = false;
		{
			std::scoped_lock lk(mutex_);
			erased = config_.characterPresets.erase(charName) > 0;
		}
		if (erased) {
			Save();
			a_outMsg = std::format("Removed binding for '{}'.", charName);
			return true;
		}
		a_outMsg = std::format("Character '{}' has no custom binding.", charName);
		return false;
	}

	void ProfileAutoSwitcher::RenamePreset(const std::string& a_from, const std::string& a_to)
	{
		bool changed = false;
		{
			std::scoped_lock lk(mutex_);
			if (const auto it = config_.characterPresets.find(activeCharacterName_); it != config_.characterPresets.end() && FormUtils::IEquals(it->second, a_from)) {
				it->second = a_to;
				changed = true;
			}
			for (auto& b : config_.buildPresets) {
				if (b.empty() || !FormUtils::IEquals(b, a_from)) continue;
				b = a_to;
				changed = true;
			}
		}
		if (changed) Save();
	}

	std::string ProfileAutoSwitcher::GetActiveCharacterName() const
	{
		std::scoped_lock lk(mutex_);
		return activeCharacterName_;
	}
}

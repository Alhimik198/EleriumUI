#pragma once

#include "HUD/TextureManager.h"

namespace Elerium::HUD
{
	enum class IconId : std::uint16_t
	{
		None = 0,
		Health,
		Magicka,
		Stamina,
		Sword,
		Dagger,
		Axe,
		Mace,
		Greatsword,
		Battleaxe,
		Bow,
		Crossbow,
		Staff,
		Fist,
		Shield,
		Torch,
		Ammo,
		MagicFire,
		MagicFrost,
		MagicShock,
		MagicRestore,
		MagicAlter,
		MagicConjur,
		MagicIllus,
		MagicWard,
		Shout,
		Power,
		Potion,
		Poison,
		Food,
		Armor,
		Gold,
		CarryWeight,
		Clock,
		StealthEye,
		BossSkull,
		Oxygen,
		Hunger,
		Cold,
		Fatigue,
		Thirst,
		Warmth,
		BuffUp,
		DebuffDown,
		XpStar,
		LootBag,
		Companion,
		Summon,
		COUNT
	};

	const char* IconKey(IconId a_id) noexcept;
	ImVec4      DefaultIconTint(IconId a_id) noexcept;
	IconId      ClassifyFormIcon(const RE::TESForm* a_form);
	IconId      ClassifyEffectIcon(const RE::EffectSetting* a_eff);
	// plugins (EleriumAPI v2): an icon for a magic effect, ahead of every other rule
	void        SetRuntimeEffectIcon(RE::FormID a_effect, IconId a_icon);
	IconId      IconFromKeyName(std::string_view a_key);

	class IconRenderer
	{
	public:
		static IconRenderer* GetSingleton();

		void DrawIcon(
			ImDrawList*      a_dl,
			IconId           a_id,
			ImVec2           a_min,
			ImVec2           a_max,
			ImU32            a_tint,
			float            a_alpha = 1.0f,
			std::string_view a_customPath = {},
			RE::FormID       a_formId = 0,
			std::string_view a_pluginName = {});

		// A 3D icon in a HUD square: long things lie across it, a faint light behind lifts dark steel off a dark
		// plate, one that has just been made fades in. False: there is none, draw the picture. An icon on its way
		// leaves the square empty for a few seconds at most.
		bool DrawSprite(ImDrawList* a_dl, const std::string& a_key, ImVec2 a_min, ImVec2 a_max, float a_alpha, bool a_lightPlate);

		void ResetCache();

	private:
		IconRenderer() = default;

		struct CachedIconLookup
		{
			CachedTexture tex{};
			std::uint64_t revision{ 0 };
			bool          checked{ false };
		};

		CachedTexture ResolveCategoryTexture(IconId a_id, std::uint64_t a_rev);
		CachedTexture ResolveFormTexture(RE::FormID a_formId, std::string_view a_pluginName, std::uint64_t a_rev);

		mutable std::mutex                                              mutex_;
		std::array<CachedIconLookup, static_cast<std::size_t>(IconId::COUNT)> categoryCache_{};
		std::unordered_map<std::string, CachedIconLookup>               formCache_;  // "plugin|id": local ids repeat across plugins (ESL)
	};
}

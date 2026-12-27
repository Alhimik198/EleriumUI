#pragma once

#include "HUD/HudTypes.h"

namespace Elerium::HUD
{
	struct SkinPack
	{
		std::string name{ "EleriumObsidian" };
		std::string author{ "Elerium UI" };
		std::string description;

		BarShape    barShape{ BarShape::Skewed };
		float       rounding{ 4.0f };
		float       skewDeg{ -14.0f };
		float       borderThickness{ 1.2f };
		int         segments{ 10 };
		bool        showTextShadow{ true };
		float       sliceMargin{ 0.0f };

		std::string bgTexturePath;
		std::string frameTexturePath;

		GradientMode gradient{ GradientMode::Axis };
		bool         gloss{ false };
		bool         sheen{ false };
		bool         glow{ false };
		bool         leadingEdge{ false };
		bool         ticks{ false };
		// optional middle colours for GradientMode::ThreeStop (alpha 0 = automatic)
		ImVec4 healthMid{ 0, 0, 0, 0 };
		ImVec4 magickaMid{ 0, 0, 0, 0 };
		ImVec4 staminaMid{ 0, 0, 0, 0 };

		ImVec4 healthStart{ 0.88f, 0.18f, 0.22f, 1.0f };
		ImVec4 healthEnd{ 0.58f, 0.09f, 0.14f, 1.0f };
		ImVec4 magickaStart{ 0.20f, 0.56f, 0.96f, 1.0f };
		ImVec4 magickaEnd{ 0.11f, 0.30f, 0.68f, 1.0f };
		ImVec4 staminaStart{ 0.22f, 0.82f, 0.44f, 1.0f };
		ImVec4 staminaEnd{ 0.11f, 0.52f, 0.24f, 1.0f };
		ImVec4 shoutStart{ 0.28f, 0.88f, 0.96f, 1.0f };
		ImVec4 shoutEnd{ 0.14f, 0.55f, 0.78f, 1.0f };
		ImVec4 targetStart{ 0.88f, 0.22f, 0.22f, 1.0f };
		ImVec4 targetEnd{ 0.56f, 0.10f, 0.14f, 1.0f };
		ImVec4 neutralStart{ 0.96f, 0.70f, 0.24f, 1.0f };
		ImVec4 neutralEnd{ 0.72f, 0.42f, 0.10f, 1.0f };
		ImVec4 phantomColor{ 0.98f, 0.72f, 0.30f, 0.85f };
		ImVec4 bgColor{ 0.04f, 0.05f, 0.07f, 0.78f };
		ImVec4 borderColor{ 0.30f, 0.38f, 0.48f, 0.85f };
		ImVec4 textColor{ 0.96f, 0.97f, 0.99f, 1.0f };
		// compass letters and pointer, slot squares, effects, feed, info (alpha 0 = from the frame and text)
		ImVec4 accentStart{ 0, 0, 0, 0 };
		ImVec4 accentEnd{ 0, 0, 0, 0 };
	};

	class SkinManager
	{
	public:
		static SkinManager* GetSingleton();

		void                     EnsureBuiltInSkinsExist();
		bool                     LoadSkin(std::string_view a_name, SkinPack& a_out) const;
		bool                     SaveSkinFromPreset(std::string_view a_name, const HudPreset& a_preset, std::string& a_outMsg);
		static SkinPack          SkinOf(const HudPreset& a_preset);  // the look its bars have, as a skin
		void                     ApplySkinToPreset(HudPreset& a_preset, const SkinPack& a_skin) const;
		static void              ApplySkinToWidget(HudWidgetConfig& a_w, const SkinPack& a_skin);
		std::vector<std::string> ListSkins() const;
		void                     InvalidateSkinList();

		static std::filesystem::path GetSkinsDirectory();
		static std::vector<SkinPack> BuildInSkins();

	private:
		SkinManager() = default;

		mutable std::mutex       mutex_;
		mutable std::vector<std::string> cachedList_;
		mutable bool             listValid_{ false };
	};
}

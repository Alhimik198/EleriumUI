#pragma once

// Ready-made looks: a HUD preset, its HUD skin, a window skin, an icon pack (and a compass marker set
// the preset already names) in one. Each part lives in its usual folder; Bundles/<Id>/bundle.json
// ties them (format: docs/TASK_BUNDLES.md, section 2.1). Applying one loads them all at once.

namespace Elerium::UI
{
	struct BundleInfo
	{
		std::string              id;
		std::string              nameEn, nameRu, descEn, descRu;
		std::string              author;
		std::vector<std::string> tags;
		std::string              hudPreset, hudSkin, menuSkin, iconPack, compassSet;
		std::string              preview;  // a path for TextureManager ("" = none)
		std::vector<std::string> missing;  // parts that are not there (shown, the bundle still applies the rest)
	};

	class BundleManager
	{
	public:
		static BundleManager* GetSingleton();

		void                           Preload();  // the lists of Studio read in the background, once, at start
		const std::vector<BundleInfo>& List(bool a_rescan = false);
		bool                           Apply(const BundleInfo& a_b, std::string& a_msg);
		std::string                    Current();  // the last one applied, while its preset (or a copy of it) and window skin are in use; else empty
		static std::vector<std::string> IconPacks();       // folders under IconPacks/
		static void                     SetIconPack(std::string_view a_pack);  // "" = Icons/ as it is
		void                            DrawTiles();       // the simple mode: a picture and a name each, a click applies
		void                            DrawPanel();       // Studio: the list, apply, the icon pack

	private:
		BundleManager() = default;
		struct Found
		{
			std::vector<BundleInfo>  bundles;
			std::vector<std::string> packs;
		};
		static Found            Read();
		std::future<Found>      reading_;
		std::vector<BundleInfo> list_;
		std::vector<std::string> packs_;
		bool                    scanned_{ false };
		std::string             msg_;
	};
}

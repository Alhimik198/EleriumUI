#pragma once

#include "Utils/Published.h"

// What the player knows (spells, shouts, powers, abilities) and what is on them right now
// (active effects), for the Elerium magic page. Built on the game thread (InventoryMenu::AdvanceMovie)
// and read by the window in the same frame loop. Equipping goes through the game's own equip manager.

#include "HUD/IconRenderer.h"

namespace Elerium::Game
{
	enum class MagicCat : std::uint8_t
	{
		All = 0,
		Favorites,
		Destruction,
		Restoration,
		Alteration,
		Illusion,
		Conjuration,
		OtherSpells,
		Powers,
		Shouts,
		Abilities,
		Effects,  // active effects (a page of its own)
		COUNT
	};

	struct MagicEntry
	{
		RE::FormID    formId{ 0 };
		RE::TESForm*  form{ nullptr };  // SpellItem or TESShout
		RE::TESBoundObject* art{ nullptr };  // the hand art the vanilla menu shows (a 3D icon), may be none
		std::string   name;
		MagicCat      cat{ MagicCat::OtherSpells };
		HUD::IconId   icon{ HUD::IconId::None };
		int           level{ 0 };       // minimum skill of the costliest effect (Novice 0 ... Master 100)
		float         cost{ 0.0f };     // magicka, with the caster's perks
		float         castTime{ 0.0f };
		bool          concentration{ false };
		bool          twoHanded{ false };
		bool          hostile{ false };
		const char*   delivery{ "" };
		std::string   description;
		bool          favorite{ false };
		bool          eqLeft{ false };
		bool          eqRight{ false };
		bool          eqVoice{ false };
		// shouts
		int           wordsKnown{ 0 };
		std::string   words[3];
		bool          wordKnown[3]{ false, false, false };
		float         recharge[3]{ 0, 0, 0 };
	};

	struct ActiveEffectRow
	{
		std::string name;
		std::string source;
		std::string description;
		HUD::IconId icon{ HUD::IconId::None };
		RE::FormID  localId{ 0 };   // the effect, for a picture of its own (Icons/form_<plugin>_<id>.png)
		std::string plugin;
		float       remaining{ -1.0f };  // < 0: lasts while the source does (worn, ability)
		std::string timerText;           // a survival need's next stage (SurvivalNeeds), for a constant effect
		float       duration{ 0.0f };
		float       magnitude{ 0.0f };
		bool        detrimental{ false };
	};

	struct MagicSnapshot
	{
		std::vector<MagicEntry>      entries;
		std::vector<ActiveEffectRow> effects;
		int                          counts[static_cast<int>(MagicCat::COUNT)]{};
		float                        magicka{ 0 }, magickaMax{ 1 };
		float                        shoutCooldown{ 0.0f };
		std::uint64_t                version{ 0 };
	};

	class MagicModel
	{
	public:
		static MagicModel* GetSingleton();

		// game thread
		void Refresh(bool a_force);
		const MagicSnapshot& Get() const { return snapPub_.Get(); }  // render thread: this frame's pinned one
		void                 PinForRender() { snapPub_.Pin(); }

		// queued to the game thread; a_hand: 0 left, 1 right, 2 both (two-handed spells use both anyway)
		void RequestEquip(RE::FormID a_id, int a_hand);
		void RequestUnequip(RE::FormID a_id, int a_hand = -1);  // -1: from wherever it is; 0 / 1: only the left / right hand
		void RequestToggleFavorite(RE::FormID a_id);

		static const char* CategoryName(MagicCat a_cat);
		static const char* LevelName(int a_level);
		// a spell's school, level, magicka (for a_caster), cast time, delivery and text: the magic page and a spell tome's tooltip
		static void        DescribeSpell(RE::SpellItem* a_sp, RE::PlayerCharacter* a_caster, MagicEntry& a_e);

	private:
		MagicModel() = default;
		void DoEquip(RE::FormID a_id, int a_hand);
		void DoUnequip(RE::FormID a_id, int a_hand);

		Utils::Published<MagicSnapshot> snapPub_;  // never changed in place: see Utils/Published.h
		float         timer_{ 0.0f };
		std::uint64_t lastBuild_{ 0 };
	};
}

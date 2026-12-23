#pragma once

#include "HUD/HudTypes.h"

namespace Elerium::Game
{
	enum class CompassMarkerKind : std::uint8_t
	{
		QuestMain = 0,
		QuestMisc,
		QuestDoor,
		CustomWaypoint,
		EnemyBoss,
		EnemyHostile,
		LocationDiscovered,
		LocationUndiscovered
	};

	struct CompassMarker
	{
		CompassMarkerKind kind{ CompassMarkerKind::LocationDiscovered };
		std::uint16_t     mapMarkerType{ 0 };
		std::string       label;
		std::string       questName;
		float             bearingDeg{ 0.0f };
		float             relAngleDeg{ 0.0f };
		float             distanceMeters{ 0.0f };
		float             deltaZ{ 0.0f };
		bool              isDoor{ false };
		bool              discovered{ true };
		std::uint8_t      apiIcon{ 0 };               // a plugin's marker (EleriumAPI v2): its icon
		ImVec4            apiColor{ 0, 0, 0, 0 };     // ... and colour (alpha 0: the kind's own)
	};

	struct CompassSnapshot
	{
		float                      headingDeg{ 0.0f };
		std::vector<CompassMarker> markers;
		bool                       hasFocus{ false };
		std::string                focusedTitle;
		std::string                focusedSubtitle;
		float                      focusedDistMeters{ 0.0f };
		CompassMarkerKind          focusedKind{ CompassMarkerKind::QuestMain };
	};

	class CompassTracker
	{
	public:
		static CompassTracker* GetSingleton();

		void ResetOnLoad();

		void UpdateOnMainThread(
			const HUD::CompassOptions& a_opts,
			bool                       a_inGame,
			bool                       a_needsCompass);

		CompassSnapshot        GetSnapshotCopy() const;
		static CompassSnapshot BuildPreviewSnapshot(float a_headingDeg);

	private:
		CompassTracker() = default;

		struct CachedStaticTarget
		{
			CompassMarkerKind kind{ CompassMarkerKind::LocationDiscovered };
			std::uint16_t     mapMarkerType{ 0 };
			RE::ObjectRefHandle refHandle{};
			RE::NiPoint3      worldPos{};
			std::string       label;
			std::string       questName;
			bool              isDoor{ false };
			bool              discovered{ true };
		};

		void RebuildStaticTargets(
			RE::PlayerCharacter*       a_player,
			const HUD::CompassOptions& a_opts);

		mutable std::mutex              mutex_;
		CompassSnapshot                 snapshot_{};
		std::vector<CachedStaticTarget> cachedStatic_;
		std::uint64_t                   tickCounter_{ 0 };
		bool                            forceRescan_{ true };
	};
}

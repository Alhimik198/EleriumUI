#pragma once

// What the game announces across the screen: quests and their objectives, skills, words of power, places found.
// The texts are the game's own, taken from its queue (HUDNotifications) at the moment it shows one, so they come
// in its order and with its objectives gathered. Shown by the event widget, one after another.

namespace Elerium::Game
{
	struct GameEvent
	{
		enum class Kind : int
		{
			Quest = 0,  // begun, completed, failed, and objectives
			Skill,
			Word,       // a word of power, a dragon soul
			Place
		};
		Kind                                             kind{ Kind::Quest };
		std::string                                      title, status;
		std::vector<std::pair<std::string, std::string>> lines;  // an objective, what became of it
		float                                            pct{ -1.0f };  // a skill: how far to the next level; < 0: none
		bool                                             levelUp{ false };
		float                                            ageSec{ 0.0f };
		float                                            lifeSec{ 4.0f };
	};

	class GameEvents
	{
	public:
		static GameEvents* GetSingleton();

		void Install();  // kDataLoaded
		void Push(GameEvent a_event);
		// the one on the screen now, a_dt older; those whose kind is not in a_kinds (bits) are passed over
		std::optional<GameEvent> Current(float a_dt, unsigned a_kinds, float a_seconds);
		std::size_t              Waiting() const;
		void                     Clear();

	private:
		GameEvents() = default;
		mutable std::mutex    lock_;
		std::deque<GameEvent> queue_;
	};
}

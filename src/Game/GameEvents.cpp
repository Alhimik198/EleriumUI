#include "Game/GameEvents.h"
#include "Game/VanillaHudSuppressor.h"
#include "HUD/HudLayoutEngine.h"
#include "Utils/FormUtils.h"
#include "Utils/SafeStage.h"

namespace Elerium::Game
{
	namespace
	{
		using Entry = RE::HUDNotifications::Notification;

		// an objective of an entry: two strings side by side (CommonLib has the array as one of plain names)
		struct Objective
		{
			RE::BSString text;
			RE::BSString status;
		};
		static_assert(sizeof(Objective) == 0x20);

		std::string Str(const RE::BSString& a_s) { return a_s.c_str() ? FormUtils::Trim(a_s.c_str()) : std::string{}; }

		struct Held
		{
			const char* key{ nullptr };  // the entry's own text buffer: it stays the same while the array moves
			GameEvent   event;
			int         type{ 0 };
		};

		std::optional<GameEvent::Kind> KindOf(int a_type)
		{
			using T = RE::HUD_MESSAGE_TYPE;
			switch (static_cast<T>(a_type)) {
			case T::kQuestStarted:
			case T::kQuestComplete:
			case T::kQuestFailed:
			case T::kObjectiveStarted:
			case T::kObjectiveComplete:
			case T::kObjectiveFailed: return GameEvent::Kind::Quest;
			case T::kSkillIncrease: return GameEvent::Kind::Skill;
			case T::kWordOfPowerLearned:
			case T::kDragonSoulAbsorbed: return GameEvent::Kind::Word;
			case T::kLocationDiscovery: return GameEvent::Kind::Place;
			default: return std::nullopt;
			}
		}

		Held Read(const Entry& a_e)
		{
			Held h;
			h.key = a_e.text.c_str();
			h.type = static_cast<int>(a_e.type.get());
			const auto kind = KindOf(h.type);
			if (!kind) return h;
			auto& ev = h.event;
			ev.kind = *kind;
			ev.title = Str(a_e.text);
			ev.status = Str(a_e.status);
			const auto* list = reinterpret_cast<const RE::BSTArray<Objective>*>(&a_e.objectives);
			for (std::uint32_t i = 0; i < std::min<std::uint32_t>(list->size(), 12); ++i) {
				if (auto text = Str((*list)[i].text); !text.empty()) ev.lines.emplace_back(std::move(text), Str((*list)[i].status));
			}
			return h;
		}

		bool Wanted()
		{
			const auto pub = HUD::HudLayoutEngine::GetSingleton()->GetPublished();
			return pub && std::ranges::any_of(pub->preset.widgets, [](const HUD::HudWidgetConfig& w) { return w.enabled && w.kind == HUD::WidgetKind::EventBanner; });
		}

		struct UpdateHook
		{
			static void thunk(RE::HUDNotifications* a_this)
			{
				std::vector<Held> before;
				if (a_this && !a_this->queue.empty() && Wanted()) {
					Utils::SafeStage("GameEvents.Read", 0, [&]() {
						for (const auto& e : a_this->queue) {
							if (before.size() < 16) before.push_back(Read(e));
						}
					});
				}
				const auto had = before.empty() ? 0u : a_this->queue.size();
				orig(a_this);
				if (before.empty() || a_this->queue.size() >= had) return;
				VanillaHudSuppressor::GetSingleton()->HideAgain();  // the movie has just brought its clips up
				// the one that is gone from the queue has just been shown
				for (auto& h : before) {
					if (std::ranges::any_of(a_this->queue, [&](const Entry& e) { return e.text.c_str() == h.key; })) continue;
					logger::info("[Events] shown by the game: type {}, '{}' / '{}', {} objective(s).", h.type, h.event.title, h.event.status, h.event.lines.size());
					if (h.event.title.empty() && h.event.lines.empty()) return;
					if (h.event.kind == GameEvent::Kind::Skill) {
						if (auto* p = RE::PlayerCharacter::GetSingleton()) {
							if (const auto* s = p->GetInfoRuntimeData().skills; s && s->data && s->data->levelThreshold > 0.0f) {
								h.event.pct = std::clamp(s->data->xp / s->data->levelThreshold, 0.0f, 1.0f);
								h.event.levelUp = s->data->xp >= s->data->levelThreshold;
							}
						}
					}
					GameEvents::GetSingleton()->Push(std::move(h.event));
					return;
				}
			}
			static inline REL::Relocation<decltype(thunk)> orig;
		};
	}

	GameEvents* GameEvents::GetSingleton()
	{
		static GameEvents instance;
		return &instance;
	}

	void GameEvents::Install()
	{
		if (REL::Module::IsVR()) return;
		static bool s_done = false;
		if (std::exchange(s_done, true)) return;
		REL::Relocation<std::uintptr_t> vt{ RE::HUDNotifications::VTABLE[0] };
		UpdateHook::orig = vt.write_vfunc(0x1, UpdateHook::thunk);
		logger::info("[Events] the game's announcements are listened to.");
	}

	void GameEvents::Push(GameEvent a_event)
	{
		// time to read it
		std::size_t chars = a_event.title.size();
		for (const auto& l : a_event.lines) chars += l.first.size();
		a_event.lifeSec = std::clamp(3.0f + static_cast<float>(chars) * 0.02f + static_cast<float>(a_event.lines.size()) * 0.6f, 3.5f, 9.0f);
		a_event.ageSec = 0.0f;
		std::scoped_lock lk(lock_);
		if (queue_.size() < 16) queue_.push_back(std::move(a_event));
	}

	std::optional<GameEvent> GameEvents::Current(float a_dt, unsigned a_kinds, float a_seconds)
	{
		std::scoped_lock lk(lock_);
		while (!queue_.empty()) {
			auto& e = queue_.front();
			if (!(a_kinds & (1u << static_cast<int>(e.kind)))) {
				queue_.pop_front();
				continue;
			}
			if (a_seconds > 0.0f) e.lifeSec = a_seconds;
			// others are waiting: a little quicker, but never before it can be read
			e.ageSec += a_dt * (queue_.size() > 3 ? 1.6f : 1.0f);
			if (e.ageSec < e.lifeSec) return e;
			queue_.pop_front();
		}
		return std::nullopt;
	}

	std::size_t GameEvents::Waiting() const
	{
		std::scoped_lock lk(lock_);
		return queue_.size();
	}

	void GameEvents::Clear()
	{
		std::scoped_lock lk(lock_);
		queue_.clear();
	}
}

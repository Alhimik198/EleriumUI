#pragma once

namespace Elerium::Core
{
	class SessionManager
	{
	public:
		static SessionManager* GetSingleton();

		void OpenEditor();
		void CloseEditor();
		void ToggleEditor();
		void ToggleHudMaster();

		void SetGamePaused(bool a_paused);
		bool IsGamePaused() const { return pausedAtomic_.load(std::memory_order_acquire); }

		void OnPreLoadGame();
		void OnPostLoadGame();
		void OnNewGame();

		void        SetStatusToast(std::string a_msg);
		std::string GetStatusToast() const;

	private:
		SessionManager() = default;

		mutable std::mutex                    mutex_;
		bool                                  pausedByUs_{ false };
		bool                                  prevFreezeTime_{ false };
		std::atomic<bool>                     pausedAtomic_{ false };
		std::string                           statusToast_;
		std::chrono::steady_clock::time_point toastExpiresAt_{};
	};
}

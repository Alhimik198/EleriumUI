#pragma once

// Which thread runs what: written once per tag and session, for diagnosing (the overlay, the menu's
// callbacks and the queued tasks are assumed to share the game's main thread - this shows whether
// they do, on this setup).

namespace Elerium::Utils
{
	inline std::atomic<std::uint32_t>& MainThreadId() noexcept
	{
		static std::atomic<std::uint32_t> id{ 0 };
		return id;
	}

	inline void LogThreadOnce(const char* a_tag)
	{
		static auto* mtx = new std::mutex;
		static auto* seen = new std::unordered_set<std::string>;
		std::scoped_lock lk(*mtx);
		if (!seen->insert(a_tag).second) return;
		const std::uint32_t self = ::GetCurrentThreadId();
		logger::info("[Threads] {} runs on thread {} ({}).", a_tag, self,
			self == MainThreadId().load() ? "the main thread" : std::format("main thread is {}", MainThreadId().load()));
	}
}

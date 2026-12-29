#include "Core/MainTask.h"
#include "Utils/ThreadLog.h"
#include "Core/PerfMonitor.h"

namespace Elerium::Core
{
	void QueueMainTask(std::function<void()> a_fn, std::source_location a_loc)
	{
		if (!a_fn) {
			return;
		}
		auto* tasks = SKSE::GetTaskInterface();
		if (!tasks) {
			return;
		}
		const char*         file = a_loc.file_name();
		const std::uint32_t line = a_loc.line();
		tasks->AddTask([fn = std::move(a_fn), file, line]() {
			Utils::LogThreadOnce("a queued main task");
			const auto t0 = std::chrono::steady_clock::now();
			try {
				fn();
			} catch (const std::exception& e) {
				logger::error("[MainTask] {}:{} threw: {}", file, line, e.what());
			} catch (...) {
				logger::error("[MainTask] {}:{} threw an unknown exception", file, line);
			}
			const auto us = static_cast<std::uint64_t>(
				std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
			PerfMonitor::GetSingleton()->RecordMainTask(us);
			if (us > 4000) {
				static std::atomic<std::int64_t> s_last{ 0 };
				const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
				if (nowMs - s_last.load(std::memory_order_relaxed) > 2000) {
					s_last.store(nowMs, std::memory_order_relaxed);
					logger::warn("[Perf] slow game-thread task {:.1f} ms ({}:{}).", us / 1000.0, file, line);
				}
			}
		});
	}

	void QueueUiTask(std::function<void()> a_fn, std::source_location a_loc)
	{
		auto* tasks = SKSE::GetTaskInterface();
		if (!a_fn || !tasks) return;
		tasks->AddUITask([fn = std::move(a_fn), file = a_loc.file_name(), line = a_loc.line()]() {
			// the main thread while the game loads, a worker of its own while it is played: each is told once
			static std::atomic<std::uint32_t> s_last{ 0 };
			if (const std::uint32_t id = ::GetCurrentThreadId(); s_last.exchange(id, std::memory_order_relaxed) != id) {
				Utils::LogThreadOnce(id == Utils::MainThreadId().load() ? "a task for the menus' movies (loading)" : "a task for the menus' movies (in play)");
			}
			try {
				fn();
			} catch (const std::exception& e) {
				logger::error("[UiTask] {}:{} threw: {}", file, line, e.what());
			} catch (...) {
				logger::error("[UiTask] {}:{} threw an unknown exception", file, line);
			}
		});
	}
}

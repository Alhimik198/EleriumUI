#include "Core/MainTask.h"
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
		});
	}
}

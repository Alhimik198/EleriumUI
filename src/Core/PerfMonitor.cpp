#include "Core/PerfMonitor.h"

namespace Elerium::Core
{
	PerfMonitor* PerfMonitor::GetSingleton()
	{
		static PerfMonitor instance;
		return &instance;
	}

	std::int64_t PerfMonitor::NowUs() noexcept
	{
		return std::chrono::duration_cast<std::chrono::microseconds>(
			std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	void PerfMonitor::MaybeRollWindow(std::int64_t a_nowMs) noexcept
	{
		const auto prev = lastRollMs_.load(std::memory_order_relaxed);
		if (prev == 0) {
			std::int64_t zero = 0;
			lastRollMs_.compare_exchange_strong(zero, a_nowMs, std::memory_order_acq_rel);
			return;
		}
		if (a_nowMs - prev >= 1000) {
			std::int64_t expected = prev;
			if (lastRollMs_.compare_exchange_strong(expected, a_nowMs, std::memory_order_acq_rel)) {
				mainTaskUsPerSec_.store(taskUsAcc_.exchange(0, std::memory_order_relaxed), std::memory_order_release);
			}
		}
	}

	void PerfMonitor::OnFrameTick() noexcept
	{
		const auto now = NowUs();
		const auto prev = lastFrameUs_.exchange(now, std::memory_order_acq_rel);
		if (prev > 0 && now > prev) {
			const auto dt = static_cast<std::uint64_t>(now - prev);
			if (dt >= 500 && dt <= 1'000'000) {
				const auto oldEma = frameIntervalEmaUs_.load(std::memory_order_relaxed);
				const auto ema = (oldEma == 0) ? dt : ((oldEma * 7 + dt) / 8);
				frameIntervalEmaUs_.store(ema, std::memory_order_release);
				const float fps = ema > 0 ? (1'000'000.0f / static_cast<float>(ema)) : 0.0f;
				lastFpsBits_.store(std::bit_cast<std::uint32_t>(fps), std::memory_order_release);
			}
		}
		MaybeRollWindow(now / 1000);
	}

	void PerfMonitor::RecordEndFrame(std::uint64_t a_totalUs, std::uint64_t a_dx11Us, int a_vtxCount, int a_drawCmdCount) noexcept
	{
		endFrameUs_.store(a_totalUs, std::memory_order_release);
		dx11DrawUs_.store(a_dx11Us, std::memory_order_release);
		lastVtxCount_.store(a_vtxCount, std::memory_order_release);
		lastDrawCmdCount_.store(a_drawCmdCount, std::memory_order_release);
	}

	void PerfMonitor::RecordStageTimings(
		std::uint64_t a_telemetryUs,
		std::uint64_t a_worldHudUs,
		std::uint64_t a_canvasHudUs,
		std::uint64_t a_editorUs,
		int           a_worldBars,
		int           a_damagePopups) noexcept
	{
		telemetryUs_.store(a_telemetryUs, std::memory_order_release);
		worldHudUs_.store(a_worldHudUs, std::memory_order_release);
		canvasHudUs_.store(a_canvasHudUs, std::memory_order_release);
		editorUs_.store(a_editorUs, std::memory_order_release);
		activeWorldBars_.store(a_worldBars, std::memory_order_release);
		activeDamagePopups_.store(a_damagePopups, std::memory_order_release);
	}

	void PerfMonitor::RecordSlow(std::uint64_t a_us, const std::function<std::string()>& a_where)
	{
		std::scoped_lock lk(slowLock_);
		++slow_.count;
		auto&                 w = slow_.worst;
		constexpr std::size_t kKept = 6;
		if (w.size() == kKept && a_us <= w.back().us) return;
		const std::time_t t = std::time(nullptr);
		std::tm           tm{};
		localtime_s(&tm, &t);
		Slow::Frame f{ a_us, std::format("{:02}:{:02}:{:02}", tm.tm_hour, tm.tm_min, tm.tm_sec), a_where() };
		w.insert(std::ranges::find_if(w, [&](const Slow::Frame& o) { return o.us < a_us; }), std::move(f));
		if (w.size() > kKept) w.pop_back();
	}

	PerfMonitor::Slow PerfMonitor::GetSlow() const
	{
		std::scoped_lock lk(slowLock_);
		return slow_;
	}

	void PerfMonitor::RecordMainTask(std::uint64_t a_us) noexcept
	{
		taskUsAcc_.fetch_add(a_us, std::memory_order_relaxed);
	}

	float PerfMonitor::GetMeasuredFps() const noexcept
	{
		return std::bit_cast<float>(lastFpsBits_.load(std::memory_order_acquire));
	}

	PerfSnapshot PerfMonitor::GetSnapshot() const noexcept
	{
		PerfSnapshot s;
		s.fps = GetMeasuredFps();
		const auto ema = frameIntervalEmaUs_.load(std::memory_order_acquire);
		s.frameTimeMs = ema > 0 ? (static_cast<float>(ema) / 1000.0f) : 0.0f;
		s.endFrameUs = endFrameUs_.load(std::memory_order_acquire);
		s.dx11DrawUs = dx11DrawUs_.load(std::memory_order_acquire);
		s.telemetryUs = telemetryUs_.load(std::memory_order_acquire);
		s.worldHudUs = worldHudUs_.load(std::memory_order_acquire);
		s.canvasHudUs = canvasHudUs_.load(std::memory_order_acquire);
		s.editorUs = editorUs_.load(std::memory_order_acquire);
		s.lastVtxCount = lastVtxCount_.load(std::memory_order_acquire);
		s.lastDrawCmdCount = lastDrawCmdCount_.load(std::memory_order_acquire);
		s.activeWorldBars = activeWorldBars_.load(std::memory_order_acquire);
		s.activeDamagePopups = activeDamagePopups_.load(std::memory_order_acquire);
		s.mainTaskUsPerSec = mainTaskUsPerSec_.load(std::memory_order_acquire);
		return s;
	}
}

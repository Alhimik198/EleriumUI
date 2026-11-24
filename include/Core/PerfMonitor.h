#pragma once

namespace Elerium::Core
{
	struct PerfSnapshot
	{
		float         fps{ 0.0f };
		float         frameTimeMs{ 0.0f };
		std::uint64_t endFrameUs{ 0 };
		std::uint64_t dx11DrawUs{ 0 };
		int           lastVtxCount{ 0 };
		std::uint64_t mainTaskUsPerSec{ 0 };
	};

	class PerfMonitor
	{
	public:
		static PerfMonitor* GetSingleton();

		void OnFrameTick() noexcept;
		void RecordEndFrame(std::uint64_t a_totalUs, std::uint64_t a_dx11Us, int a_vtxCount) noexcept;
		void RecordMainTask(std::uint64_t a_us) noexcept;

		float        GetMeasuredFps() const noexcept;
		PerfSnapshot GetSnapshot() const noexcept;

	private:
		PerfMonitor() = default;

		void MaybeRollWindow(std::int64_t a_nowMs) noexcept;
		static std::int64_t NowUs() noexcept;

		std::atomic<std::int64_t>  lastFrameUs_{ 0 };
		std::atomic<std::uint64_t> frameIntervalEmaUs_{ 0 };
		std::atomic<std::uint32_t> lastFpsBits_{ 0 };

		std::atomic<std::uint64_t> endFrameUs_{ 0 };
		std::atomic<std::uint64_t> dx11DrawUs_{ 0 };
		std::atomic<int>           lastVtxCount_{ 0 };

		std::atomic<std::int64_t>  lastRollMs_{ 0 };
		std::atomic<std::uint64_t> taskUsAcc_{ 0 };
		std::atomic<std::uint64_t> mainTaskUsPerSec_{ 0 };
	};
}

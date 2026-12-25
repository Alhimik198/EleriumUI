#pragma once

namespace Elerium::Core
{
	struct PerfSnapshot
	{
		float         fps{ 0.0f };
		float         frameTimeMs{ 0.0f };
		std::uint64_t endFrameUs{ 0 };
		std::uint64_t dx11DrawUs{ 0 };
		std::uint64_t telemetryUs{ 0 };
		std::uint64_t worldHudUs{ 0 };
		std::uint64_t canvasHudUs{ 0 };
		std::uint64_t editorUs{ 0 };
		int           lastVtxCount{ 0 };
		int           lastDrawCmdCount{ 0 };
		int           activeWorldBars{ 0 };
		int           activeDamagePopups{ 0 };
		std::uint64_t mainTaskUsPerSec{ 0 };
	};

	class PerfMonitor
	{
	public:
		static PerfMonitor* GetSingleton();

		void OnFrameTick() noexcept;
		void RecordEndFrame(std::uint64_t a_totalUs, std::uint64_t a_dx11Us, int a_vtxCount, int a_drawCmdCount = 0) noexcept;
		void RecordStageTimings(
			std::uint64_t a_telemetryUs,
			std::uint64_t a_worldHudUs,
			std::uint64_t a_canvasHudUs,
			std::uint64_t a_editorUs,
			int           a_worldBars,
			int           a_damagePopups) noexcept;
		void RecordMainTask(std::uint64_t a_us) noexcept;

		// frames in which Elerium's own work took long, since the game was started
		struct Slow
		{
			struct Frame
			{
				std::uint64_t us{ 0 };
				std::string   when, where;
			};
			int                count{ 0 };
			std::vector<Frame> worst;  // the longest few, the longest first
		};
		void RecordSlow(std::uint64_t a_us, const std::function<std::string()>& a_where);
		Slow GetSlow() const;

		float        GetMeasuredFps() const noexcept;
		PerfSnapshot GetSnapshot() const noexcept;

	private:
		PerfMonitor() = default;

		void MaybeRollWindow(std::int64_t a_nowMs) noexcept;
		static std::int64_t NowUs() noexcept;

		mutable std::mutex         slowLock_;
		Slow                       slow_;
		std::atomic<std::int64_t>  lastFrameUs_{ 0 };
		std::atomic<std::uint64_t> frameIntervalEmaUs_{ 0 };
		std::atomic<std::uint32_t> lastFpsBits_{ 0 };

		std::atomic<std::uint64_t> endFrameUs_{ 0 };
		std::atomic<std::uint64_t> dx11DrawUs_{ 0 };
		std::atomic<std::uint64_t> telemetryUs_{ 0 };
		std::atomic<std::uint64_t> worldHudUs_{ 0 };
		std::atomic<std::uint64_t> canvasHudUs_{ 0 };
		std::atomic<std::uint64_t> editorUs_{ 0 };
		std::atomic<int>           lastVtxCount_{ 0 };
		std::atomic<int>           lastDrawCmdCount_{ 0 };
		std::atomic<int>           activeWorldBars_{ 0 };
		std::atomic<int>           activeDamagePopups_{ 0 };

		std::atomic<std::int64_t>  lastRollMs_{ 0 };
		std::atomic<std::uint64_t> taskUsAcc_{ 0 };
		std::atomic<std::uint64_t> mainTaskUsPerSec_{ 0 };
	};
}

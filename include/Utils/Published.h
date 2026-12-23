#pragma once

// A snapshot one thread builds and another draws from. The writer (the UI thread, in a menu's
// AdvanceMovie) never changes a snapshot the renderer may be reading: it makes a new one and
// publishes it (Set). The render thread pins the latest at the start of its frame (Pin) and reads
// that one until the next frame, so a snapshot replaced in between stays alive while it is drawn.
// Get() hands the render thread its pinned snapshot and any other thread the latest.

namespace Elerium::Utils
{
	template <class T>
	class Published
	{
	public:
		Published() :
			live_(std::make_shared<T>()), pin_(live_) {}

		// the latest (any thread but the render one), or this frame's pinned one (the render thread)
		const T& Get() const
		{
			if (std::this_thread::get_id() == pinThread_.load(std::memory_order_acquire)) return *pin_;
			std::scoped_lock lk(mtx_);
			return *live_;  // kept alive by live_ until the next Set on the writer's own thread
		}

		// writer: publish a new snapshot (a copy of Get() changed, or a fresh one)
		void Set(T&& a_next)
		{
			auto next = std::make_shared<T>(std::move(a_next));
			std::scoped_lock lk(mtx_);
			// every snapshot handed out since the last pin stays alive until the next one: references
			// taken this frame (render thread) or this round (writer) must not dangle
			kept_.push_back(live_);
			if (kept_.size() > 16) kept_.erase(kept_.begin());  // no frame pinned for long (nothing drawn): keep a few
			live_ = std::move(next);
			if (std::this_thread::get_id() == pinThread_.load(std::memory_order_acquire)) {
				kept_.push_back(pin_);
				pin_ = live_;
			}
		}

		// render thread, once per frame before drawing: what was kept for the last frame may go now
		// (one round is kept for a writer on another thread that read just before)
		void Pin()
		{
			pinThread_.store(std::this_thread::get_id(), std::memory_order_release);
			std::scoped_lock lk(mtx_);
			if (kept_.size() > 1) kept_.erase(kept_.begin(), kept_.end() - 1);
			pin_ = live_;
		}

	private:
		mutable std::mutex             mtx_;
		std::shared_ptr<const T>       live_;
		std::vector<std::shared_ptr<const T>> kept_;
		std::shared_ptr<const T>       pin_;
		std::atomic<std::thread::id>   pinThread_{};
	};
}

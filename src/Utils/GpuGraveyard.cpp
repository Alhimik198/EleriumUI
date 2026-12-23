#include "Utils/GpuGraveyard.h"

namespace Elerium::Utils
{
	namespace
	{
		struct Grave
		{
			IUnknown*     p{ nullptr };
			std::uint64_t frame{ 0 };
		};
		// never destroyed: a late release at process exit must not touch a dead mutex
		std::mutex&         Lock() { static auto* m = new std::mutex; return *m; }
		std::vector<Grave>& Graves() { static auto* g = new std::vector<Grave>; return *g; }
		std::atomic<std::uint64_t> g_frame{ 0 };
		constexpr std::uint64_t    kFrames = 3;
	}

	void DeferRelease(IUnknown* a_p)
	{
		if (!a_p) return;
		std::scoped_lock lk(Lock());
		Graves().push_back({ a_p, g_frame.load(std::memory_order_acquire) });
	}

	void CollectGpuGarbage()
	{
		const std::uint64_t now = g_frame.fetch_add(1, std::memory_order_acq_rel) + 1;
		std::vector<IUnknown*> due;
		{
			std::scoped_lock lk(Lock());
			auto& g = Graves();
			// one pass (an erase per item was quadratic when a menu closed with hundreds of icons)
			std::erase_if(g, [&](const Grave& a_g) {
				if (now - a_g.frame < kFrames) return false;
				due.push_back(a_g.p);
				return true;
			});
		}
		for (auto* p : due) p->Release();
	}
}

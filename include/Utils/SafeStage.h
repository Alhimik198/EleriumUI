#pragma once

namespace Elerium::Utils
{
	namespace Detail
	{
		__declspec(noinline) inline bool RunWithSEH(
			const char*   a_stage,
			std::uint32_t a_formID,
			void (*a_fn)(void*),
			void* a_ctx)
		{
			__try {
				a_fn(a_ctx);
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				logger::error("[SafeStage] SEH exception 0x{:08X} in '{}' (form 0x{:08X})",
					static_cast<std::uint32_t>(::GetExceptionCode()),
					a_stage ? a_stage : "?",
					a_formID);
				return false;
			}
		}
	}

	template <typename Fn>
	bool SafeStage(const char* a_stage, std::uint32_t a_formID, Fn&& a_fn)
	{
		struct Proxy
		{
			Fn& fn;
			static void Invoke(void* a_p)
			{
				static_cast<Proxy*>(a_p)->fn();
			}
		};
		Proxy p{ a_fn };
		return Detail::RunWithSEH(a_stage, a_formID, &Proxy::Invoke, &p);
	}
}

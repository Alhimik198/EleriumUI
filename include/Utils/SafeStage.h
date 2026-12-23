#pragma once

#include <malloc.h>  // _resetstkoflw

namespace Elerium::Utils
{
	// Runs a stage that touches the game's own data (Scaleform clips, forms, 3D nodes) and survives a
	// fault in it: the stage is logged and skipped, the frame goes on.
	//
	// The code is built with /EHsc: a hardware fault caught here does not run the destructors of the
	// frames it leaves. A stage must therefore not hold a lock (or anything that must be undone) while
	// it calls into the game; take locks before or after the SafeStage call, never inside it.
	// C++ exceptions are caught by the proxy itself (with what()), so they unwind normally.
	namespace Detail
	{
		inline int Filter(unsigned long a_code) noexcept
		{
			// a C++ exception reaching here was rethrown past the proxy's catch: not ours to swallow
			return a_code == 0xE06D7363 ? EXCEPTION_CONTINUE_SEARCH : EXCEPTION_EXECUTE_HANDLER;
		}

		__declspec(noinline) inline bool RunWithSEH(
			const char*   a_stage,
			std::uint32_t a_formID,
			bool (*a_fn)(void*),
			void* a_ctx)
		{
			unsigned long code = 0;
			__try {
				return a_fn(a_ctx);
			} __except (Filter(code = ::GetExceptionCode())) {
				// the guard page is gone after a stack overflow: put it back before anything else runs
				if (code == EXCEPTION_STACK_OVERFLOW) _resetstkoflw();
			}
			logger::error("[SafeStage] SEH exception 0x{:08X} in '{}' (form 0x{:08X})", code, a_stage ? a_stage : "?", a_formID);
			return false;
		}
	}

	template <typename Fn>
	bool SafeStage(const char* a_stage, std::uint32_t a_formID, Fn&& a_fn)
	{
		struct Proxy
		{
			Fn&           fn;
			const char*   stage;
			std::uint32_t formID;
			static bool Invoke(void* a_p)
			{
				auto* self = static_cast<Proxy*>(a_p);
				try {
					self->fn();
					return true;
				} catch (const std::exception& e) {
					logger::error("[SafeStage] exception in '{}' (form 0x{:08X}): {}", self->stage ? self->stage : "?", self->formID, e.what());
				} catch (...) {
					logger::error("[SafeStage] unknown exception in '{}' (form 0x{:08X})", self->stage ? self->stage : "?", self->formID);
				}
				return false;
			}
		};
		Proxy p{ a_fn, a_stage, a_formID };
		return Detail::RunWithSEH(a_stage, a_formID, &Proxy::Invoke, &p);
	}
}

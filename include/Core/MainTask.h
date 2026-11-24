#pragma once

#include <functional>
#include <source_location>

namespace Elerium::Core
{
	void QueueMainTask(std::function<void()> a_fn, std::source_location a_loc = std::source_location::current());
}

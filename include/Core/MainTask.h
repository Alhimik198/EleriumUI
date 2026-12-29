#pragma once

#include <functional>
#include <source_location>

namespace Elerium::Core
{
	void QueueMainTask(std::function<void()> a_fn, std::source_location a_loc = std::source_location::current());

	// For what touches a menu's movie. The game advances the menus' movies on a worker thread of its own, while
	// the main thread goes on: a clip read or set from there at that moment damages the movie. This runs on
	// that same worker, right before the movies are advanced. Not the main thread: no game data to be changed here.
	void QueueUiTask(std::function<void()> a_fn, std::source_location a_loc = std::source_location::current());
}

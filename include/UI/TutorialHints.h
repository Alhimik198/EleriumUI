#pragma once

// The game's first-time hints ("Barter: items above the line belong to the merchant...") tell how its
// own menu works. Where Elerium took that menu's place the hint is wrong, and it would lie over our
// window and hold it back until dismissed: it is closed at once. Every other hint stays.

namespace Elerium::UI::TutorialHints
{
	enum class Menu : std::uint8_t
	{
		None = 0,
		Barter,
		Favorites,
		Crafting  // forge, cooking, smelter, tanning, tempering, alchemy, enchanting
	};

	void Install();              // kDataLoaded
	void Replaced(Menu a_menu);  // main thread: Elerium has just taken this menu's place (None: nothing is replaced any more)
	bool Hiding() noexcept;      // the hint now open is one being closed: our window need not step aside for it
}

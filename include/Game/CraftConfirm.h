#pragma once

// "Do you want to create this item?": the vanilla crafting menu under ours asks after every button of ours, in a
// box of the game's, though the player has just pressed "Make" and saw what comes of it. With [Inventory]
// confirm_crafting off that question - of the crafting, tempering and alchemy menus only, told by whose answer it
// waits for - is answered with its first button. Enchanting and learning from an item use up things that do not
// come back: those are asked in Elerium's own window, and only what was agreed to there is answered.

namespace Elerium::Game::CraftConfirm
{
	void Install();  // kDataLoaded
	// what the last box answered here said (alchemy tells what was made and learnt); empty after it is taken
	std::string TakeText();
}

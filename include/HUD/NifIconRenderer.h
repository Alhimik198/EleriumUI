#pragma once

// Item icons drawn by our own renderer, without the engine's item scene (Inventory3DManager). The
// item's .nif is read through the game's file system (loose files and archives), parsed with nifly and
// drawn on a Direct3D 11 device of our own (same video card as the game, nothing of the game's device
// state is touched) on a thread of our own. The picture goes to HUD::IconStore exactly like an engine
// capture (the two backdrops are made from one transparent render), so the cache, the matting, the
// brightness and the atlas are the same for both paths.
//
// Modelled on Mesh Rendering Framework by QTR-Modding / Thiago099 (GPL-3.0): the nifly loading, the
// skinned-shape posing, the material read-out and the shading follow its renderer (see THIRD_PARTY.md).
//
// Nothing here may touch a game form: what an item looks like (model path, texture swaps) is read on
// the game's thread (ItemCapture) and handed over as plain strings.

namespace Elerium::HUD::NifIconRenderer
{
	struct TextureSwap
	{
		std::string                shape;  // the 3D name the swap applies to (case-insensitive)
		std::array<std::string, 8> textures;  // TX00..TX07 of the texture set ("" = none)
	};

	struct Request
	{
		std::string              key;
		std::string              model;  // as the form has it ("Weapons\Iron\LongSword.nif")
		std::vector<TextureSwap> swaps;
		int                      iconSize{ 128 };
		float                    brightness{ 0.0f };
		bool                     save{ true };
	};

	struct Done
	{
		std::string key;
		bool        ok{ false };  // true: handed to IconStore (its Ready follows)
	};

	// kDataLoaded or later, game thread: the device, the shaders and the thread. False when the video
	// card / driver cannot do it (the engine path stays then).
	bool Start();
	bool Available() noexcept;  // started and not failed (requests made while it starts up wait for it)

	void              Submit(Request a_request);
	std::size_t       Pending() noexcept;  // submitted, not done yet
	std::vector<Done> TakeDone();
	void              ClearTextureCache();  // the "re-capture all" button: textures may have changed on disk
}

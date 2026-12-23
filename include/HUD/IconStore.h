#pragma once

// The disk side of the item icons, all of it on one background thread of its own (nothing here runs
// on the game's threads but the queueing):
//  - the cache is one pack file (ItemIcons\v4\icons.pack): PNG records appended one after another,
//    read back by offset. One file instead of thousands: no directory scan, and no file opened per icon
//    through the mod manager's virtual file system. The icons of the v3 folder are moved in once.
//  - reading: a PNG is decoded to RGBA here; the game's thread only puts the pixels into a texture.
//  - a capture: the two read-back passes (over black, over white) are matted, cropped, scaled and
//    evened out here, written to the pack, and handed back as RGBA the same way.

namespace Elerium::HUD::IconStore
{
	// what comes back to the game's thread (ItemCapture::TickAlways drains it)
	struct Ready
	{
		std::string               key;
		std::vector<std::uint8_t> rgba;  // straight (not premultiplied) RGBA8, w*h*4
		int                       w{ 0 };
		int                       h{ 0 };
		bool                      ok{ false };       // false: not on disk / undecodable / rendered empty
		bool                      captured{ false }; // from a capture (else: read from the pack)
	};

	// a capture's two passes, tightly packed rows (w*4 bytes each) in the back buffer's format
	struct CaptureData
	{
		std::string               key;
		std::vector<std::uint8_t> black;
		std::vector<std::uint8_t> white;
		int                       w{ 0 };
		int                       h{ 0 };
		DXGI_FORMAT               fmt{ DXGI_FORMAT_UNKNOWN };
		int                       iconSize{ 128 };
		float                     brightness{ 0.0f };
		bool                      save{ true };  // false: a form made at runtime (kept in memory only)
	};

	void Start();  // once (kDataLoaded): the thread, the pack's index, the move of the old folder

	bool IndexReady() noexcept;                   // the pack has been read: what is on disk is known
	std::vector<std::string> TakeNewDiskKeys();   // keys that became known to be on disk since the last call

	void RequestRead(std::string a_key);          // -> a Ready (ok = false when it is not there)
	void SubmitCapture(CaptureData a_data);       // -> a Ready (captured)
	std::vector<Ready> TakeReady(std::size_t a_max);

	void ResetAll();  // every icon on disk goes (the "re-capture all" button)

	std::size_t Backlog() noexcept;  // tasks waiting on the thread (to keep background captures from piling up)
}

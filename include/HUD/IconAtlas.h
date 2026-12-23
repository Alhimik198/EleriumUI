#pragma once

// Item icons in video memory: 2048x2048 pages cut into equal cells (one size class per page: 64, 128
// or 256 px, plus a 1 px clear border so filtering never picks up the neighbour). Every icon of a page
// is drawn from the same texture, so ImGui batches them, and memory stays bounded: a page is 16 MB and
// there are at most a few per size. The caller (ItemCapture) decides what leaves when a class is full.

namespace Elerium::HUD
{
	class IconAtlas
	{
	public:
		struct Slot
		{
			int page{ -1 };
			int cell{ -1 };
			explicit operator bool() const noexcept { return page >= 0 && cell >= 0; }
		};

		struct Placed
		{
			Slot        slot;
			ImTextureID tex{};
			ImVec2      uv0{};
			ImVec2      uv1{};
		};

		static int SizeClass(int a_w, int a_h) noexcept;  // 64, 128 or 256 (0: too large)

		// into a free cell of its class (a new page while the class has room); false: the class is full
		bool Put(const std::uint8_t* a_rgba, int a_w, int a_h, Placed& a_out);
		void Free(const Slot& a_slot);
		void Clear();  // every page goes (released a few frames later: a draw list may still use them)

		std::size_t Pages() const noexcept { return pages_.size(); }
		std::size_t Bytes() const noexcept { return pages_.size() * static_cast<std::size_t>(kPage) * kPage * 4; }

	private:
		static constexpr int kPage = 2048;

		struct Page
		{
			ID3D11Texture2D*          tex{ nullptr };
			ID3D11ShaderResourceView* srv{ nullptr };
			int                       sizeClass{ 0 };
			int                       cellPx{ 0 };
			int                       perRow{ 0 };
			std::vector<int>          freeCells;
		};

		static int MaxPages(int a_class) noexcept;
		int        NewPage(int a_class);

		std::vector<Page> pages_;
	};
}

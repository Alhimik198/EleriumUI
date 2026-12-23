#include "HUD/IconAtlas.h"
#include "Utils/GpuGraveyard.h"

namespace Elerium::HUD
{
	namespace
	{
		ID3D11Device* Device()
		{
			auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton();
			return data ? reinterpret_cast<ID3D11Device*>(data->forwarder) : nullptr;
		}

		ID3D11DeviceContext* Context()
		{
			auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton();
			return data ? reinterpret_cast<ID3D11DeviceContext*>(data->context) : nullptr;
		}
	}

	int IconAtlas::SizeClass(int a_w, int a_h) noexcept
	{
		const int m = std::max(a_w, a_h);
		if (m <= 0) return 0;
		if (m <= 64) return 64;
		if (m <= 128) return 128;
		if (m <= 256) return 256;
		return 0;
	}

	int IconAtlas::MaxPages(int a_class) noexcept
	{
		// 64 px: ~960 a page; 128 px: ~225 a page (900 icons, 64 MB); 256 px: ~49 a page
		switch (a_class) {
		case 64: return 1;
		case 128: return 4;
		case 256: return 3;
		default: return 0;
		}
	}

	int IconAtlas::NewPage(int a_class)
	{
		auto* dev = Device();
		if (!dev) return -1;
		Page p;
		p.sizeClass = a_class;
		p.cellPx = a_class + 2;
		p.perRow = kPage / p.cellPx;
		D3D11_TEXTURE2D_DESC d{};
		d.Width = kPage;
		d.Height = kPage;
		d.MipLevels = 1;
		d.ArraySize = 1;
		d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		d.SampleDesc.Count = 1;
		d.Usage = D3D11_USAGE_DEFAULT;
		d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		std::vector<std::uint8_t>    zero(static_cast<std::size_t>(kPage) * kPage * 4, 0);  // clear borders
		const D3D11_SUBRESOURCE_DATA init{ zero.data(), kPage * 4, 0 };
		if (FAILED(dev->CreateTexture2D(&d, &init, &p.tex)) || FAILED(dev->CreateShaderResourceView(p.tex, nullptr, &p.srv))) {
			if (p.srv) p.srv->Release();
			if (p.tex) p.tex->Release();
			logger::warn("[IconAtlas] could not make a {} px page.", a_class);
			return -1;
		}
		const int cells = p.perRow * p.perRow;
		p.freeCells.reserve(static_cast<std::size_t>(cells));
		for (int c = cells - 1; c >= 0; --c) p.freeCells.push_back(c);  // handed out from the top left
		pages_.push_back(std::move(p));
		logger::info("[IconAtlas] page {} for {} px icons ({} cells).", pages_.size() - 1, a_class, cells);
		return static_cast<int>(pages_.size()) - 1;
	}

	bool IconAtlas::Put(const std::uint8_t* a_rgba, int a_w, int a_h, Placed& a_out)
	{
		const int cls = SizeClass(a_w, a_h);
		auto*     ctx = Context();
		if (!cls || !a_rgba || !ctx) return false;
		int page = -1, inClass = 0;
		for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
			if (pages_[i].sizeClass != cls || !pages_[i].tex) continue;
			++inClass;
			if (page < 0 && !pages_[i].freeCells.empty()) page = i;
		}
		if (page < 0) {
			if (inClass >= MaxPages(cls)) return false;
			page = NewPage(cls);
			if (page < 0) return false;
		}
		auto&     p = pages_[page];
		const int cell = p.freeCells.back();
		p.freeCells.pop_back();
		const int cx = (cell % p.perRow) * p.cellPx;
		const int cy = (cell / p.perRow) * p.cellPx;

		// the whole cell (its clear border, and nothing left of the icon before) with the icon at (1, 1)
		std::vector<std::uint8_t> buf(static_cast<std::size_t>(p.cellPx) * p.cellPx * 4, 0);
		for (int y = 0; y < a_h; ++y) {
			std::memcpy(&buf[(static_cast<std::size_t>(y + 1) * p.cellPx + 1) * 4], a_rgba + static_cast<std::size_t>(y) * a_w * 4, static_cast<std::size_t>(a_w) * 4);
		}
		const D3D11_BOX box{ static_cast<UINT>(cx), static_cast<UINT>(cy), 0, static_cast<UINT>(cx + p.cellPx), static_cast<UINT>(cy + p.cellPx), 1 };
		ctx->UpdateSubresource(p.tex, 0, &box, buf.data(), static_cast<UINT>(p.cellPx * 4), 0);

		constexpr float inv = 1.0f / kPage;
		a_out.slot = { page, cell };
		a_out.tex = reinterpret_cast<ImTextureID>(p.srv);
		a_out.uv0 = ImVec2((cx + 1) * inv, (cy + 1) * inv);
		a_out.uv1 = ImVec2((cx + 1 + a_w) * inv, (cy + 1 + a_h) * inv);
		return true;
	}

	void IconAtlas::Free(const Slot& a_slot)
	{
		if (!a_slot || a_slot.page >= static_cast<int>(pages_.size())) return;
		pages_[a_slot.page].freeCells.push_back(a_slot.cell);
	}

	void IconAtlas::Clear()
	{
		for (auto& p : pages_) {
			Utils::DeferRelease(p.srv);
			Utils::DeferRelease(p.tex);
		}
		pages_.clear();
	}
}

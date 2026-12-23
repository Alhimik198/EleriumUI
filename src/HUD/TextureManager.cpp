#include "HUD/TextureManager.h"
#include "Utils/GpuGraveyard.h"
#include "Utils/FormUtils.h"

#include <DDSTextureLoader.h>
#include <WICTextureLoader.h>

namespace Elerium::HUD
{
	namespace
	{
		std::string_view TrimView(std::string_view a_sv) noexcept
		{
			while (!a_sv.empty() && static_cast<unsigned char>(a_sv.front()) <= ' ') {
				a_sv.remove_prefix(1);
			}
			while (!a_sv.empty() && static_cast<unsigned char>(a_sv.back()) <= ' ') {
				a_sv.remove_suffix(1);
			}
			return a_sv;
		}
	}

	TextureManager* TextureManager::GetSingleton()
	{
		static TextureManager instance;
		return &instance;
	}

	std::filesystem::path TextureManager::GetTexturesDirectory()
	{
		return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "Textures";
	}

	std::filesystem::path TextureManager::GetIconsDirectory()
	{
		return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "Icons";
	}

	void TextureManager::Initialize(ID3D11Device* a_device)
	{
		std::unique_lock lk(mutex_);
		if (device_ == a_device) return;
		for (auto& [k, tex] : cache_) {
			if (tex.srv) {
				tex.srv->Release();
				tex.srv = nullptr;
			}
		}
		cache_.clear();
		device_ = a_device;
		cacheRevision_.fetch_add(1, std::memory_order_acq_rel);
	}

	void TextureManager::ClearCache()
	{
		std::unique_lock lk(mutex_);
		for (auto& [k, tex] : cache_) {
			if (tex.srv) {
				Utils::DeferRelease(tex.srv);  // a draw list of this frame may still hold it
				tex.srv = nullptr;
			}
		}
		cache_.clear();
		cacheRevision_.fetch_add(1, std::memory_order_acq_rel);
	}

	void TextureManager::SetIconPack(std::string_view a_pack)
	{
		{
			std::unique_lock lk(mutex_);
			if (iconPack_ == a_pack) return;
			iconPack_ = std::string(a_pack);
		}
		ClearCache();  // the pictures are looked up again with the new pack first
		logger::info("[TextureManager] icon pack: '{}'.", a_pack.empty() ? "(Icons)" : std::string(a_pack));
	}

	void TextureManager::Shutdown()
	{
		ClearCache();
		std::unique_lock lk(mutex_);
		device_ = nullptr;
	}

	std::filesystem::path TextureManager::ResolveTexturePath(std::string_view a_trimmed) const
	{
		if (a_trimmed.empty()) return {};

		const auto raw = FormUtils::Utf8ToPath(a_trimmed);
		std::error_code ec;
		if (raw.is_absolute() && std::filesystem::exists(raw, ec)) return raw;

		const auto inTextures = GetTexturesDirectory() / raw;
		if (std::filesystem::exists(inTextures, ec)) return inTextures;

		if (!iconPack_.empty() && !raw.has_parent_path()) {
			// the chosen icon pack has the plain icon names (sword.png...): it comes first
			const auto inPack = std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "IconPacks" / FormUtils::Utf8ToPath(iconPack_) / raw;
			if (std::filesystem::exists(inPack, ec)) return inPack;
		}
		const auto inIcons = GetIconsDirectory() / raw;
		if (std::filesystem::exists(inIcons, ec)) return inIcons;

		const auto inData = std::filesystem::path{ "Data" } / raw;
		if (std::filesystem::exists(inData, ec)) return inData;

		return inTextures;
	}

	CachedTexture TextureManager::LoadFromDiskLocked(std::string_view a_trimmed)
	{
		CachedTexture entry{};
		if (!device_) return entry;

		const auto fsPath = ResolveTexturePath(a_trimmed);
		std::error_code ec;
		if (fsPath.empty() || !std::filesystem::exists(fsPath, ec) || !std::filesystem::is_regular_file(fsPath, ec)) {
			cache_.emplace(std::string(a_trimmed), entry);
			return entry;
		}

		ID3D11Resource*           res = nullptr;
		ID3D11ShaderResourceView* srv = nullptr;
		HRESULT                   hr = E_FAIL;
		const std::wstring        wPath = fsPath.wstring();

		if (FormUtils::EndsWithIgnoreCase(a_trimmed, ".dds")) {
			hr = DirectX::CreateDDSTextureFromFile(device_, wPath.c_str(), &res, &srv);
		} else {
			hr = DirectX::CreateWICTextureFromFile(device_, wPath.c_str(), &res, &srv);
			if (hr == CO_E_NOTINITIALIZED) {
				::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
				hr = DirectX::CreateWICTextureFromFile(device_, wPath.c_str(), &res, &srv);
			}
		}

		if (SUCCEEDED(hr) && srv) {
			int w = 0;
			int h = 0;
			if (res) {
				ID3D11Texture2D* tex2d = nullptr;
				if (SUCCEEDED(res->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&tex2d))) && tex2d) {
					D3D11_TEXTURE2D_DESC desc{};
					tex2d->GetDesc(&desc);
					w = static_cast<int>(desc.Width);
					h = static_cast<int>(desc.Height);
					tex2d->Release();
				}
				res->Release();
			}
			entry.srv = srv;
			entry.texId = reinterpret_cast<ImTextureID>(srv);
			entry.width = w;
			entry.height = h;
			entry.valid = true;
			logger::info("[TextureManager] Loaded '{}' ({}x{}).", FormUtils::PathToUtf8(fsPath), w, h);
		} else {
			if (res) res->Release();
			if (srv) srv->Release();
			logger::warn("[TextureManager] Failed to load '{}' (hr=0x{:08X}).",
				FormUtils::PathToUtf8(fsPath), static_cast<std::uint32_t>(hr));
		}

		cache_.emplace(std::string(a_trimmed), entry);
		return entry;
	}

	CachedTexture TextureManager::GetOrLoad(std::string_view a_path)
	{
		const std::string_view key = TrimView(a_path);
		if (key.empty()) return {};

		// Zero-allocation read-only fast path under shared lock
		{
			std::shared_lock lk(mutex_);
			if (const auto it = cache_.find(key); it != cache_.end()) {
				return it->second;
			}
		}

		std::unique_lock lk(mutex_);
		if (const auto it = cache_.find(key); it != cache_.end()) {
			return it->second;
		}
		return LoadFromDiskLocked(key);
	}
}

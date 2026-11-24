#include "HUD/TextureManager.h"
#include "Utils/FormUtils.h"

#include <DDSTextureLoader.h>
#include <WICTextureLoader.h>

namespace Elerium::HUD
{
	TextureManager* TextureManager::GetSingleton()
	{
		static TextureManager instance;
		return &instance;
	}

	std::filesystem::path TextureManager::GetTexturesDirectory()
	{
		return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "Textures";
	}

	void TextureManager::Initialize(ID3D11Device* a_device)
	{
		std::scoped_lock lk(mutex_);
		if (device_ == a_device) return;
		for (auto& [k, tex] : cache_) {
			if (tex.srv) {
				tex.srv->Release();
				tex.srv = nullptr;
			}
		}
		cache_.clear();
		device_ = a_device;
	}

	void TextureManager::ClearCache()
	{
		std::scoped_lock lk(mutex_);
		for (auto& [k, tex] : cache_) {
			if (tex.srv) {
				tex.srv->Release();
				tex.srv = nullptr;
			}
		}
		cache_.clear();
	}

	void TextureManager::Shutdown()
	{
		ClearCache();
		std::scoped_lock lk(mutex_);
		device_ = nullptr;
	}

	std::filesystem::path TextureManager::ResolveTexturePath(std::string_view a_path) const
	{
		const std::string clean = FormUtils::Trim(a_path);
		if (clean.empty()) return {};

		const auto raw = FormUtils::Utf8ToPath(clean);
		std::error_code ec;
		if (raw.is_absolute() && std::filesystem::exists(raw, ec)) return raw;

		const auto inTextures = GetTexturesDirectory() / raw;
		if (std::filesystem::exists(inTextures, ec)) return inTextures;

		const auto inData = std::filesystem::path{ "Data" } / raw;
		if (std::filesystem::exists(inData, ec)) return inData;

		return inTextures;
	}

	CachedTexture TextureManager::GetOrLoad(std::string_view a_path)
	{
		const std::string key = FormUtils::ToLower(FormUtils::Trim(a_path));
		if (key.empty()) return {};

		std::scoped_lock lk(mutex_);
		if (const auto it = cache_.find(key); it != cache_.end()) {
			return it->second;
		}

		CachedTexture entry{};
		if (!device_) return entry;

		const auto fsPath = ResolveTexturePath(a_path);
		std::error_code ec;
		if (fsPath.empty() || !std::filesystem::exists(fsPath, ec) || !std::filesystem::is_regular_file(fsPath, ec)) {
			cache_.emplace(key, entry);
			return entry;
		}

		ID3D11Resource*           res = nullptr;
		ID3D11ShaderResourceView* srv = nullptr;
		HRESULT                   hr = E_FAIL;
		const std::wstring        wPath = fsPath.wstring();

		if (FormUtils::EndsWithIgnoreCase(key, ".dds")) {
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

		cache_.emplace(key, entry);
		return entry;
	}
}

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
		StartPreloadLocked();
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
		StartPreloadLocked();
	}

	void TextureManager::Preload(std::vector<std::string> a_paths)
	{
		std::unique_lock lk(mutex_);
		bool             added = false;
		for (auto& p : a_paths) {
			std::string key(TrimView(p));
			if (key.empty() || cache_.contains(key) || std::ranges::find(wanted_, key) != wanted_.end()) continue;
			wanted_.push_back(std::move(key));
			added = true;
		}
		if (added) StartPreloadLocked();
	}

	void TextureManager::StartPreloadLocked()
	{
		// a device made for one thread only: the pictures are read when first drawn, as before
		if (!device_ || (device_->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED)) return;
		if (preloading_) {
			preloadAgain_ = true;  // the thread takes the new list when it is through
			return;
		}
		preloading_ = true;
		std::thread([this]() { PreloadThread(); }).detach();  // the manager is never destroyed before the game exits
	}

	void TextureManager::PreloadThread()
	{
		::SetThreadPriority(::GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
		const HRESULT co = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		int           loaded = 0;
		const auto    t0 = std::chrono::steady_clock::now();
		for (;;) {
			std::vector<std::string> list;
			std::string              pack;
			ID3D11Device*            device = nullptr;
			std::uint64_t            rev = 0;
			{
				std::unique_lock lk(mutex_);
				preloadAgain_ = false;
				list = wanted_;
				pack = iconPack_;
				device = device_;
				if (device) device->AddRef();
				rev = cacheRevision_.load(std::memory_order_acquire);
			}
			if (device) {
				// the plain icons (sword.png...) of the pack and of Icons/, by the names they are asked for
				std::set<std::string> names;
				auto                  scan = [&](const std::filesystem::path& a_dir) {
					std::error_code ec;
					for (std::filesystem::directory_iterator it(a_dir, ec), end; !ec && it != end; it.increment(ec)) {
						std::error_code fe;
						const auto      ext = FormUtils::ToLower(FormUtils::PathToUtf8(it->path().extension()));
						if (it->is_regular_file(fe) && (ext == ".png" || ext == ".dds")) names.insert(FormUtils::PathToUtf8(it->path().filename()));
					}
				};
				scan(GetIconsDirectory());
				if (!pack.empty()) scan(GetIconsDirectory().parent_path() / "IconPacks" / FormUtils::Utf8ToPath(pack));
				if (names.size() <= 400) list.insert(list.end(), names.begin(), names.end());  // a folder used as a dump: only what presets name
				for (const auto& key : list) {
					{
						std::shared_lock lk(mutex_);
						if (cacheRevision_.load(std::memory_order_acquire) != rev) break;
						if (cache_.contains(key)) continue;
					}
					const auto       tex = LoadFromDisk(device, key, pack);  // without the lock: the frame goes on meanwhile
					std::unique_lock lk(mutex_);
					if (cacheRevision_.load(std::memory_order_acquire) == rev && cache_.emplace(key, tex).second) {
						++loaded;
					} else if (tex.srv) {
						tex.srv->Release();  // the frame was first, or the cache was emptied: nothing draws with this one
					}
				}
				device->Release();
			}
			std::unique_lock lk(mutex_);
			if (preloadAgain_) continue;
			preloading_ = false;
			break;
		}
		if (SUCCEEDED(co)) ::CoUninitialize();
		logger::info("[TextureManager] {} picture(s) ready ahead of time ({} ms in the background).", loaded,
			std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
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

	std::filesystem::path TextureManager::ResolveTexturePath(std::string_view a_trimmed, const std::string& a_pack)
	{
		if (a_trimmed.empty()) return {};

		const auto raw = FormUtils::Utf8ToPath(a_trimmed);
		std::error_code ec;
		if (raw.is_absolute() && std::filesystem::exists(raw, ec)) return raw;

		const auto inTextures = GetTexturesDirectory() / raw;
		if (std::filesystem::exists(inTextures, ec)) return inTextures;

		if (!a_pack.empty() && !raw.has_parent_path()) {
			// the chosen icon pack has the plain icon names (sword.png...): it comes first
			const auto inPack = std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "IconPacks" / FormUtils::Utf8ToPath(a_pack) / raw;
			if (std::filesystem::exists(inPack, ec)) return inPack;
		}
		const auto inIcons = GetIconsDirectory() / raw;
		if (std::filesystem::exists(inIcons, ec)) return inIcons;

		const auto inData = std::filesystem::path{ "Data" } / raw;
		if (std::filesystem::exists(inData, ec)) return inData;

		return inTextures;
	}

	CachedTexture TextureManager::LoadFromDisk(ID3D11Device* a_device, std::string_view a_trimmed, const std::string& a_pack)
	{
		CachedTexture entry{};
		if (!a_device) return entry;

		const auto fsPath = ResolveTexturePath(a_trimmed, a_pack);
		std::error_code ec;
		if (fsPath.empty() || !std::filesystem::exists(fsPath, ec) || !std::filesystem::is_regular_file(fsPath, ec)) {
			return entry;
		}

		ID3D11Resource*           res = nullptr;
		ID3D11ShaderResourceView* srv = nullptr;
		HRESULT                   hr = E_FAIL;
		const std::wstring        wPath = fsPath.wstring();

		if (FormUtils::EndsWithIgnoreCase(a_trimmed, ".dds")) {
			hr = DirectX::CreateDDSTextureFromFile(a_device, wPath.c_str(), &res, &srv);
		} else {
			hr = DirectX::CreateWICTextureFromFile(a_device, wPath.c_str(), &res, &srv);
			if (hr == CO_E_NOTINITIALIZED) {
				::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
				hr = DirectX::CreateWICTextureFromFile(a_device, wPath.c_str(), &res, &srv);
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

		return entry;
	}

	CachedTexture TextureManager::GetIfReady(std::string_view a_path)
	{
		const std::string_view key = TrimView(a_path);
		if (key.empty()) return {};
		bool alone = false;
		{
			std::shared_lock lk(mutex_);
			if (const auto it = cache_.find(key); it != cache_.end()) return it->second;
			if (!device_) return {};
			alone = (device_->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED) != 0;
		}
		if (alone) return GetOrLoad(key);
		Preload({ std::string(key) });
		return {};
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
		if (!device_) return {};
		const auto tex = LoadFromDisk(device_, key, iconPack_);
		cache_.emplace(std::string(key), tex);
		return tex;
	}
}

#pragma once

namespace Elerium::HUD
{
	struct CachedTexture
	{
		ImTextureID               texId{};
		ID3D11ShaderResourceView* srv{ nullptr };
		int                       width{ 0 };
		int                       height{ 0 };
		bool                      valid{ false };
	};

	struct TransparentIHash
	{
		using is_transparent = void;

		std::size_t operator()(std::string_view a_sv) const noexcept
		{
			std::size_t h = 14695981039346656037ULL;
			for (const unsigned char ch : a_sv) {
				const unsigned char low = (ch >= 'A' && ch <= 'Z') ? static_cast<unsigned char>(ch + 32) : ch;
				h ^= low;
				h *= 1099511628211ULL;
			}
			return h;
		}
	};

	struct TransparentIEqual
	{
		using is_transparent = void;

		bool operator()(std::string_view a_a, std::string_view a_b) const noexcept
		{
			if (a_a.size() != a_b.size()) return false;
			for (std::size_t i = 0; i < a_a.size(); ++i) {
				const unsigned char ca = static_cast<unsigned char>(a_a[i]);
				const unsigned char cb = static_cast<unsigned char>(a_b[i]);
				const unsigned char la = (ca >= 'A' && ca <= 'Z') ? static_cast<unsigned char>(ca + 32) : ca;
				const unsigned char lb = (cb >= 'A' && cb <= 'Z') ? static_cast<unsigned char>(cb + 32) : cb;
				if (la != lb) return false;
			}
			return true;
		}
	};

	class TextureManager
	{
	public:
		static TextureManager* GetSingleton();

		void          Initialize(ID3D11Device* a_device);
		void          Shutdown();
		void          ClearCache();
		CachedTexture GetOrLoad(std::string_view a_path);
		// Read and decoded on a thread of its own, so that a picture shown for the first time costs the frame nothing.
		// The icons of the pack in use come by themselves; this adds what a preset names.
		void          Preload(std::vector<std::string> a_paths);
		CachedTexture GetIfReady(std::string_view a_path);  // asks for it in the background; empty until it is there
		std::uint64_t GetRevision() const noexcept { return cacheRevision_.load(std::memory_order_acquire); }

		static std::filesystem::path GetTexturesDirectory();
		static std::filesystem::path GetIconsDirectory();
		// an icon pack (IconPacks/<name>/): its pictures come before those in Icons/ ("" = none)
		void SetIconPack(std::string_view a_pack);

	private:
		TextureManager() = default;

		static std::filesystem::path ResolveTexturePath(std::string_view a_trimmed, const std::string& a_pack);
		static CachedTexture         LoadFromDisk(ID3D11Device* a_device, std::string_view a_trimmed, const std::string& a_pack);
		void                         StartPreloadLocked();
		void                         PreloadThread();

		mutable std::shared_mutex                                                    mutex_;
		ID3D11Device*                                                                device_{ nullptr };
		std::unordered_map<std::string, CachedTexture, TransparentIHash, TransparentIEqual> cache_;
		std::atomic<std::uint64_t>                                                   cacheRevision_{ 1 };
		std::string                                                                  iconPack_;  // guarded by mutex_
		std::vector<std::string>                                                     wanted_;    // what presets name; guarded by mutex_
		bool                                                                         preloading_{ false };
		bool                                                                         preloadAgain_{ false };
	};
}

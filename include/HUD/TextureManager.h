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

	class TextureManager
	{
	public:
		static TextureManager* GetSingleton();

		void          Initialize(ID3D11Device* a_device);
		void          Shutdown();
		void          ClearCache();
		CachedTexture GetOrLoad(std::string_view a_path);

		static std::filesystem::path GetTexturesDirectory();

	private:
		TextureManager() = default;

		std::filesystem::path ResolveTexturePath(std::string_view a_path) const;

		mutable std::mutex                             mutex_;
		ID3D11Device*                                  device_{ nullptr };
		std::unordered_map<std::string, CachedTexture> cache_;
	};
}

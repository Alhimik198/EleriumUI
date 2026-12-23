#pragma once

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ImDrawData;

namespace Elerium::UI::FastImGuiDX11
{
	bool Init(ID3D11Device* a_device, ID3D11DeviceContext* a_context);
	void Shutdown();
	void NewFrame();
	void RenderDrawData(ImDrawData* a_drawData);

	// where the last RenderDrawData spent its time, us: a slow frame is written down with it
	struct Stages
	{
		std::uint32_t texturesUs{ 0 }, buffersUs{ 0 }, saveUs{ 0 }, commandsUs{ 0 }, restoreUs{ 0 };
		int           texturesMade{ 0 }, textureParts{ 0 };
		bool          fresh{ false };  // the buffers began anew (DISCARD) or were made
	};
	const Stages& LastStages() noexcept;
}

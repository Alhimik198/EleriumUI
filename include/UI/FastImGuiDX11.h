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
}

#pragma once

// D3D11 objects (textures, shader resource views) that ImGui may still draw this frame are not
// released at once: a draw list built earlier in the frame holds the raw pointer, and the frame is
// drawn after. DeferRelease keeps them for a few frames; CollectGpuGarbage (once a frame, before
// ImGui's new frame) releases the old ones. Any thread.

namespace Elerium::Utils
{
	void DeferRelease(IUnknown* a_p);
	void CollectGpuGarbage();  // the frame hook, once per frame
}

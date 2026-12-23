#pragma once

#include "HUD/HudTypes.h"

namespace Elerium::UI::EditorPanels
{
	void RenderDataBindingInspector(HUD::HudWidgetConfig& a_edited, bool& a_dirty);
	void RenderItemWidgetInspector(HUD::HudWidgetConfig& a_edited, bool& a_dirty);
	void RenderCompassOptionsInspector(HUD::HudWidgetConfig& a_edited, bool& a_dirty);
	void RenderCompassMarkersInspector(HUD::HudWidgetConfig& a_edited, bool& a_dirty);
	void RenderConditionBuilderInspector(HUD::HudWidgetConfig& a_edited, bool& a_dirty);
	void RenderExternalWidgetInspector(HUD::HudWidgetConfig& a_edited, bool& a_dirty);
	void RenderWorldHudTab();
	void RenderSkinsAndPresetsTab(std::string& a_newPresetName, std::string& a_newSkinName, std::string& a_feedback);
	void RenderExternalApiPanel();
	void RenderSafeZonePanel();  // ultrawide margins of the HUD preset
}

#include "HUD/HudCanvasRenderer.h"
#include "Core/Config.h"
#include "Core/PerfMonitor.h"
#include "Game/CombatTracker.h"
#include "Game/GameTelemetry.h"
#include "HUD/BarPrimitives.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/IconRenderer.h"
#include "HUD/TextureManager.h"
#include "UI/Theme.h"

namespace Elerium::HUD
{
	namespace
	{
		using BarPrimitives::ColWithAlpha;
		using BarPrimitives::DrawShadowText;

		bool EvaluateVisibilityCondition(
			const HudWidgetConfig&            a_w,
			const Game::HudTelemetrySnapshot& a_snap,
			float                             a_pct,
			bool                              a_hasBoss,
			bool                              a_hasCompanions)
		{
			if (!a_snap.inGame) return false;
			if (a_w.visibility.hideInDialogue && a_snap.isInDialogue) return false;
			if (a_w.visibility.hideInMenus && a_snap.hideForMenu && !a_snap.isInDialogue) return false;

			switch (a_w.visibility.mode) {
			case VisibilityMode::Always: return true;
			case VisibilityMode::InCombat: return a_snap.isInCombat;
			case VisibilityMode::WeaponDrawn: return a_snap.isWeaponDrawn || a_snap.isInCombat;
			case VisibilityMode::Sneaking: return a_snap.isSneaking;
			case VisibilityMode::WhenDamaged:
				if (a_w.kind == WidgetKind::ShoutCooldown) return a_snap.shoutRem > 0.05f;
				return a_pct < 0.995f;
			case VisibilityMode::HasTarget: return a_snap.targetValid;
			case VisibilityMode::HasActiveEffects: return !a_snap.activeEffects.empty();
			case VisibilityMode::InCombatOrDamaged: return a_snap.isInCombat || (a_pct < 0.995f);
			case VisibilityMode::OutOfCombat: return !a_snap.isInCombat;
			case VisibilityMode::BelowThreshold: return a_pct < a_w.visibility.thresholdPct;
			case VisibilityMode::AboveThreshold: return a_pct > a_w.visibility.thresholdPct;
			case VisibilityMode::Swimming: return a_snap.isSwimming;
			case VisibilityMode::Underwater: return a_snap.isUnderwater;
			case VisibilityMode::OnMount: return a_snap.isOnMount;
			case VisibilityMode::HasBoss: return a_hasBoss;
			case VisibilityMode::HasCompanions: return a_hasCompanions;
			}
			return true;
		}

		void DrawCompassStripWidget(
			ImDrawList*            a_dl,
			const HudWidgetConfig& a_w,
			ImVec2                 a_min,
			ImVec2                 a_max,
			float                  a_alpha,
			float                  a_headingDeg,
			std::string_view       a_location)
		{
			const float w = a_max.x - a_min.x;
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;

			a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha), round);
			if (a_w.style.borderThickness > 0.05f) {
				a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
			}

			a_dl->PushClipRect(ImVec2(a_min.x + 4.0f, a_min.y), ImVec2(a_max.x - 4.0f, a_max.y), true);
			ImFont*     font = ImGui::GetFont();
			const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.92f, 0.55f, 2.0f);
			const float cx = (a_min.x + a_max.x) * 0.5f;
			const float pxPerDeg = w / 150.0f;

			struct Cardinal { float deg; const char* lbl; bool major; };
			static constexpr Cardinal kDirs[] = {
				{ 0.0f, "N", true }, { 45.0f, "NE", false }, { 90.0f, "E", true }, { 135.0f, "SE", false },
				{ 180.0f, "S", true }, { 225.0f, "SW", false }, { 270.0f, "W", true }, { 315.0f, "NW", false }
			};

			const ImU32 tickCol = ColWithAlpha(a_w.style.borderColor, a_alpha);
			const ImU32 majorCol = ColWithAlpha(a_w.style.fillColorStart, a_alpha);
			const ImU32 minorCol = ColWithAlpha(a_w.style.textColor, a_alpha * 0.85f);

			for (int d = 0; d < 360; d += 15) {
				float delta = static_cast<float>(d) - a_headingDeg;
				while (delta > 180.0f) delta -= 360.0f;
				while (delta < -180.0f) delta += 360.0f;
				if (std::abs(delta) > 85.0f) continue;
				const float x = cx + delta * pxPerDeg;
				a_dl->AddLine(ImVec2(x, a_min.y + 3.0f), ImVec2(x, a_min.y + 9.0f), tickCol, 1.0f);
			}

			for (const auto& dir : kDirs) {
				float delta = dir.deg - a_headingDeg;
				while (delta > 180.0f) delta -= 360.0f;
				while (delta < -180.0f) delta += 360.0f;
				if (std::abs(delta) > 82.0f) continue;
				const float x = cx + delta * pxPerDeg;
				const ImVec2 sz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, dir.lbl);
				DrawShadowText(a_dl, font, fontSize, ImVec2(x - sz.x * 0.5f, a_min.y + 9.0f),
					dir.major ? majorCol : minorCol, a_w.style.showTextShadow, dir.lbl);
			}
			a_dl->PopClipRect();

			const ImU32 ptrCol = ColWithAlpha(a_w.style.fillColorEnd, a_alpha);
			const ImVec2 tri[3] = {
				{ cx, a_min.y + 8.0f },
				{ cx - 5.0f, a_min.y + 1.0f },
				{ cx + 5.0f, a_min.y + 1.0f }
			};
			a_dl->AddTriangleFilled(tri[0], tri[1], tri[2], ptrCol);

			char capBuf[160];
			if (a_location.empty()) {
				std::snprintf(capBuf, sizeof(capBuf), "%.0f deg", a_headingDeg);
			} else {
				const std::string loc(a_location);
				std::snprintf(capBuf, sizeof(capBuf), "%.0f deg  |  %s", a_headingDeg, loc.c_str());
			}
			const float smallSz = fontSize * 0.85f;
			const ImVec2 csz = font->CalcTextSizeA(smallSz, FLT_MAX, 0.0f, capBuf);
			DrawShadowText(a_dl, font, smallSz, ImVec2(cx - csz.x * 0.5f, a_max.y - csz.y - 3.0f),
				ColWithAlpha(a_w.style.textColor, a_alpha * 0.9f), a_w.style.showTextShadow, capBuf);
		}

		void DrawStealthWidget(
			ImDrawList*            a_dl,
			const HudWidgetConfig& a_w,
			ImVec2                 a_min,
			ImVec2                 a_max,
			float                  a_alpha,
			float                  a_sneakLevel,
			bool                   a_isSneaking)
		{
			const float t = std::clamp(a_sneakLevel / 100.0f, 0.0f, 1.0f);
			const ImVec4 c(
				a_w.style.fillColorStart.x + (a_w.style.fillColorEnd.x - a_w.style.fillColorStart.x) * t,
				a_w.style.fillColorStart.y + (a_w.style.fillColorEnd.y - a_w.style.fillColorStart.y) * t,
				a_w.style.fillColorStart.z + (a_w.style.fillColorEnd.z - a_w.style.fillColorStart.z) * t,
				1.0f);
			const char* label = !a_isSneaking ? "STANDING" : (t >= 0.70f ? "DETECTED" : (t >= 0.30f ? "CAUTION" : "HIDDEN"));
			char rBuf[24];
			std::snprintf(rBuf, sizeof(rBuf), "%.0f%%", a_sneakLevel);
			BarPrimitives::DrawProgressBar(a_dl, a_w, a_min, a_max, a_alpha, t, 0.0f, c, c, label, rBuf, IconId::StealthEye);
		}

		void DrawActiveEffectsWidget(
			ImDrawList*                        a_dl,
			const HudWidgetConfig&             a_w,
			ImVec2                             a_min,
			ImVec2                             a_max,
			float                              a_alpha,
			const Game::ActiveEffectInfo*      a_effs,
			std::size_t                        a_count)
		{
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;
			a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha * 0.85f), round);
			if (a_w.style.borderThickness > 0.05f) {
				a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
			}

			a_dl->PushClipRect(ImVec2(a_min.x + 4.0f, a_min.y + 4.0f), ImVec2(a_max.x - 4.0f, a_max.y - 4.0f), true);
			ImFont*     font = ImGui::GetFont();
			const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.88f, 0.55f, 2.0f);

			if (a_count == 0) {
				DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + 8.0f, a_min.y + 6.0f),
					ColWithAlpha(a_w.style.textColor, a_alpha * 0.6f), a_w.style.showTextShadow, "No timed effects");
				a_dl->PopClipRect();
				return;
			}

			const DisplayMode dm = a_w.itemOpts.displayMode;
			if (dm == DisplayMode::IconOnly) {
				const float tile = std::clamp(a_w.itemOpts.iconSize * a_w.scale, 18.0f, 52.0f);
				const float gap = 6.0f;
				float x = a_min.x + 6.0f;
				float y = a_min.y + 6.0f;
				for (std::size_t i = 0; i < a_count; ++i) {
					const auto& ef = a_effs[i];
					if (x + tile > a_max.x - 4.0f) {
						x = a_min.x + 6.0f;
						y += tile + gap + 4.0f;
					}
					if (y + tile > a_max.y - 4.0f) break;

					const float ratio = ef.totalSec > 0.05f ? std::clamp(ef.remainingSec / ef.totalSec, 0.0f, 1.0f) : 1.0f;
					const ImVec4 c = ef.isDetrimental ? a_w.style.fillColorEnd : a_w.style.fillColorStart;
					a_dl->AddRectFilled(ImVec2(x, y), ImVec2(x + tile, y + tile), ColWithAlpha(a_w.style.bgColor, a_alpha), 4.0f);
					a_dl->AddRect(ImVec2(x, y), ImVec2(x + tile, y + tile), ColWithAlpha(c, a_alpha * 0.8f), 4.0f);
					IconRenderer::GetSingleton()->DrawIcon(
						a_dl, ef.icon,
						ImVec2(x + 3.0f, y + 3.0f), ImVec2(x + tile - 3.0f, y + tile - 6.0f),
						ColWithAlpha(c, a_alpha), a_alpha);
					a_dl->AddRectFilled(ImVec2(x + 2.0f, y + tile - 4.0f),
						ImVec2(x + 2.0f + (tile - 4.0f) * ratio, y + tile - 1.5f), ColWithAlpha(c, a_alpha), 1.0f);

					char tBuf[16];
					if (ef.remainingSec >= 60.0f) std::snprintf(tBuf, sizeof(tBuf), "%.0fm", ef.remainingSec / 60.0f);
					else std::snprintf(tBuf, sizeof(tBuf), "%.0fs", ef.remainingSec);
					DrawShadowText(a_dl, font, fontSize * 0.80f, ImVec2(x + 2.0f, y + 1.0f),
						ColWithAlpha(a_w.style.textColor, a_alpha), true, tBuf);
					x += tile + gap;
				}
			} else {
				const bool  showIcons = (dm != DisplayMode::TextOnly);
				const float icoSz = showIcons ? std::clamp(a_w.itemOpts.iconSize * a_w.scale, 12.0f, 26.0f) : 0.0f;
				const float rowH = std::max(fontSize + 8.0f, icoSz + 6.0f);
				float       y = a_min.y + 6.0f;
				const float rowW = (a_max.x - a_min.x) - 12.0f;

				for (std::size_t i = 0; i < a_count; ++i) {
					const auto& ef = a_effs[i];
					if (y + rowH > a_max.y - 2.0f) break;
					const float ratio = ef.totalSec > 0.05f ? std::clamp(ef.remainingSec / ef.totalSec, 0.0f, 1.0f) : 1.0f;
					const ImVec4 barCol = ef.isDetrimental ? a_w.style.fillColorEnd : a_w.style.fillColorStart;
					const float textX = a_min.x + 7.0f + (showIcons ? (icoSz + 5.0f) : 0.0f);

					if (showIcons) {
						const float iy = y + (rowH - 4.0f - icoSz) * 0.5f;
						IconRenderer::GetSingleton()->DrawIcon(
							a_dl, ef.icon,
							ImVec2(a_min.x + 6.0f, iy), ImVec2(a_min.x + 6.0f + icoSz, iy + icoSz),
							ColWithAlpha(barCol, a_alpha), a_alpha);
					}
					a_dl->AddRectFilled(ImVec2(a_min.x + 6.0f, y + rowH - 4.0f),
						ImVec2(a_min.x + 6.0f + rowW * ratio, y + rowH - 1.5f), ColWithAlpha(barCol, a_alpha), 1.0f);

					char timeBuf[16];
					if (ef.remainingSec >= 60.0f) std::snprintf(timeBuf, sizeof(timeBuf), "%.0fm", ef.remainingSec / 60.0f);
					else std::snprintf(timeBuf, sizeof(timeBuf), "%.0fs", ef.remainingSec);

					const ImVec2 tsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, timeBuf);
					DrawShadowText(a_dl, font, fontSize, ImVec2(textX, y + 1.0f),
						ColWithAlpha(a_w.style.textColor, a_alpha), a_w.style.showTextShadow, ef.name.c_str());
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_max.x - 8.0f - tsz.x, y + 1.0f),
						ColWithAlpha(barCol, a_alpha), a_w.style.showTextShadow, timeBuf);
					y += rowH;
				}
			}
			a_dl->PopClipRect();
		}

		void FormatSlotDetails(
			const Game::EquippedSlotInfo& a_slot,
			const ItemWidgetOptions&      a_opts,
			char*                         a_outSub,
			std::size_t                   a_cap)
		{
			if (!a_outSub || a_cap == 0) return;
			a_outSub[0] = '\0';
			if (!a_slot.valid) return;

			if (a_slot.isWeapon) {
				std::snprintf(a_outSub, a_cap, "%s%s%s",
					(a_opts.showWeaponType && !a_slot.categoryTag.empty()) ? a_slot.categoryTag.c_str() : "",
					(a_opts.showWeaponType && a_opts.showDamage) ? " | " : "",
					a_opts.showDamage ? std::format("DMG {:.0f}", a_slot.damage).c_str() : "");
				if (a_opts.showPoison && a_slot.isPoisoned) {
					const std::size_t curLen = std::strlen(a_outSub);
					if (curLen + 8 < a_cap) {
						std::snprintf(a_outSub + curLen, a_cap - curLen, "%sPoison x%d",
							curLen > 0 ? " | " : "", a_slot.poisonCount);
					}
				}
			} else if (a_slot.isSpell) {
				if (a_opts.showSchoolTag && a_opts.showMagickaCost) {
					std::snprintf(a_outSub, a_cap, "%s | MP %.0f%s",
						a_slot.schoolName.c_str(), a_slot.magickaCost, a_slot.isConcentration ? "/s" : "");
				} else if (a_opts.showMagickaCost) {
					std::snprintf(a_outSub, a_cap, "Cost %.0f MP", a_slot.magickaCost);
				} else if (a_opts.showSchoolTag) {
					std::snprintf(a_outSub, a_cap, "%s", a_slot.schoolName.c_str());
				}
			} else if (a_slot.isShield) {
				std::snprintf(a_outSub, a_cap, "AR %.0f", a_slot.armorRating);
			} else if (a_slot.isAmmo) {
				if (a_opts.showAmmoCount) {
					std::snprintf(a_outSub, a_cap, "x%d", a_slot.ammoCount);
				}
			} else if (a_slot.isShout) {
				if (a_slot.cooldownRem > 0.05f) {
					std::snprintf(a_outSub, a_cap, "%.1fs CD", a_slot.cooldownRem);
				} else {
					std::snprintf(a_outSub, a_cap, "Ready");
				}
			}
		}

		void DrawEquipSlotTile(
			ImDrawList*                   a_dl,
			const HudWidgetConfig&        a_w,
			const Game::EquippedSlotInfo& a_slot,
			const char*                   a_prefix,
			ImVec2                        a_min,
			ImVec2                        a_max,
			float                         a_alpha,
			bool                          a_tileBg)
		{
			const float w = a_max.x - a_min.x;
			const float h = a_max.y - a_min.y;
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;

			if (a_tileBg) {
				a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha), round);
				if (a_w.style.borderThickness > 0.05f) {
					a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
				}
			}

			ImFont*           font = ImGui::GetFont();
			const float       fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.88f, 0.55f, 2.0f);
			const DisplayMode dm = a_w.itemOpts.displayMode;
			const ImVec4      tint4 = a_slot.valid ? DefaultIconTint(a_slot.icon) : a_w.style.borderColor;
			const ImU32       tintCol = ColWithAlpha(tint4, a_alpha);
			const ImU32       txtCol = ColWithAlpha(a_w.style.textColor, a_alpha);
			const ImU32       mutedCol = ColWithAlpha(UI::Theme::kMuted, a_alpha);

			char subBuf[96];
			FormatSlotDetails(a_slot, a_w.itemOpts, subBuf, sizeof(subBuf));

			if (dm == DisplayMode::IconOnly || dm == DisplayMode::DiamondCross) {
				const float pad = 4.0f;
				const float side = std::min(w - pad * 2.0f, h - pad * 2.0f);
				const ImVec2 iMin(a_min.x + (w - side) * 0.5f, a_min.y + (h - side) * 0.5f);
				if (a_slot.valid) {
					IconRenderer::GetSingleton()->DrawIcon(
						a_dl, a_slot.icon, iMin, ImVec2(iMin.x + side, iMin.y + side),
						tintCol, a_alpha, a_w.itemOpts.customIconPath, a_slot.localFormId, a_slot.pluginName);
				}
				if (a_slot.isAmmo && a_w.itemOpts.showAmmoCount && a_slot.valid) {
					char cBuf[24];
					std::snprintf(cBuf, sizeof(cBuf), "%d", a_slot.ammoCount);
					DrawShadowText(a_dl, font, fontSize * 0.82f, ImVec2(a_min.x + 4.0f, a_max.y - fontSize * 0.9f - 2.0f),
						txtCol, true, cBuf);
				} else if (a_slot.isWeapon && a_slot.isEnchanted && a_w.itemOpts.showChargeBar) {
					const float cp = std::clamp(a_slot.chargeCur / std::max(1.0f, a_slot.chargeMax), 0.0f, 1.0f);
					a_dl->AddRectFilled(ImVec2(a_min.x + 4.0f, a_max.y - 5.0f),
						ImVec2(a_min.x + 4.0f + (w - 8.0f) * cp, a_max.y - 2.0f),
						ColWithAlpha(a_w.style.fillColorStart, a_alpha), 1.0f);
				}
				return;
			}

			if (dm == DisplayMode::IconTopTextBottom) {
				const float icoSz = std::min({ a_w.itemOpts.iconSize * a_w.scale, w - 8.0f, h * 0.52f });
				const ImVec2 iMin(a_min.x + (w - icoSz) * 0.5f, a_min.y + 5.0f);
				if (a_slot.valid) {
					IconRenderer::GetSingleton()->DrawIcon(
						a_dl, a_slot.icon, iMin, ImVec2(iMin.x + icoSz, iMin.y + icoSz),
						tintCol, a_alpha, a_w.itemOpts.customIconPath, a_slot.localFormId, a_slot.pluginName);
				}
				const char* nm = a_slot.valid ? a_slot.name.c_str() : "-";
				const ImVec2 nsz = font->CalcTextSizeA(fontSize * 0.9f, FLT_MAX, 0.0f, nm);
				DrawShadowText(a_dl, font, fontSize * 0.9f, ImVec2(a_min.x + (w - nsz.x) * 0.5f, iMin.y + icoSz + 3.0f),
					txtCol, a_w.style.showTextShadow, nm);
				if (subBuf[0] != '\0') {
					const ImVec2 ssz = font->CalcTextSizeA(fontSize * 0.78f, FLT_MAX, 0.0f, subBuf);
					DrawShadowText(a_dl, font, fontSize * 0.78f, ImVec2(a_min.x + (w - ssz.x) * 0.5f, iMin.y + icoSz + fontSize + 4.0f),
						mutedCol, a_w.style.showTextShadow, subBuf);
				}
				return;
			}

			// TextOnly or IconAndText
			const bool showIcon = (dm == DisplayMode::IconAndText);
			const float icoSz = showIcon ? std::min(a_w.itemOpts.iconSize * a_w.scale, h - 6.0f) : 0.0f;
			float textX = a_min.x + 8.0f;
			if (showIcon && a_slot.valid) {
				const float iy = a_min.y + (h - icoSz) * 0.5f;
				IconRenderer::GetSingleton()->DrawIcon(
					a_dl, a_slot.icon,
					ImVec2(a_min.x + 6.0f, iy), ImVec2(a_min.x + 6.0f + icoSz, iy + icoSz),
					tintCol, a_alpha, a_w.itemOpts.customIconPath, a_slot.localFormId, a_slot.pluginName);
				textX = a_min.x + 12.0f + icoSz;
			}

			char nameBuf[128];
			std::snprintf(nameBuf, sizeof(nameBuf), "%s%s", a_prefix, a_slot.valid ? a_slot.name.c_str() : "-");
			const float nameY = (subBuf[0] != '\0') ? (a_min.y + (h - fontSize * 1.85f) * 0.5f) : (a_min.y + (h - fontSize) * 0.5f);
			DrawShadowText(a_dl, font, fontSize, ImVec2(textX, nameY), txtCol, a_w.style.showTextShadow, nameBuf);
			if (subBuf[0] != '\0') {
				DrawShadowText(a_dl, font, fontSize * 0.80f, ImVec2(textX, nameY + fontSize + 1.0f),
					mutedCol, a_w.style.showTextShadow, subBuf);
			}
			if (a_slot.isWeapon && a_slot.isEnchanted && a_w.itemOpts.showChargeBar) {
				const float cp = std::clamp(a_slot.chargeCur / std::max(1.0f, a_slot.chargeMax), 0.0f, 1.0f);
				a_dl->AddRectFilled(ImVec2(textX, a_max.y - 4.0f),
					ImVec2(textX + std::max(10.0f, (a_max.x - 8.0f - textX) * cp), a_max.y - 1.5f),
					ColWithAlpha(a_w.style.fillColorStart, a_alpha), 1.0f);
			}
		}

		void DrawEquipmentWidget(
			ImDrawList*                       a_dl,
			const HudWidgetConfig&            a_w,
			ImVec2                            a_min,
			ImVec2                            a_max,
			float                             a_alpha,
			const Game::HudTelemetrySnapshot& a_snap,
			bool                              a_preview)
		{
			auto makePreviewSlot = [&](Game::EquippedSlotInfo real, const char* name, IconId ico, bool weap, float dmg, bool sp, const char* sch, float mp, bool ammo, int cnt) {
				if (real.valid || !a_preview) return real;
				real.valid = true;
				real.name = name;
				real.icon = ico;
				real.isWeapon = weap;
				real.damage = dmg;
				real.isEnchanted = weap;
				real.chargeCur = 640.0f;
				real.chargeMax = 1000.0f;
				real.isSpell = sp;
				real.schoolName = sch;
				real.magickaCost = mp;
				real.isAmmo = ammo;
				real.ammoCount = cnt;
				return real;
			};

			const auto rSlot = makePreviewSlot(a_snap.rightHand, "Ebony Sword", IconId::Sword, true, 54.0f, false, "", 0.0f, false, 0);
			const auto lSlot = makePreviewSlot(a_snap.leftHand, "Fast Healing", IconId::MagicRestore, false, 0.0f, true, "Restoration", 42.0f, false, 0);
			const auto zSlot = makePreviewSlot(a_snap.shoutSlot, "Unrelenting Force", IconId::Shout, false, 0.0f, false, "", 0.0f, false, 0);
			const auto aSlot = makePreviewSlot(a_snap.ammoSlot, "Daedric Arrow", IconId::Ammo, false, 24.0f, false, "", 0.0f, true, 48);

			const bool isCross = (a_w.itemOpts.displayMode == DisplayMode::DiamondCross ||
			                      a_w.itemOpts.slotTarget == EquipSlotTarget::LoadoutCross);

			if (isCross) {
				const float w = a_max.x - a_min.x;
				const float h = a_max.y - a_min.y;
				const float cell = std::clamp(std::min(w, h) * 0.34f, 24.0f, 72.0f);
				const float cx = (a_min.x + a_max.x) * 0.5f;
				const float cy = (a_min.y + a_max.y) * 0.5f;

				auto drawDiamond = [&](const Game::EquippedSlotInfo& slot, ImVec2 center) {
					const ImVec2 bmin(center.x - cell * 0.5f, center.y - cell * 0.5f);
					const ImVec2 bmax(center.x + cell * 0.5f, center.y + cell * 0.5f);
					DrawEquipSlotTile(a_dl, a_w, slot, "", bmin, bmax, a_alpha, true);
				};

				drawDiamond(zSlot, ImVec2(cx, a_min.y + cell * 0.52f));  // Top = Shout
				drawDiamond(aSlot, ImVec2(cx, a_max.y - cell * 0.52f));  // Bottom = Ammo
				drawDiamond(lSlot, ImVec2(a_min.x + cell * 0.52f, cy));  // Left = LeftHand
				drawDiamond(rSlot, ImVec2(a_max.x - cell * 0.52f, cy));  // Right = RightHand
				return;
			}

			if (a_w.itemOpts.slotTarget == EquipSlotTarget::RightHand) {
				DrawEquipSlotTile(a_dl, a_w, rSlot, "", a_min, a_max, a_alpha, true);
				return;
			}
			if (a_w.itemOpts.slotTarget == EquipSlotTarget::LeftHand) {
				DrawEquipSlotTile(a_dl, a_w, lSlot, "", a_min, a_max, a_alpha, true);
				return;
			}
			if (a_w.itemOpts.slotTarget == EquipSlotTarget::ShoutOrPower) {
				DrawEquipSlotTile(a_dl, a_w, zSlot, "", a_min, a_max, a_alpha, true);
				return;
			}
			if (a_w.itemOpts.slotTarget == EquipSlotTarget::Ammo) {
				DrawEquipSlotTile(a_dl, a_w, aSlot, "", a_min, a_max, a_alpha, true);
				return;
			}

			// Multi-slot summary panel (vertical rows or horizontal tiles)
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;
			a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha), round);
			if (a_w.style.borderThickness > 0.05f) {
				a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
			}
			a_dl->PushClipRect(ImVec2(a_min.x + 2.0f, a_min.y + 2.0f), ImVec2(a_max.x - 2.0f, a_max.y - 2.0f), true);

			struct SlotEntry { const Game::EquippedSlotInfo* slot; const char* pfx; };
			const SlotEntry entries[4] = {
				{ &rSlot, "R: " },
				{ &lSlot, "L: " },
				{ &zSlot, "Z: " },
				{ &aSlot, "A: " }
			};
			const int nRows = (aSlot.valid && (a_max.y - a_min.y) > 90.0f) ? 4 : 3;

			if (a_w.itemOpts.horizontalLayout) {
				const float cw = (a_max.x - a_min.x) / static_cast<float>(nRows);
				for (int i = 0; i < nRows; ++i) {
					DrawEquipSlotTile(a_dl, a_w, *entries[i].slot, entries[i].pfx,
						ImVec2(a_min.x + cw * i, a_min.y), ImVec2(a_min.x + cw * (i + 1), a_max.y), a_alpha, false);
				}
			} else {
				const float rh = (a_max.y - a_min.y) / static_cast<float>(nRows);
				for (int i = 0; i < nRows; ++i) {
					DrawEquipSlotTile(a_dl, a_w, *entries[i].slot, entries[i].pfx,
						ImVec2(a_min.x, a_min.y + rh * i), ImVec2(a_max.x, a_min.y + rh * (i + 1)), a_alpha, false);
				}
			}
			a_dl->PopClipRect();
		}

		void DrawInfoPanelLines(
			ImDrawList*            a_dl,
			const HudWidgetConfig& a_w,
			ImVec2                 a_min,
			ImVec2                 a_max,
			float                  a_alpha,
			const char* const*     a_lines,
			const ImU32*           a_cols,
			std::size_t            a_count)
		{
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;
			a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha), round);
			if (a_w.style.borderThickness > 0.05f) {
				a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
			}
			a_dl->PushClipRect(ImVec2(a_min.x + 4.0f, a_min.y + 3.0f), ImVec2(a_max.x - 4.0f, a_max.y - 3.0f), true);
			ImFont*     font = ImGui::GetFont();
			const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.90f, 0.55f, 2.0f);
			float       y = a_min.y + 6.0f;
			for (std::size_t i = 0; i < a_count; ++i) {
				if (!a_lines[i] || a_lines[i][0] == '\0' || y + fontSize > a_max.y - 2.0f) continue;
				DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + 9.0f, y), a_cols[i], a_w.style.showTextShadow, a_lines[i]);
				y += fontSize + 4.0f;
			}
			a_dl->PopClipRect();
		}

		void DrawCompanionBarsWidget(
			ImDrawList*                         a_dl,
			const HudWidgetConfig&              a_w,
			ImVec2                              a_min,
			ImVec2                              a_max,
			float                               a_alpha,
			const std::vector<Game::CompanionInfo>& a_comps,
			bool                                a_preview)
		{
			std::vector<Game::CompanionInfo> list = a_comps;
			if (list.empty() && a_preview) {
				list.push_back({ 1, "Lydia", 28, 340.0f, 410.0f, 80.0f, 100.0f, false, true });
				list.push_back({ 2, "Flame Atronach", 20, 195.0f, 220.0f, 150.0f, 150.0f, true, true });
			}
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;
			a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha * 0.72f), round);
			if (a_w.style.borderThickness > 0.05f) {
				a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
			}
			if (list.empty()) return;

			a_dl->PushClipRect(ImVec2(a_min.x + 4.0f, a_min.y + 4.0f), ImVec2(a_max.x - 4.0f, a_max.y - 4.0f), true);
			float y = a_min.y + 6.0f;
			const float w = (a_max.x - a_min.x) - 12.0f;
			const float rowH = std::clamp(22.0f * a_w.scale, 16.0f, 34.0f);
			HudWidgetConfig rowCfg = a_w;
			rowCfg.textLayout = TextLayout::InsideSplit;
			rowCfg.style.fontScale *= 0.82f;
			rowCfg.style.borderThickness = 1.0f;

			for (const auto& c : list) {
				if (y + rowH > a_max.y - 2.0f) break;
				const float pct = std::clamp(c.hpCur / std::max(1.0f, c.hpMax), 0.0f, 1.0f);
				char rBuf[32];
				std::snprintf(rBuf, sizeof(rBuf), "%.0f/%.0f", c.hpCur, c.hpMax);
				const ImVec4 c0 = c.isSummon ? ImVec4(0.68f, 0.44f, 0.96f, 1.0f) : a_w.style.fillColorStart;
				const ImVec4 c1 = c.isSummon ? ImVec4(0.40f, 0.20f, 0.68f, 1.0f) : a_w.style.fillColorEnd;
				BarPrimitives::DrawProgressBar(a_dl, rowCfg, ImVec2(a_min.x + 6.0f, y), ImVec2(a_min.x + 6.0f + w, y + rowH),
					a_alpha, pct, pct, c0, c1, c.name.c_str(), rBuf, c.isSummon ? IconId::Summon : IconId::Companion);
				y += rowH + 5.0f;
			}
			a_dl->PopClipRect();
		}

		void DrawNotificationFeedWidget(
			ImDrawList*                            a_dl,
			const HudWidgetConfig&                 a_w,
			ImVec2                                 a_min,
			ImVec2                                 a_max,
			float                                  a_alpha,
			const std::vector<Game::LootNotification>& a_notes,
			bool                                   a_preview)
		{
			std::vector<Game::LootNotification> list = a_notes;
			if (list.empty() && a_preview) {
				list.push_back({ "Ebony Ingot", 2, IconId::LootBag, 0, "", 0.2f, 4.5f });
				list.push_back({ "Potion of Ultimate Healing", 1, IconId::Potion, 0, "", 0.8f, 4.5f });
				list.push_back({ "Gold", 145, IconId::Gold, 0, "", 1.4f, 4.5f });
			}
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;
			if (a_preview || !list.empty()) {
				a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha * (list.empty() ? 0.5f : 0.82f)), round);
				if (a_w.style.borderThickness > 0.05f) {
					a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
				}
			}
			if (list.empty()) return;

			a_dl->PushClipRect(ImVec2(a_min.x + 4.0f, a_min.y + 4.0f), ImVec2(a_max.x - 4.0f, a_max.y - 4.0f), true);
			ImFont*     font = ImGui::GetFont();
			const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.88f, 0.55f, 1.8f);
			const float icoSz = std::clamp(fontSize + 4.0f, 14.0f, 26.0f);
			const float rowH = std::max(fontSize, icoSz) + 7.0f;
			float       y = a_min.y + 6.0f;

			for (const auto& n : list) {
				if (y + rowH > a_max.y - 2.0f) break;
				const float remFrac = 1.0f - std::clamp(n.ageSec / std::max(0.5f, n.durationSec), 0.0f, 1.0f);
				const float rowAlpha = a_alpha * std::clamp(remFrac / 0.25f, 0.0f, 1.0f);
				const ImU32 tint = ColWithAlpha(DefaultIconTint(n.icon), rowAlpha);
				IconRenderer::GetSingleton()->DrawIcon(
					a_dl, n.icon,
					ImVec2(a_min.x + 7.0f, y), ImVec2(a_min.x + 7.0f + icoSz, y + icoSz),
					tint, rowAlpha, {}, n.formId, n.pluginName);

				char lineBuf[160];
				if (n.count > 1) std::snprintf(lineBuf, sizeof(lineBuf), "+ %s x%d", n.text.c_str(), n.count);
				else std::snprintf(lineBuf, sizeof(lineBuf), "+ %s", n.text.c_str());

				DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + 12.0f + icoSz, y + (icoSz - fontSize) * 0.5f),
					ColWithAlpha(a_w.style.textColor, rowAlpha), a_w.style.showTextShadow, lineBuf);
				y += rowH;
			}
			a_dl->PopClipRect();
		}

		IconId ResolveIconForBarWidget(const HudWidgetConfig& a_w) noexcept
		{
			switch (a_w.kind) {
			case WidgetKind::OxygenBar: return IconId::Oxygen;
			case WidgetKind::XpProgressBar: return IconId::XpStar;
			case WidgetKind::BossBar: return IconId::BossSkull;
			case WidgetKind::SurvivalBar:
				switch (a_w.dataBinding.survivalPreset) {
				case SurvivalPreset::CC_Hunger:
				case SurvivalPreset::SunHelm_Hunger: return IconId::Hunger;
				case SurvivalPreset::CC_Cold:
				case SurvivalPreset::SunHelm_Cold:
				case SurvivalPreset::Frostfall_Exposure: return IconId::Cold;
				case SurvivalPreset::CC_Exhaustion:
				case SurvivalPreset::SunHelm_Fatigue: return IconId::Fatigue;
				case SurvivalPreset::SunHelm_Thirst:
				case SurvivalPreset::Frostfall_Wetness: return IconId::Thirst;
				case SurvivalPreset::WarmthRating: return IconId::Warmth;
				}
				return IconId::Hunger;
			case WidgetKind::WeaponChargeBar: return IconId::MagicConjur;
			default: return IconId::None;
			}
		}
	}

	HudCanvasRenderer* HudCanvasRenderer::GetSingleton()
	{
		static HudCanvasRenderer instance;
		return &instance;
	}

	void HudCanvasRenderer::Render(
		const Game::HudTelemetrySnapshot& a_snap,
		ImVec2                            a_displaySize,
		float                             a_dt,
		bool                              a_editorOpen,
		bool                              a_canDragCanvas)
	{
		if (a_displaySize.x <= 1.0f || a_displaySize.y <= 1.0f) return;

		auto*       engine = HudLayoutEngine::GetSingleton();
		const auto  pub = engine->GetPublished();
		if (!pub) return;

		const HudPreset& preset = pub->preset;
		const auto* cfgMgr = Core::ConfigManager::GetSingleton();
		const bool  snapGrid = cfgMgr->IsSnapToGridFast();
		const float gridSz = cfgMgr->GetGridSizeFast();
		const bool  showGuides = cfgMgr->IsShowGuidesFast();

		const bool  preview = a_editorOpen && engine->IsPreviewMode();
		const auto  prevVals = engine->GetPreviewState();
		const auto  selectedId = engine->GetSelectedWidgetId();
		ImDrawList* bg = ImGui::GetBackgroundDrawList();
		auto*       tracker = Game::CombatTracker::GetSingleton();

		const auto activeBoss = pub->needsBoss ? tracker->GetActiveBossCopy() : std::nullopt;
		const auto companions = pub->needsCompanions ? tracker->GetCompanionsCopy() : std::vector<Game::CompanionInfo>{};

		// Editor grid + ultrawide safe-zone rectangle + center crosshairs
		if (a_editorOpen) {
			if (snapGrid && gridSz >= 4.0f) {
				const float step = gridSz * 4.0f;
				const ImU32 gCol = IM_COL32(120, 180, 220, 24);
				for (float x = step; x < a_displaySize.x; x += step) {
					bg->AddLine(ImVec2(x, 0.0f), ImVec2(x, a_displaySize.y), gCol, 1.0f);
				}
				for (float y = step; y < a_displaySize.y; y += step) {
					bg->AddLine(ImVec2(0.0f, y), ImVec2(a_displaySize.x, y), gCol, 1.0f);
				}
			}
			if (preset.safeZoneMarginX > 0.001f || preset.safeZoneMarginY > 0.001f) {
				const float sl = a_displaySize.x * preset.safeZoneMarginX;
				const float sr = a_displaySize.x * (1.0f - preset.safeZoneMarginX);
				const float st = a_displaySize.y * preset.safeZoneMarginY;
				const float sb = a_displaySize.y * (1.0f - preset.safeZoneMarginY);
				bg->AddRect(ImVec2(sl, st), ImVec2(sr, sb), IM_COL32(60, 205, 245, 70), 0.0f, 0, 1.5f);
			}
			if (showGuides) {
				bg->AddLine(ImVec2(a_displaySize.x * 0.5f, 0.0f), ImVec2(a_displaySize.x * 0.5f, a_displaySize.y), IM_COL32(60, 205, 245, 35), 1.0f);
				bg->AddLine(ImVec2(0.0f, a_displaySize.y * 0.5f), ImVec2(a_displaySize.x, a_displaySize.y * 0.5f), IM_COL32(60, 205, 245, 35), 1.0f);
			}
			hitList_.clear();
			hitList_.reserve(pub->sortedIndices.size());
		}

		for (const std::size_t idx : pub->sortedIndices) {
			const auto& w = preset.widgets[idx];
			if (!w.enabled) continue;

			const WidgetRect wr = ComputeWidgetRect(w, a_displaySize, preset.safeZoneMarginX, preset.safeZoneMarginY);
			if (a_editorOpen) {
				hitList_.push_back({ w.id, wr, w.locked });
			}

			float  curV = 0.0f, maxV = 100.0f, pct = 1.0f;
			char   lBuf[160];
			char   rBuf[96];
			std::snprintf(lBuf, sizeof(lBuf), "%s", w.label.c_str());
			rBuf[0] = '\0';
			ImVec4 fillStart = w.style.fillColorStart;
			ImVec4 fillEnd = w.style.fillColorEnd;

			auto formatStandardNums = [&]() {
				if (w.style.showValueNumbers && w.style.showPercent) {
					std::snprintf(rBuf, sizeof(rBuf), "%.0f/%.0f (%.0f%%)", curV, maxV, pct * 100.0f);
				} else if (w.style.showValueNumbers) {
					std::snprintf(rBuf, sizeof(rBuf), "%.0f/%.0f", curV, maxV);
				} else if (w.style.showPercent) {
					std::snprintf(rBuf, sizeof(rBuf), "%.0f%%", pct * 100.0f);
				}
			};

			if (w.kind == WidgetKind::HealthBar) {
				maxV = preview ? 320.0f : a_snap.hpMax;
				curV = preview ? (maxV * prevVals.hpPct) : a_snap.hpCur;
				pct = std::clamp(curV / std::max(1.0f, maxV), 0.0f, 1.0f);
				formatStandardNums();
			} else if (w.kind == WidgetKind::MagickaBar) {
				maxV = preview ? 250.0f : a_snap.mpMax;
				curV = preview ? (maxV * prevVals.mpPct) : a_snap.mpCur;
				pct = std::clamp(curV / std::max(1.0f, maxV), 0.0f, 1.0f);
				formatStandardNums();
			} else if (w.kind == WidgetKind::StaminaBar) {
				maxV = preview ? 280.0f : a_snap.spMax;
				curV = preview ? (maxV * prevVals.spPct) : a_snap.spCur;
				pct = std::clamp(curV / std::max(1.0f, maxV), 0.0f, 1.0f);
				formatStandardNums();
			} else if (w.kind == WidgetKind::ShoutCooldown) {
				maxV = preview ? 30.0f : std::max(1.0f, a_snap.shoutMax);
				curV = preview ? prevVals.shoutSec : a_snap.shoutRem;
				pct = std::clamp(curV / std::max(0.1f, maxV), 0.0f, 1.0f);
				std::snprintf(lBuf, sizeof(lBuf), "%s", preview ? "Unrelenting Force" : (a_snap.shoutName.empty() ? w.label.c_str() : a_snap.shoutName.c_str()));
				if (curV > 0.05f) std::snprintf(rBuf, sizeof(rBuf), "%.1fs", curV);
				else std::snprintf(rBuf, sizeof(rBuf), "Ready");
			} else if (w.kind == WidgetKind::TargetBar) {
				maxV = preview ? 850.0f : a_snap.targetHpMax;
				curV = preview ? (maxV * prevVals.targetPct) : a_snap.targetHpCur;
				pct = std::clamp(curV / std::max(1.0f, maxV), 0.0f, 1.0f);
				const auto lvl = preview ? 42 : a_snap.targetLevel;
				const char* tname = preview ? "Ancient Dragon" : a_snap.targetName.c_str();
				const bool  boss = preview ? prevVals.targetBoss : a_snap.targetIsBoss;
				const bool  hostile = preview ? prevVals.targetHostile : a_snap.targetHostile;
				std::snprintf(lBuf, sizeof(lBuf), boss ? "[Boss Lv.%u] %s" : "[Lv.%u] %s", lvl, tname);
				if (!hostile) {
					fillStart = ImVec4(0.30f, 0.78f, 0.46f, 1.0f);
					fillEnd = ImVec4(0.16f, 0.50f, 0.28f, 1.0f);
				}
				formatStandardNums();
			} else if (w.kind == WidgetKind::BossBar) {
				if (activeBoss) {
					maxV = activeBoss->hpMax;
					curV = activeBoss->hpCur;
					pct = std::clamp(curV / std::max(1.0f, maxV), 0.0f, 1.0f);
					std::snprintf(lBuf, sizeof(lBuf), "%s (Lv.%u)", activeBoss->name.c_str(), activeBoss->level);
				} else if (preview) {
					maxV = 2400.0f;
					curV = maxV * prevVals.targetPct;
					pct = prevVals.targetPct;
					std::snprintf(lBuf, sizeof(lBuf), "Alduin, World-Eater (Lv.50)");
				}
				formatStandardNums();
			} else if (w.kind == WidgetKind::OxygenBar) {
				pct = preview ? 0.68f : a_snap.oxygenPct;
				curV = pct * 100.0f;
				maxV = 100.0f;
				formatStandardNums();
			} else if (w.kind == WidgetKind::XpProgressBar) {
				maxV = preview ? 1500.0f : a_snap.xpMax;
				curV = preview ? 940.0f : a_snap.xpCur;
				pct = std::clamp(curV / std::max(1.0f, maxV), 0.0f, 1.0f);
				std::snprintf(lBuf, sizeof(lBuf), "Lv.%u XP", preview ? 25 : a_snap.playerLevel);
				formatStandardNums();
			} else if (w.kind == WidgetKind::CustomGlobalBar ||
			           w.kind == WidgetKind::ActorValueBar ||
			           w.kind == WidgetKind::SurvivalBar ||
			           w.kind == WidgetKind::WeaponChargeBar) {
				Game::ResolvedBindingValue val;
				if (const auto it = a_snap.widgetBindings.find(w.id); it != a_snap.widgetBindings.end() && it->second.valid) {
					val = it->second;
				} else if (preview) {
					val.minV = w.dataBinding.minVal;
					val.maxV = std::max(w.dataBinding.minVal + 1.0f, w.dataBinding.maxVal);
					val.cur = val.minV + (val.maxV - val.minV) * 0.42f;
					val.pct = 0.42f;
					val.valid = true;
					if (w.kind == WidgetKind::SurvivalBar) val.stageLabel = "Peckish";
				}
				pct = val.pct;
				curV = val.cur;
				maxV = val.maxV;
				if (val.hasStageColor) {
					fillStart = val.stageColor;
					fillEnd = ImVec4(val.stageColor.x * 0.65f, val.stageColor.y * 0.65f, val.stageColor.z * 0.65f, val.stageColor.w);
				}
				Game::DataBindingProvider::FormatBindingText(w.dataBinding, w.style, val, rBuf, sizeof(rBuf));
			}

			// Animate fade & phantom bar
			auto& anim = animStates_[w.id];
			bool  wantShow = preview || EvaluateVisibilityCondition(w, a_snap, pct, activeBoss.has_value(), !companions.empty());
			if (!preview && a_editorOpen && w.id == selectedId) {
				wantShow = true;
			}
			const float targetAlpha = wantShow ? w.visibility.maxOpacity : w.visibility.minOpacity;
			const float fadeRate = (targetAlpha > anim.currentAlpha) ? w.visibility.fadeInSpeed : w.visibility.fadeOutSpeed;
			anim.currentAlpha += (targetAlpha - anim.currentAlpha) * std::min(1.0f, a_dt * fadeRate);
			if (std::abs(targetAlpha - anim.currentAlpha) < 0.005f) anim.currentAlpha = targetAlpha;

			anim.smoothPct += (pct - anim.smoothPct) * std::min(1.0f, a_dt * 18.0f);
			if (anim.smoothPct >= anim.phantomPct) {
				anim.phantomPct = anim.smoothPct;
				anim.phantomHold = w.style.phantomHoldSec;
			} else if (anim.phantomHold > 0.0f) {
				anim.phantomHold = std::max(0.0f, anim.phantomHold - a_dt);
			} else {
				anim.phantomPct = std::max(anim.smoothPct, anim.phantomPct - a_dt * w.style.phantomSpeed * 0.45f);
			}

			const float drawAlpha = std::clamp(
				a_editorOpen ? std::max(anim.currentAlpha, preview ? w.visibility.maxOpacity : 0.30f) : anim.currentAlpha,
				0.0f, 1.0f);
			if (drawAlpha <= 0.01f && !a_editorOpen) continue;

			switch (w.kind) {
			case WidgetKind::HealthBar:
			case WidgetKind::MagickaBar:
			case WidgetKind::StaminaBar:
			case WidgetKind::ShoutCooldown:
			case WidgetKind::TargetBar:
			case WidgetKind::BossBar:
			case WidgetKind::CustomGlobalBar:
			case WidgetKind::ActorValueBar:
			case WidgetKind::SurvivalBar:
			case WidgetKind::WeaponChargeBar:
			case WidgetKind::OxygenBar:
			case WidgetKind::XpProgressBar:
				BarPrimitives::DrawProgressBar(
					bg, w, wr.min, wr.max, drawAlpha, anim.smoothPct, anim.phantomPct,
					fillStart, fillEnd, lBuf, rBuf, ResolveIconForBarWidget(w), w.itemOpts.customIconPath);
				break;
			case WidgetKind::CompassStrip:
				DrawCompassStripWidget(bg, w, wr.min, wr.max, drawAlpha, a_snap.headingDeg,
					preview ? "Whiterun" : std::string_view(a_snap.locationName));
				break;
			case WidgetKind::StealthIndicator:
				DrawStealthWidget(bg, w, wr.min, wr.max, drawAlpha,
					preview ? prevVals.sneakLevel : a_snap.stealthLevel,
					preview || a_snap.isSneaking);
				break;
			case WidgetKind::ActiveEffectsList:
				if (a_snap.activeEffects.empty() && preview) {
					static const Game::ActiveEffectInfo kDemoEffs[3] = {
						{ "Oakflesh (+60 Armor)", 42.0f, 60.0f, 60.0f, false, IconId::MagicAlter },
						{ "Blessing of Talos", 185.0f, 300.0f, 20.0f, false, IconId::BuffUp },
						{ "Weakness to Frost", 11.0f, 20.0f, 25.0f, true, IconId::MagicFrost }
					};
					DrawActiveEffectsWidget(bg, w, wr.min, wr.max, drawAlpha, kDemoEffs, 3);
				} else {
					DrawActiveEffectsWidget(bg, w, wr.min, wr.max, drawAlpha,
						a_snap.activeEffects.data(), a_snap.activeEffects.size());
				}
				break;
			case WidgetKind::EquipmentSummary:
			case WidgetKind::EquipSlotWidget:
				DrawEquipmentWidget(bg, w, wr.min, wr.max, drawAlpha, a_snap, preview);
				break;
			case WidgetKind::PlayerInfoClock: {
				const bool enc = a_snap.carryCur > a_snap.carryMax;
				char l0[96], l1[96], l2[96];
				std::snprintf(l0, sizeof(l0), "%s  |  Lv.%u",
					a_snap.gameTimeStr.empty() ? "14:25" : a_snap.gameTimeStr.c_str(), a_snap.playerLevel);
				std::snprintf(l1, sizeof(l1), "Gold: %d  |  Weight: %.0f/%.0f",
					a_snap.goldAmount, a_snap.carryCur, a_snap.carryMax);
				std::snprintf(l2, sizeof(l2), "%s", a_snap.gameDateStr.c_str());
				const char* lines[3] = { l0, l1, l2 };
				const ImU32 cols[3] = {
					ColWithAlpha(w.style.fillColorStart, drawAlpha),
					ColWithAlpha(enc ? UI::Theme::kBad : w.style.textColor, drawAlpha),
					ColWithAlpha(UI::Theme::kMuted, drawAlpha)
				};
				DrawInfoPanelLines(bg, w, wr.min, wr.max, drawAlpha, lines, cols, 3);
				break;
			}
			case WidgetKind::PerfStats: {
				const auto ps = Core::PerfMonitor::GetSingleton()->GetSnapshot();
				char p0[96], p1[96], p2[96];
				std::snprintf(p0, sizeof(p0), "FPS: %.1f (%.2f ms) | Vtx: %d (%d cmds)",
					ps.fps, ps.frameTimeMs, ps.lastVtxCount, ps.lastDrawCmdCount);
				std::snprintf(p1, sizeof(p1), "Tel: %llu us | 3D: %llu us | 2D: %llu us",
					ps.telemetryUs, ps.worldHudUs, ps.canvasHudUs);
				std::snprintf(p2, sizeof(p2), "DX11: %llu us | Task/s: %llu us",
					ps.dx11DrawUs, ps.mainTaskUsPerSec);
				const char* lines[3] = { p0, p1, p2 };
				const ImU32 cols[3] = {
					ColWithAlpha(w.style.fillColorStart, drawAlpha),
					ColWithAlpha(w.style.textColor, drawAlpha),
					ColWithAlpha(UI::Theme::kMuted, drawAlpha)
				};
				DrawInfoPanelLines(bg, w, wr.min, wr.max, drawAlpha, lines, cols, 3);
				break;
			}
			case WidgetKind::CompanionBars:
				DrawCompanionBarsWidget(bg, w, wr.min, wr.max, drawAlpha, companions, preview);
				break;
			case WidgetKind::NotificationFeed:
				DrawNotificationFeedWidget(bg, w, wr.min, wr.max, drawAlpha, tracker->GetNotificationsCopy(), preview);
				break;
			}

			// Visual editor wireframe + 8 handles
			if (a_editorOpen) {
				const bool isSel = (w.id == selectedId);
				const ImU32 boxCol = isSel ? IM_COL32(60, 225, 255, 245) : IM_COL32(160, 185, 210, 95);
				bg->AddRect(wr.min, wr.max, boxCol, 0.0f, 0, isSel ? 2.0f : 1.0f);
				if (isSel) {
					bg->AddLine(wr.anchorPx, ImVec2((wr.min.x + wr.max.x) * 0.5f, (wr.min.y + wr.max.y) * 0.5f),
						IM_COL32(255, 195, 70, 175), 1.2f);
					bg->AddCircleFilled(wr.anchorPx, 4.5f, IM_COL32(255, 195, 70, 235));

					const float cx = (wr.min.x + wr.max.x) * 0.5f;
					const float cy = (wr.min.y + wr.max.y) * 0.5f;
					const ImVec2 hPts[8] = {
						wr.min, { cx, wr.min.y }, { wr.max.x, wr.min.y }, { wr.max.x, cy },
						wr.max, { cx, wr.max.y }, { wr.min.x, wr.max.y }, { wr.min.x, cy }
					};
					for (const auto& hp : hPts) {
						bg->AddRectFilled(ImVec2(hp.x - 4.0f, hp.y - 4.0f), ImVec2(hp.x + 4.0f, hp.y + 4.0f), IM_COL32(60, 225, 255, 255));
						bg->AddRect(ImVec2(hp.x - 4.0f, hp.y - 4.0f), ImVec2(hp.x + 4.0f, hp.y + 4.0f), IM_COL32(10, 14, 18, 255));
					}
				}
			}
		}

		// Handle interactive drag / 8-handle resize in Studio Editor mode
		if (!a_editorOpen) {
			activeDrag_ = DragHandle::None;
			return;
		}

		const ImVec2 mouse = ImGui::GetIO().MousePos;
		auto hitRect = [](ImVec2 p, ImVec2 mn, ImVec2 mx, float pad) {
			return p.x >= mn.x - pad && p.x <= mx.x + pad && p.y >= mn.y - pad && p.y <= mx.y + pad;
		};

		if (a_canDragCanvas && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
			activeDrag_ = DragHandle::None;
			draggingId_.clear();
			undoPushedForDrag_ = false;

			for (const auto& rb : hitList_) {
				if (rb.id != selectedId || rb.locked) continue;
				const float cx = (rb.rect.min.x + rb.rect.max.x) * 0.5f;
				const float cy = (rb.rect.min.y + rb.rect.max.y) * 0.5f;
				const std::pair<DragHandle, ImVec2> handles[8] = {
					{ DragHandle::NW, rb.rect.min },
					{ DragHandle::N, { cx, rb.rect.min.y } },
					{ DragHandle::NE, { rb.rect.max.x, rb.rect.min.y } },
					{ DragHandle::E, { rb.rect.max.x, cy } },
					{ DragHandle::SE, rb.rect.max },
					{ DragHandle::S, { cx, rb.rect.max.y } },
					{ DragHandle::SW, { rb.rect.min.x, rb.rect.max.y } },
					{ DragHandle::W, { rb.rect.min.x, cy } }
				};
				for (const auto& [dh, pt] : handles) {
					if (hitRect(mouse, pt, pt, 7.0f)) {
						activeDrag_ = dh;
						draggingId_ = rb.id;
						dragStartMouse_ = mouse;
						dragStartMin_ = rb.rect.min;
						dragStartMax_ = rb.rect.max;
						break;
					}
				}
				break;
			}

			if (activeDrag_ == DragHandle::None) {
				for (auto it = hitList_.rbegin(); it != hitList_.rend(); ++it) {
					if (hitRect(mouse, it->rect.min, it->rect.max, 3.0f)) {
						engine->SetSelectedWidgetId(it->id);
						if (!it->locked) {
							activeDrag_ = DragHandle::Move;
							draggingId_ = it->id;
							dragStartMouse_ = mouse;
							dragStartMin_ = it->rect.min;
							dragStartMax_ = it->rect.max;
						}
						break;
					}
				}
			}
		}

		if (activeDrag_ != DragHandle::None) {
			if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
				const ImVec2 delta(mouse.x - dragStartMouse_.x, mouse.y - dragStartMouse_.y);
				if (!undoPushedForDrag_ && (std::abs(delta.x) >= 1.5f || std::abs(delta.y) >= 1.5f)) {
					engine->PushUndoSnapshot();
					undoPushedForDrag_ = true;
				}
				if (undoPushedForDrag_) {
					ImVec2 newMin = dragStartMin_;
					ImVec2 newMax = dragStartMax_;
					const float origW = dragStartMax_.x - dragStartMin_.x;
					const float origH = dragStartMax_.y - dragStartMin_.y;

					auto snapVal = [&](float v) {
						return (snapGrid && gridSz >= 2.0f) ? (std::round(v / gridSz) * gridSz) : v;
					};

					std::vector<std::pair<ImVec2, ImVec2>> guideLines;
					if (activeDrag_ == DragHandle::Move) {
						newMin.x = snapVal(dragStartMin_.x + delta.x);
						newMin.y = snapVal(dragStartMin_.y + delta.y);
						newMax = ImVec2(newMin.x + origW, newMin.y + origH);

						if (showGuides) {
							constexpr float kMagnet = 6.0f;
							const float candCx = newMin.x + origW * 0.5f;
							const float candCy = newMin.y + origH * 0.5f;
							if (std::abs(candCx - a_displaySize.x * 0.5f) < kMagnet) {
								newMin.x = a_displaySize.x * 0.5f - origW * 0.5f;
								newMax.x = newMin.x + origW;
								guideLines.push_back({ { a_displaySize.x * 0.5f, 0.0f }, { a_displaySize.x * 0.5f, a_displaySize.y } });
							}
							if (std::abs(candCy - a_displaySize.y * 0.5f) < kMagnet) {
								newMin.y = a_displaySize.y * 0.5f - origH * 0.5f;
								newMax.y = newMin.y + origH;
								guideLines.push_back({ { 0.0f, a_displaySize.y * 0.5f }, { a_displaySize.x, a_displaySize.y * 0.5f } });
							}
							for (const auto& ob : hitList_) {
								if (ob.id == draggingId_) continue;
								if (std::abs(newMin.x - ob.rect.min.x) < kMagnet) {
									newMin.x = ob.rect.min.x;
									newMax.x = newMin.x + origW;
									guideLines.push_back({ { ob.rect.min.x, 0.0f }, { ob.rect.min.x, a_displaySize.y } });
								}
								if (std::abs(newMin.y - ob.rect.min.y) < kMagnet) {
									newMin.y = ob.rect.min.y;
									newMax.y = newMin.y + origH;
									guideLines.push_back({ { 0.0f, ob.rect.min.y }, { a_displaySize.x, ob.rect.min.y } });
								}
							}
						}
					} else {
						if (activeDrag_ == DragHandle::W || activeDrag_ == DragHandle::NW || activeDrag_ == DragHandle::SW) {
							newMin.x = std::min(dragStartMax_.x - 8.0f, snapVal(dragStartMin_.x + delta.x));
						}
						if (activeDrag_ == DragHandle::E || activeDrag_ == DragHandle::NE || activeDrag_ == DragHandle::SE) {
							newMax.x = std::max(dragStartMin_.x + 8.0f, snapVal(dragStartMax_.x + delta.x));
						}
						if (activeDrag_ == DragHandle::N || activeDrag_ == DragHandle::NW || activeDrag_ == DragHandle::NE) {
							newMin.y = std::min(dragStartMax_.y - 8.0f, snapVal(dragStartMin_.y + delta.y));
						}
						if (activeDrag_ == DragHandle::S || activeDrag_ == DragHandle::SW || activeDrag_ == DragHandle::SE) {
							newMax.y = std::max(dragStartMin_.y + 8.0f, snapVal(dragStartMax_.y + delta.y));
						}
					}

					engine->WithPresetWrite([&](HudPreset& p) {
						for (auto& w : p.widgets) {
							if (w.id != draggingId_) continue;
							const float sc = std::clamp(w.scale, 0.4f, 3.0f);
							w.width = (newMax.x - newMin.x) / sc;
							w.height = (newMax.y - newMin.y) / sc;
							const ImVec2 off = ComputeOffsetForTopLeft(w, newMin, a_displaySize, p.safeZoneMarginX, p.safeZoneMarginY);
							w.offsetX = off.x;
							w.offsetY = off.y;
							break;
						}
					}, false);

					for (const auto& [ga, gb] : guideLines) {
						bg->AddLine(ga, gb, IM_COL32(255, 80, 210, 210), 1.4f);
					}
				}
			} else {
				activeDrag_ = DragHandle::None;
				draggingId_.clear();
				undoPushedForDrag_ = false;
			}
		}
	}
}

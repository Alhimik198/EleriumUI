#include "HUD/HudCanvasRenderer.h"
#include "API/EleriumApiServer.h"
#include "Core/Config.h"
#include "Core/PerfMonitor.h"
#include "Game/CombatTracker.h"
#include "Game/CompassTracker.h"
#include "Game/GameEvents.h"
#include "Game/GameTelemetry.h"
#include "HUD/BarPrimitives.h"
#include "HUD/CompassRenderer.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/IconRenderer.h"
#include "HUD/TextureManager.h"
#include "UI/Theme.h"
#include "UI/MenuSkin.h"
#include <imgui_internal.h>
#include "UI/Localization.h"
#include "Game/QuickSlots.h"
#include "HUD/ItemCapture.h"
#include "Utils/KeyCodes.h"

namespace Elerium::HUD
{
	namespace
	{
		using BarPrimitives::ColWithAlpha;
		using BarPrimitives::DrawShadowText;

		// what takes a widget off the screen altogether: its "opacity when hidden" is for its own rule only
		const char* GoneBecause(const HudWidgetConfig& a_w, const Game::HudTelemetrySnapshot& a_snap)
		{
			if (!a_snap.inGame) return "not_in_game";
			if (a_snap.interfaceHidden) return "interface_hidden";
			if (a_w.visibility.hideInDialogue && a_snap.isInDialogue) return "dialogue";
			if (a_w.visibility.hideInMenus && a_snap.hideForMenu && !a_snap.isInDialogue) return "menu";
			return nullptr;
		}

		// why a widget does not want to be seen now; nullptr: it does
		const char* HiddenBecause(
			const HudWidgetConfig&            a_w,
			const Game::HudTelemetrySnapshot& a_snap,
			float                             a_pct,
			bool                              a_hasBoss,
			bool                              a_hasCompanions)
		{
			if (const char* gone = GoneBecause(a_w, a_snap)) return gone;

			if (a_w.visibility.conditions.enabled && !a_w.visibility.conditions.clauses.empty()) {
				if (const auto it = a_snap.widgetConditions.find(a_w.id); it != a_snap.widgetConditions.end()) {
					return it->second.passed ? nullptr : "conditions";
				}
			}

			const auto only = [](bool a_ok, const char* a_why) { return a_ok ? nullptr : a_why; };
			switch (a_w.visibility.mode) {
			case VisibilityMode::Always: return nullptr;
			case VisibilityMode::InCombat: return only(a_snap.isInCombat, "only_in_combat");
			case VisibilityMode::WeaponDrawn: return only(a_snap.isWeaponDrawn || a_snap.isInCombat, "only_weapon_drawn");
			case VisibilityMode::Sneaking: return only(a_snap.isSneaking, "only_sneaking");
			case VisibilityMode::WhenDamaged:
				if (a_w.kind == WidgetKind::ShoutCooldown) return only(a_snap.shoutRem > 0.05f, "shout_ready");
				return only(a_pct < 0.995f, "full");
			case VisibilityMode::HasTarget: return only(a_snap.targetValid, "no_target");
			case VisibilityMode::HasActiveEffects: return only(!a_snap.activeEffects.empty(), "no_effects");
			case VisibilityMode::InCombatOrDamaged: return only(a_snap.isInCombat || a_pct < 0.995f, "full_and_no_combat");
			case VisibilityMode::OutOfCombat: return only(!a_snap.isInCombat, "only_out_of_combat");
			case VisibilityMode::BelowThreshold: return only(a_pct < a_w.visibility.thresholdPct, "above_threshold");
			case VisibilityMode::AboveThreshold: return only(a_pct > a_w.visibility.thresholdPct, "below_threshold");
			case VisibilityMode::Swimming: return only(a_snap.isSwimming, "only_swimming");
			case VisibilityMode::Underwater: return only(a_snap.isUnderwater, "only_underwater");
			case VisibilityMode::OnMount: return only(a_snap.isOnMount, "only_mounted");
			case VisibilityMode::HasBoss: return only(a_hasBoss, "no_boss");
			case VisibilityMode::HasCompanions: return only(a_hasCompanions, "no_companions");
			}
			return nullptr;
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
			const char* label = !a_w.kindOpts.showStateText ? ""
			                    : !a_isSneaking              ? UI::Tr("STANDING", "НА ВИДУ")
			                    : (t >= 0.70f ? UI::Tr("DETECTED", "ОБНАРУЖЕН") : (t >= 0.30f ? UI::Tr("CAUTION", "НАСТОРОЖЕ") : UI::Tr("HIDDEN", "СКРЫТ")));
			char rBuf[24];
			if (a_w.style.showValueNumbers || a_w.style.showPercent) std::snprintf(rBuf, sizeof(rBuf), "%.0f%%", a_sneakLevel);
			else rBuf[0] = '\0';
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
			const BarPrimitives::TextOnPanel plate(a_w.style.bgColor, a_alpha * 0.85f);
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;
			if (a_count > 0) {
				// no larger than the effects there are, at the side it is anchored to
				const ImVec2 room(a_max.x - a_min.x, a_max.y - a_min.y);
				ImVec2       need = room;
				const int    n = static_cast<int>(a_count);
				if (a_w.itemOpts.displayMode == DisplayMode::IconOnly) {
					const float tile = std::clamp(a_w.itemOpts.iconSize * a_w.scale, 18.0f, 52.0f);
					const int   cols = std::clamp(static_cast<int>((room.x - 4.0f) / (tile + 6.0f)), 1, n);
					need = { 6.0f + static_cast<float>(cols) * (tile + 6.0f), 2.0f + static_cast<float>((n + cols - 1) / cols) * (tile + 10.0f) };
				} else {
					const float fs = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.88f, 0.55f, 2.0f);
					const float ico = a_w.itemOpts.displayMode != DisplayMode::TextOnly ? std::clamp(a_w.itemOpts.iconSize * a_w.scale, 12.0f, 26.0f) : 0.0f;
					need.y = 12.0f + static_cast<float>(n) * std::max(fs + 8.0f, ico + 6.0f);
				}
				need = { std::min(need.x, room.x), std::min(need.y, room.y) };
				const int a = static_cast<int>(a_w.anchor);
				a_min.x += (room.x - need.x) * 0.5f * static_cast<float>(a % 3);
				a_min.y += (room.y - need.y) * 0.5f * static_cast<float>(a / 3);
				a_max = { a_min.x + need.x, a_min.y + need.y };
			}
			a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha * 0.85f), round);
			if (a_w.style.borderThickness > 0.05f) {
				a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
			}

			a_dl->PushClipRect(ImVec2(a_min.x + 4.0f, a_min.y + 4.0f), ImVec2(a_max.x - 4.0f, a_max.y - 4.0f), true);
			ImFont*     font = ImGui::GetFont();
			const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.88f, 0.55f, 2.0f);

			if (a_count == 0) {
				DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + 8.0f, a_min.y + 6.0f),
					ColWithAlpha(a_w.style.textColor, a_alpha * 0.6f), a_w.style.showTextShadow, UI::Tr("No timed effects", "Нет временных эффектов"));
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

					char tBuf[32];
					if (!ef.timerText.empty()) std::snprintf(tBuf, sizeof(tBuf), "%s", ef.timerText.c_str());
					else if (ef.remainingSec >= 60.0f) std::snprintf(tBuf, sizeof(tBuf), "%.0fm", ef.remainingSec / 60.0f);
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

					char timeBuf[32];
					if (!ef.timerText.empty()) std::snprintf(timeBuf, sizeof(timeBuf), "%s", ef.timerText.c_str());
					else if (ef.remainingSec >= 60.0f) std::snprintf(timeBuf, sizeof(timeBuf), "%.0fm", ef.remainingSec / 60.0f);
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
					std::snprintf(a_outSub, a_cap, "%s", UI::Tr("Ready", "Готов"));
				}
			}
		}

		bool LightPlate(const HudWidgetConfig& a_w)
		{
			const auto& c = a_w.style.bgColor;
			return c.w > 0.3f && 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z > 0.45f;
		}

		// what is in a hand, on the voice, in the quiver
		void DrawSlotIcon(ImDrawList* a_dl, const HudWidgetConfig& a_w, const Game::EquippedSlotInfo& a_s, ImVec2 a_min, ImVec2 a_max, ImU32 a_tint, float a_alpha, bool a_light)
		{
			const auto& o = a_w.itemOpts;
			if (o.use3DIcons && o.customIconPath.empty() && Core::ConfigManager::GetSingleton()->IsInventory3DIconsFast() &&
				IconRenderer::GetSingleton()->DrawSprite(a_dl, a_s.sprite, a_min, a_max, a_alpha, a_light)) {
				return;
			}
			IconRenderer::GetSingleton()->DrawIcon(a_dl, a_s.icon, a_min, a_max, a_tint, a_alpha, o.customIconPath, a_s.localFormId, a_s.pluginName);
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
					DrawSlotIcon(a_dl, a_w, a_slot, iMin, ImVec2(iMin.x + side, iMin.y + side), tintCol, a_alpha, LightPlate(a_w));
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
					DrawSlotIcon(a_dl, a_w, a_slot, iMin, ImVec2(iMin.x + icoSz, iMin.y + icoSz), tintCol, a_alpha, LightPlate(a_w));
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
				DrawSlotIcon(a_dl, a_w, a_slot, ImVec2(a_min.x + 6.0f, iy), ImVec2(a_min.x + 6.0f + icoSz, iy + icoSz), tintCol, a_alpha, LightPlate(a_w));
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

		// ---- slot squares (equipment in "Slot Squares" mode, the quick slot bar) ----

		void SquareFrame(ImDrawList* a_dl, const HudWidgetConfig& a_w, ImVec2 a_p0, ImVec2 a_p1, float a_alpha, bool a_lit)
		{
			a_dl->AddRectFilled(a_p0, a_p1, ColWithAlpha(a_w.style.bgColor, a_alpha), 2.0f);
			const ImVec4 edge = a_lit ? ImVec4(0.96f, 0.80f, 0.42f, 1.0f) : a_w.style.borderColor;
			a_dl->AddRect(a_p0, a_p1, ColWithAlpha(edge, a_alpha), 2.0f, 0, a_lit ? std::max(1.6f, a_w.style.borderThickness) : std::max(1.0f, a_w.style.borderThickness));
		}

		// a small boxed label in a corner: dark with a light frame (keys), light with dark text (counts)
		void SquareBadge(ImDrawList* a_dl, ImFont* a_font, float a_fs, ImVec2 a_at, bool a_right, bool a_light, const char* a_t, float a_alpha)
		{
			const ImVec2 ts = a_font->CalcTextSizeA(a_fs, FLT_MAX, 0.0f, a_t);
			const ImVec2 b1 = a_right ? a_at : ImVec2(a_at.x + ts.x + 6.0f, a_at.y);
			const ImVec2 b0(b1.x - ts.x - 6.0f, b1.y - ts.y - 2.0f);
			if (a_light) {
				a_dl->AddRectFilled(b0, b1, IM_COL32(222, 218, 208, static_cast<int>(235 * a_alpha)), 2.0f);
				a_dl->AddText(a_font, a_fs, ImVec2(b0.x + 3.0f, b0.y + 1.0f), IM_COL32(18, 16, 14, static_cast<int>(255 * a_alpha)), a_t);
			} else {
				a_dl->AddRectFilled(b0, b1, IM_COL32(8, 8, 8, static_cast<int>(225 * a_alpha)), 2.0f);
				a_dl->AddRect(b0, b1, IM_COL32(205, 200, 190, static_cast<int>(210 * a_alpha)), 2.0f);
				a_dl->AddText(a_font, a_fs, ImVec2(b0.x + 3.0f, b0.y + 1.0f), IM_COL32(236, 233, 226, static_cast<int>(255 * a_alpha)), a_t);
			}
		}

		void SquareCaption(ImDrawList* a_dl, const HudWidgetConfig& a_w, ImFont* a_font, float a_fs, ImVec2 a_p0, float a_side, const std::string& a_t, float a_alpha)
		{
			if (a_t.empty()) return;
			// no wider than its square (ends in "..."), so the names of neighbours never run together
			std::string t = a_t;
			if (a_font->CalcTextSizeA(a_fs, FLT_MAX, 0.0f, t.c_str()).x > a_side) {
				while (!t.empty() && a_font->CalcTextSizeA(a_fs, FLT_MAX, 0.0f, (t + "...").c_str()).x > a_side) {
					while (!t.empty()) {  // one whole UTF-8 character
						const auto c = static_cast<unsigned char>(t.back());
						t.pop_back();
						if ((c & 0xC0) != 0x80) break;
					}
				}
				while (!t.empty() && t.back() == ' ') t.pop_back();
				t += "...";
			}
			const ImVec2 ts = a_font->CalcTextSizeA(a_fs, FLT_MAX, 0.0f, t.c_str());
			const float  x = a_p0.x + std::max(0.0f, (a_side - ts.x) * 0.5f);
			a_dl->PushClipRect(ImVec2(a_p0.x - 1.0f, a_p0.y), ImVec2(a_p0.x + a_side + 1.0f, a_p0.y + a_fs + 4.0f), true);
			DrawShadowText(a_dl, a_font, a_fs, ImVec2(x, a_p0.y + 1.0f), ColWithAlpha(a_w.style.textColor, a_alpha), true, t.c_str());
			a_dl->PopClipRect();
		}

		void DrawEquipSquares(ImDrawList* a_dl, const HudWidgetConfig& a_w, ImVec2 a_min, float a_alpha,
			const Game::EquippedSlotInfo& a_l, const Game::EquippedSlotInfo& a_r, const Game::EquippedSlotInfo& a_v, const Game::EquippedSlotInfo& a_a)
		{
			const auto& o = a_w.itemOpts;
			const float sc = std::clamp(a_w.scale, 0.4f, 3.0f);  // as the widget's box
			const float side = std::clamp(o.iconSize, 20.0f, 120.0f) * sc;
			const float gap = std::max(0.0f, o.slotSpacing) * sc;
			ImFont*     font = ImGui::GetFont();
			const float fs = std::clamp(side * 0.24f, 9.0f, 18.0f) * std::clamp(a_w.style.fontScale, 0.6f, 1.6f);
			const float capH = o.showNames ? fs + 4.0f : 0.0f;
			struct E { const Game::EquippedSlotInfo* s; const char* tag; };
			E list[4] = { { &a_l, UI::Tr("L", "Л") }, { &a_r, UI::Tr("R", "П") }, { &a_v, UI::Tr("V", "Г") }, { &a_a, "" } };
			const int n = a_a.valid ? 4 : 3;
			// a bow / two-handed weapon is reported in both hands: the left square shows it faint, no name
			const bool twoHanded = a_l.valid && a_r.valid && a_r.isTwoHanded && a_l.localFormId == a_r.localFormId && a_l.pluginName == a_r.pluginName;
			for (int i = 0; i < n; ++i) {
				const auto&  s = *list[i].s;
				const ImVec2 p0 = o.vertical ? ImVec2(a_min.x, a_min.y + i * (side + gap + capH)) : ImVec2(a_min.x + i * (side + gap), a_min.y);
				const ImVec2 p1(p0.x + side, p0.y + side);
				SquareFrame(a_dl, a_w, p0, p1, a_alpha, false);
				if (i == 0 && twoHanded) {
					DrawSlotIcon(a_dl, a_w, s, ImVec2(p0.x + side * 0.1f, p0.y + side * 0.1f), ImVec2(p1.x - side * 0.1f, p1.y - side * 0.1f), ColWithAlpha(DefaultIconTint(s.icon), a_alpha * 0.25f), a_alpha * 0.25f, LightPlate(a_w));
					if (o.showKeys && list[i].tag[0]) SquareBadge(a_dl, font, fs, ImVec2(p0.x + 2.0f, p1.y - 2.0f), false, false, list[i].tag, a_alpha);
					continue;
				}
				if (s.valid) {
					DrawSlotIcon(a_dl, a_w, s, ImVec2(p0.x + side * 0.1f, p0.y + side * 0.1f), ImVec2(p1.x - side * 0.1f, p1.y - side * 0.1f), ColWithAlpha(DefaultIconTint(s.icon), a_alpha), a_alpha, LightPlate(a_w));
				}
				// a shout recharging: the square darkens from the top, seconds in the middle
				if (s.isShout && s.cooldownRem > 0.05f) {
					const float f = std::clamp(s.cooldownRem / std::max(0.1f, s.cooldownMax), 0.0f, 1.0f);
					a_dl->AddRectFilled(p0, ImVec2(p1.x, p0.y + side * f), IM_COL32(0, 0, 0, static_cast<int>(150 * a_alpha)), 2.0f);
					char cd[16];
					std::snprintf(cd, sizeof(cd), "%.0f", std::ceil(s.cooldownRem));
					const ImVec2 ts = font->CalcTextSizeA(fs * 1.2f, FLT_MAX, 0.0f, cd);
					DrawShadowText(a_dl, font, fs * 1.2f, ImVec2(p0.x + (side - ts.x) * 0.5f, p0.y + (side - ts.y) * 0.5f), ColWithAlpha(a_w.style.textColor, a_alpha), true, cd);
				}
				if (s.isWeapon && s.isEnchanted && o.showChargeBar) {
					const float cp = std::clamp(s.chargeCur / std::max(1.0f, s.chargeMax), 0.0f, 1.0f);
					a_dl->AddRectFilled(ImVec2(p0.x + 3.0f, p1.y - 4.0f), ImVec2(p1.x - 3.0f, p1.y - 2.0f), IM_COL32(0, 0, 0, static_cast<int>(170 * a_alpha)));
					a_dl->AddRectFilled(ImVec2(p0.x + 3.0f, p1.y - 4.0f), ImVec2(p0.x + 3.0f + (side - 6.0f) * cp, p1.y - 2.0f), ColWithAlpha(ImVec4(0.45f, 0.62f, 1.0f, 1.0f), a_alpha));
				}
				if (o.showKeys && list[i].tag[0]) SquareBadge(a_dl, font, fs, ImVec2(p0.x + 2.0f, p1.y - 2.0f), false, false, list[i].tag, a_alpha);
				if (s.valid && s.isAmmo && o.showAmmoCount) {
					char c[24];
					std::snprintf(c, sizeof(c), "%d", s.ammoCount);
					SquareBadge(a_dl, font, fs, ImVec2(p1.x - 2.0f, p1.y - 2.0f), true, true, c, a_alpha);
				} else if (s.valid && s.isSpell && o.showMagickaCost && s.magickaCost > 0.0f) {
					char c[24];
					std::snprintf(c, sizeof(c), "%.0f", s.magickaCost);
					const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, c);
					DrawShadowText(a_dl, font, fs, ImVec2(p1.x - ts.x - 3.0f, p0.y + 2.0f), ColWithAlpha(ImVec4(0.55f, 0.72f, 1.0f, 1.0f), a_alpha), true, c);
				}
				if (o.showNames) SquareCaption(a_dl, a_w, font, fs, ImVec2(p0.x, p1.y + 1.0f), side, s.valid ? s.name : std::string("-"), a_alpha);
			}
		}

		void DrawQuickSlotBarWidget(ImDrawList* a_dl, const HudWidgetConfig& a_w, ImVec2 a_min, float a_alpha, bool a_preview)
		{
			auto*       qs = Game::QuickSlots::GetSingleton();
			qs->RequestRefresh();
			const auto  views = qs->Views();
			const auto  cfg = Core::ConfigManager::GetSingleton()->Get();
			const auto& o = a_w.itemOpts;
			const float sc = std::clamp(a_w.scale, 0.4f, 3.0f);  // as the widget's box
			const float side = std::clamp(o.iconSize, 20.0f, 120.0f) * sc;
			const float gap = std::max(0.0f, o.slotSpacing) * sc;
			ImFont*     font = ImGui::GetFont();
			const float fs = std::clamp(side * 0.24f, 9.0f, 18.0f) * std::clamp(a_w.style.fontScale, 0.6f, 1.6f);
			const float capH = o.showNames ? fs + 4.0f : 0.0f;
			const int   first = std::clamp(o.quickFirst, 0, Game::QuickSlots::kCount - 1);
			const int   last = std::min(Game::QuickSlots::kCount, first + std::clamp(o.quickCount, 1, Game::QuickSlots::kCount));
			int         k = 0;
			for (int i = first; i < last; ++i) {
				const auto& v = views[static_cast<std::size_t>(i)];
				if (!v.id && !o.showEmpty && !a_preview) continue;
				const ImVec2 p0 = o.vertical ? ImVec2(a_min.x, a_min.y + k * (side + gap + capH)) : ImVec2(a_min.x + k * (side + gap), a_min.y);
				const ImVec2 p1(p0.x + side, p0.y + side);
				++k;
				SquareFrame(a_dl, a_w, p0, p1, a_alpha, v.equipped);
				if (v.id) {
					const float  fade = v.missing ? 0.35f : 1.0f;
					const ImVec2 i0(p0.x + side * 0.07f, p0.y + side * 0.07f), i1(p1.x - side * 0.07f, p1.y - side * 0.07f);
					if (!(o.use3DIcons && cfg.inventory3DIcons && IconRenderer::GetSingleton()->DrawSprite(a_dl, v.sprite, i0, i1, a_alpha * fade, LightPlate(a_w)))) {
						const float pad = side * 0.12f;
						IconRenderer::GetSingleton()->DrawIcon(a_dl, v.icon, ImVec2(p0.x + pad, p0.y + pad), ImVec2(p1.x - pad, p1.y - pad),
							ColWithAlpha(DefaultIconTint(v.icon), a_alpha * fade), a_alpha * fade);
					}
				}
				const std::uint32_t key = cfg.quickKeys[static_cast<std::size_t>(i)];
				if (o.showKeys && key) {
					SquareBadge(a_dl, font, fs, ImVec2(p0.x + 2.0f, p1.y - 2.0f), false, false, Utils::KeyCodes::FormatKeyCap(static_cast<int>(key)).c_str(), a_alpha);
				}
				if (o.showCounts && v.id && v.count >= 0) {
					char c[24];
					if (v.count >= 10000) std::snprintf(c, sizeof(c), "%dk", v.count / 1000);
					else std::snprintf(c, sizeof(c), "%d", v.count);
					SquareBadge(a_dl, font, fs, ImVec2(p1.x - 2.0f, p1.y - 2.0f), true, true, c, a_alpha);
				}
				if (o.showNames) SquareCaption(a_dl, a_w, font, fs, ImVec2(p0.x, p1.y + 1.0f), side, v.name, a_alpha);
			}
		}

		// ---- the loadout cross, drawn as the Tab menu: four diamonds (shout on top, the hands at the sides,
		// ammo below) with the Tab menu skin's gradient, a double edge and knots at the outer tips, a small
		// emblem in the middle. The colours follow the Tab menu skin (which follows the window skin).
		void DrawLoadoutCross(ImDrawList* a_dl, const HudWidgetConfig& a_w, ImVec2 a_c, float a_size, float a_alpha,
			const Game::EquippedSlotInfo& a_top, const Game::EquippedSlotInfo& a_left, const Game::EquippedSlotInfo& a_right,
			const Game::EquippedSlotInfo& a_bottom)
		{
			const auto& sk = UI::TS();
			auto        col = [&](const ImVec4& c, float a) { return UI::SkinCol(c, a * a_alpha); };
			const float R = std::max(12.0f, a_size * 0.19f);    // a diamond's half-diagonal
			const float D = R * 1.24f;                          // from the middle to a diamond's centre
			const float k = R / 40.0f;
			ImFont*     font = ImGui::GetFont();
			const float fs = std::clamp(R * 0.36f, 9.0f, 22.0f) * std::clamp(a_w.style.fontScale, 0.6f, 1.6f);

			auto quad = [](ImVec2 c, float r) {
				return std::array<ImVec2, 4>{ ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y) };
			};

			// the emblem in the middle: a small diamond in a ring
			{
				const float r = std::max(2.5f, 0.16f * R);
				const auto  q = quad(a_c, r);
				a_dl->AddConvexPolyFilled(q.data(), 4, col(sk.tweenEmblem, 1.0f));
				a_dl->AddCircle(a_c, r * 1.9f, col(sk.tweenEmblem, 0.6f), 20, std::max(1.0f, k));
			}

			struct Slot
			{
				const Game::EquippedSlotInfo* info;
				ImVec2                        dir;
			};
			const Slot slots[4] = { { &a_top, ImVec2(0, -1) }, { &a_left, ImVec2(-1, 0) }, { &a_right, ImVec2(1, 0) }, { &a_bottom, ImVec2(0, 1) } };
			for (const auto& sl : slots) {
				const auto&  e = *sl.info;
				const ImVec2 c(std::floor(a_c.x + sl.dir.x * D), std::floor(a_c.y + sl.dir.y * D));
				const bool   on = e.valid;
				const float  fa = on ? 1.0f : 0.55f;
				const ImVec4 edge = sk.tweenPlateEdge;

				// a soft glow round a filled slot, as the chosen plate of the Tab menu (weaker)
				if (on && sk.tweenGlow > 0.01f) {
					for (int i = 3; i >= 1; --i) {
						const auto g = quad(c, R + static_cast<float>(i) * 2.0f * k);
						a_dl->AddPolyline(g.data(), 4, col(sk.tweenPlateEdgeActive, 0.05f * sk.tweenGlow * (4 - i) / 3.0f), ImDrawFlags_Closed, 2.2f * k);
					}
				}
				// the body: the plate's gradient, top to bottom
				const auto p = quad(c, R);
				const int  v0 = a_dl->VtxBuffer.Size;
				a_dl->AddConvexPolyFilled(p.data(), 4, col(sk.tweenPlateTop, fa));
				const int v1 = a_dl->VtxBuffer.Size;
				ImGui::ShadeVertsLinearColorGradientKeepAlpha(a_dl, v0, v1, ImVec2(c.x, c.y - R), ImVec2(c.x, c.y + R),
					UI::SkinCol(sk.tweenPlateTop, 1.0f), UI::SkinCol(sk.tweenPlateBottom, 1.0f));
				// the double edge
				a_dl->AddPolyline(p.data(), 4, col(edge, fa), ImDrawFlags_Closed, std::max(1.0f, 1.6f * k));
				const auto in = quad(c, R - 4.0f * k);
				a_dl->AddPolyline(in.data(), 4, col(edge, 0.35f * fa), ImDrawFlags_Closed, 1.0f);
				// a knot beyond the outer tip
				if (sk.tweenShowOrnaments) {
					const ImVec2 tip(c.x + sl.dir.x * R, c.y + sl.dir.y * R);
					const ImVec2 kc(tip.x + sl.dir.x * 7.0f * k, tip.y + sl.dir.y * 7.0f * k);
					const auto   kq = quad(kc, 2.8f * k);
					a_dl->AddConvexPolyFilled(kq.data(), 4, col(edge, 0.9f * fa));
					a_dl->AddLine(ImVec2(kc.x + sl.dir.x * 4 * k, kc.y + sl.dir.y * 4 * k), ImVec2(kc.x + sl.dir.x * 9 * k, kc.y + sl.dir.y * 9 * k),
						col(edge, 0.45f * fa), 1.0f);
				}
				if (!on) continue;

				// the icon, in the square that fits the diamond
				const float  half = R * 0.52f;
				const bool   cooling = e.isShout && e.cooldownRem > 0.05f;
				const float  ia = cooling ? 0.4f : 1.0f;
				DrawSlotIcon(a_dl, a_w, e, ImVec2(c.x - half, c.y - half), ImVec2(c.x + half, c.y + half), ColWithAlpha(DefaultIconTint(e.icon), a_alpha * ia), a_alpha * ia, false);

				// the enchantment's charge: along the two lower edges, left tip to right tip
				if (e.isWeapon && e.isEnchanted && a_w.itemOpts.showChargeBar && e.chargeMax > 0.0f) {
					const float  cp = std::clamp(e.chargeCur / e.chargeMax, 0.0f, 1.0f);
					const ImVec2 l(c.x - R + 3 * k, c.y), m(c.x, c.y + R - 3 * k), r(c.x + R - 3 * k, c.y);
					const ImU32  fc = ColWithAlpha(a_w.style.fillColorStart, a_alpha);
					const float  th = std::max(2.0f, 2.6f * k);
					a_dl->AddLine(l, m, col(sk.tweenPlateBottom, 1.0f), th + 1.0f);
					a_dl->AddLine(m, r, col(sk.tweenPlateBottom, 1.0f), th + 1.0f);
					if (cp <= 0.5f) {
						const float t = cp * 2.0f;
						a_dl->AddLine(l, ImVec2(l.x + (m.x - l.x) * t, l.y + (m.y - l.y) * t), fc, th);
					} else {
						const float t = (cp - 0.5f) * 2.0f;
						a_dl->AddLine(l, m, fc, th);
						a_dl->AddLine(m, ImVec2(m.x + (r.x - m.x) * t, m.y + (r.y - m.y) * t), fc, th);
					}
				}
				// the shout's cooldown: seconds in the middle
				if (cooling) {
					char cb[16];
					std::snprintf(cb, sizeof(cb), "%.0f", std::ceil(e.cooldownRem));
					const ImVec2 ts = font->CalcTextSizeA(fs * 1.1f, FLT_MAX, 0.0f, cb);
					DrawShadowText(a_dl, font, fs * 1.1f, ImVec2(std::floor(c.x - ts.x * 0.5f), std::floor(c.y - ts.y * 0.5f)),
						col(sk.tweenTextActive, 1.0f), true, cb);
				}
				// arrows: the count under the icon, near the lower tip
				if (e.isAmmo && a_w.itemOpts.showAmmoCount) {
					char cb[16];
					std::snprintf(cb, sizeof(cb), "%d", e.ammoCount);
					const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, cb);
					const ImVec2 tp(std::floor(c.x - ts.x * 0.5f), std::floor(c.y + R * 0.5f - ts.y * 0.5f));
					DrawShadowText(a_dl, font, fs, tp, col(sk.tweenTextActive, 1.0f), true, cb);
				}
				// names, outward (left of the left hand, right of the right one, above / below the others)
				if (a_w.itemOpts.showNames && !e.name.empty()) {
					const ImVec2 ts = font->CalcTextSizeA(fs * 0.9f, FLT_MAX, 0.0f, e.name.c_str());
					ImVec2       tp;
					if (sl.dir.x < 0) tp = ImVec2(c.x - R - 16 * k - ts.x, c.y - ts.y * 0.5f);
					else if (sl.dir.x > 0) tp = ImVec2(c.x + R + 16 * k, c.y - ts.y * 0.5f);
					else if (sl.dir.y < 0) tp = ImVec2(c.x - ts.x * 0.5f, c.y - R - 16 * k - ts.y);
					else tp = ImVec2(c.x - ts.x * 0.5f, c.y + R + 16 * k);
					DrawShadowText(a_dl, font, fs * 0.9f, ImVec2(std::floor(tp.x), std::floor(tp.y)), col(sk.tweenText, 1.0f), true, e.name.c_str());
				}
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

			if (a_w.itemOpts.displayMode == DisplayMode::SlotSquares) {
				DrawEquipSquares(a_dl, a_w, a_min, a_alpha, lSlot, rSlot, zSlot, aSlot);
				return;
			}

			const bool isCross = (a_w.itemOpts.displayMode == DisplayMode::DiamondCross ||
			                      a_w.itemOpts.slotTarget == EquipSlotTarget::LoadoutCross);

			if (isCross) {
				const float w = a_max.x - a_min.x;
				const float h = a_max.y - a_min.y;
				const float cx = (a_min.x + a_max.x) * 0.5f;
				const float cy = (a_min.y + a_max.y) * 0.5f;

				DrawLoadoutCross(a_dl, a_w, ImVec2(cx, cy), std::min(w, h), a_alpha, zSlot, lSlot, rSlot, aSlot);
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
			std::size_t            a_count,
			std::size_t            a_badLine = SIZE_MAX,  // of this line, what is from a_badFrom on is red
			std::size_t            a_badFrom = 0)
		{
			const BarPrimitives::TextOnPanel plate(a_w.style.bgColor, a_alpha);
			const float round = (a_w.barShape == BarShape::Rounded) ? a_w.style.rounding : 0.0f;
			a_dl->AddRectFilled(a_min, a_max, ColWithAlpha(a_w.style.bgColor, a_alpha), round);
			if (a_w.style.borderThickness > 0.05f) {
				a_dl->AddRect(a_min, a_max, ColWithAlpha(a_w.style.borderColor, a_alpha), round, 0, a_w.style.borderThickness);
			}
			a_dl->PushClipRect(ImVec2(a_min.x + 4.0f, a_min.y + 3.0f), ImVec2(a_max.x - 4.0f, a_max.y - 3.0f), true);
			ImFont* font = ImGui::GetFont();
			float   fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.90f, 0.55f, 2.0f);
			// every line that is on fits: the text gets smaller rather than a line cut off at the bottom
			std::size_t shown = 0;
			for (std::size_t i = 0; i < a_count; ++i) {
				if (a_lines[i] && a_lines[i][0] != '\0') ++shown;
			}
			const float availH = (a_max.y - a_min.y) - 9.0f;
			if (shown > 0 && static_cast<float>(shown) * (fontSize + 4.0f) > availH) {
				fontSize = std::max(ImGui::GetFontSize() * 0.5f, availH / static_cast<float>(shown) - 4.0f);
			}
			const float availW = (a_max.x - a_min.x) - 18.0f;
			auto        popChar = [](std::string& a_s) {  // one whole UTF-8 character off the end
				while (!a_s.empty()) {
					const auto c = static_cast<unsigned char>(a_s.back());
					a_s.pop_back();
					if ((c & 0xC0) != 0x80) break;
				}
			};
			float       y = a_min.y + 6.0f;
			std::string line;
			for (std::size_t i = 0; i < a_count; ++i) {
				if (!a_lines[i] || a_lines[i][0] == '\0' || y + fontSize > a_max.y - 2.0f) continue;
				// a line too long for the box ends in "..."
				line = a_lines[i];
				if (font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, line.c_str()).x > availW) {
					while (!line.empty() && font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, (line + "...").c_str()).x > availW) popChar(line);
					while (!line.empty() && line.back() == ' ') line.pop_back();
					line += "...";
				}
				DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + 9.0f, y), a_cols[i], a_w.style.showTextShadow, line.substr(0, i == a_badLine ? a_badFrom : std::string::npos).c_str());
				if (i == a_badLine && a_badFrom < line.size()) {
					const float before = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, line.c_str(), line.c_str() + a_badFrom).x;
					DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + 9.0f + before, y), ColWithAlpha(UI::Theme::kBad, a_alpha), a_w.style.showTextShadow, line.c_str() + a_badFrom);
				}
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
			const auto& ko = a_w.kindOpts;
			if (!ko.showSummons) std::erase_if(list, [](const Game::CompanionInfo& c) { return c.isSummon; });
			if (ko.maxRows > 0 && static_cast<int>(list.size()) > ko.maxRows) list.resize(static_cast<std::size_t>(ko.maxRows));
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

			const float gapY = ko.rowSpacing >= 0.0f ? ko.rowSpacing : 5.0f;
			for (const auto& c : list) {
				if (y + rowH > a_max.y - 2.0f) break;
				const float pct = std::clamp(c.hpCur / std::max(1.0f, c.hpMax), 0.0f, 1.0f);
				char rBuf[32];
				if (a_w.style.showValueNumbers) std::snprintf(rBuf, sizeof(rBuf), "%.0f/%.0f", c.hpCur, c.hpMax);
				else if (a_w.style.showPercent) std::snprintf(rBuf, sizeof(rBuf), "%.0f%%", pct * 100.0f);
				else rBuf[0] = '\0';
				const ImVec4 c0 = c.isSummon ? ImVec4(0.68f, 0.44f, 0.96f, 1.0f) : a_w.style.fillColorStart;
				const ImVec4 c1 = c.isSummon ? ImVec4(0.40f, 0.20f, 0.68f, 1.0f) : a_w.style.fillColorEnd;
				BarPrimitives::DrawProgressBar(a_dl, rowCfg, ImVec2(a_min.x + 6.0f, y), ImVec2(a_min.x + 6.0f + w, y + rowH),
					a_alpha, pct, pct, c0, c1, ko.showName ? c.name.c_str() : "", rBuf,
					!ko.showIcons ? IconId::None : (c.isSummon ? IconId::Summon : IconId::Companion));
				y += rowH + gapY;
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
			const BarPrimitives::TextOnPanel plate(a_w.style.bgColor, a_alpha * 0.82f);
			std::vector<Game::LootNotification> list = a_notes;
			if (list.empty() && a_preview) {
				list.push_back({ "Ebony Ingot", 2, IconId::LootBag, 0, "", 0.2f, 4.5f });
				list.push_back({ "Potion of Ultimate Healing", 1, IconId::Potion, 0, "", 0.8f, 4.5f });
				list.push_back({ "Gold", 145, IconId::Gold, 0, "", 1.4f, 4.5f });
			}
			const auto& ko = a_w.kindOpts;
			// the list holds the newest first: the newest rows are kept, then put in the order asked for
			if (ko.maxRows > 0 && static_cast<int>(list.size()) > ko.maxRows) list.resize(static_cast<std::size_t>(ko.maxRows));
			if (!ko.newestFirst) std::reverse(list.begin(), list.end());
			ImFont*     font = ImGui::GetFont();
			const float fontSize = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale * 0.88f, 0.55f, 1.8f);
			const float icoSz = ko.showIcons ? std::clamp(fontSize + 4.0f, 14.0f, 26.0f) : 0.0f;
			const float rowH = std::max(fontSize, icoSz) + (ko.rowSpacing >= 0.0f ? ko.rowSpacing : 7.0f);
			const float left = a_min.x + 8.0f, width = std::max(40.0f, a_max.x - 8.0f - left);
			auto messageText = [](const Game::LootNotification& a_n) { return a_n.count > 1 ? std::format("{} (x{})", a_n.text, a_n.count) : a_n.text; };
			// the lines of a message: a_line(from, to)
			auto wrap = [&](const std::string& a_text, auto&& a_line) {
				const char* p = a_text.c_str();
				const char* end = p + a_text.size();
				while (p < end) {
					const char* cut = font->CalcWordWrapPosition(fontSize, p, end, width);
					if (cut == p && *p != '\n') cut = p + ImTextCountUtf8BytesFromChar(p, end);  // not even a letter fits
					if (!a_line(p, cut, end)) return;
					p = cut;
					while (p < end && *p == ' ') ++p;
					if (p < end && *p == '\n') ++p;
				}
			};
			// a script's message is shown whole: the box grows for the newest one, from the edge it is anchored to
			if (const auto it = std::ranges::find_if(list, [](const auto& n) { return n.message && n.whole; }); it != list.end()) {
				int lines = 0;
				wrap(messageText(*it), [&](const char*, const char*, const char*) { return ++lines < 40; });
				const float more = 6.0f + static_cast<float>(lines) * fontSize * 1.12f + 8.0f - (a_max.y - a_min.y);
				if (more > 0.0f) {
					const float screen = ImGui::GetIO().DisplaySize.y;
					const bool  up = a_w.anchor == AnchorPoint::BottomLeft || a_w.anchor == AnchorPoint::BottomCenter || a_w.anchor == AnchorPoint::BottomRight;
					if (up) a_min.y -= more;
					else a_max.y += more;
					const float shift = a_max.y > screen - 4.0f ? screen - 4.0f - a_max.y : a_min.y < 4.0f ? 4.0f - a_min.y : 0.0f;
					a_min.y += shift;
					a_max.y += shift;
				}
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
			float y = a_min.y + 6.0f;

			for (const auto& n : list) {
				if (y + rowH > a_max.y - 2.0f) break;
				const float remFrac = 1.0f - std::clamp(n.ageSec / std::max(0.5f, n.durationSec), 0.0f, 1.0f);
				const float rowAlpha = a_alpha * std::clamp(remFrac / 0.25f, 0.0f, 1.0f);
				if (n.message) {
					// the game's words in up to four lines, a script's all of them
					int       k = 0;
					const int most = n.whole ? 40 : 4;
					wrap(messageText(n), [&](const char* a_from, const char* a_to, const char*) {
						if (y + fontSize > a_max.y - 2.0f) return false;
						DrawShadowText(a_dl, font, fontSize, ImVec2(left, y), ColWithAlpha(n.color.value_or(a_w.style.textColor), rowAlpha), a_w.style.showTextShadow, std::string(a_from, a_to).c_str());
						y += fontSize * 1.12f;
						return ++k < most;
					});
					y += rowH - std::max(fontSize, icoSz);
					continue;
				}
				if (ko.showIcons) {
					const ImU32 tint = ColWithAlpha(DefaultIconTint(n.icon), rowAlpha);
					IconRenderer::GetSingleton()->DrawIcon(
						a_dl, n.icon,
						ImVec2(a_min.x + 7.0f, y), ImVec2(a_min.x + 7.0f + icoSz, y + icoSz),
						tint, rowAlpha, {}, n.formId, n.pluginName);
				}

				char lineBuf[160];
				if (n.count > 1) std::snprintf(lineBuf, sizeof(lineBuf), "+ %s x%d", n.text.c_str(), n.count);
				else std::snprintf(lineBuf, sizeof(lineBuf), "+ %s", n.text.c_str());

				DrawShadowText(a_dl, font, fontSize, ImVec2(a_min.x + (ko.showIcons ? 12.0f + icoSz : 8.0f), y + (std::max(icoSz, fontSize) - fontSize) * 0.5f),
					ColWithAlpha(a_w.style.textColor, rowAlpha), a_w.style.showTextShadow, lineBuf);
				y += rowH;
			}
			a_dl->PopClipRect();
		}

		// what the game announces: a title with what became of it, the objectives under it, a skill's way to the
		// next level. No frame: a soft band and two lines, so that it reads over any view
		void DrawEventBanner(ImDrawList* a_dl, const HudWidgetConfig& a_w, ImVec2 a_min, ImVec2 a_max, float a_alpha, float a_dt, bool a_preview)
		{
			const BarPrimitives::TextOnPanel plate(a_w.style.bgColor, a_alpha);
			const auto& ko = a_w.kindOpts;
			const unsigned kinds = (ko.evQuests ? 1u : 0u) | (ko.evSkills ? 2u : 0u) | (ko.evWords ? 4u : 0u) | (ko.evPlaces ? 8u : 0u);
			auto           ev = Game::GameEvents::GetSingleton()->Current(a_alpha > 0.05f ? a_dt : 0.0f, kinds, ko.evSeconds);
			if (!ev && a_preview) {
				ev.emplace();
				ev->title = UI::Tr("Bleak Falls Barrow", "Ветреный пик");
				ev->status = UI::Tr("Started", "Начато");
				ev->lines = { { UI::Tr("Retrieve the Dragonstone", "Найти Драконий камень"), "" }, { UI::Tr("Talk to Farengar", "Поговорить с Фаренгаром"), UI::Tr("Completed", "Выполнено") } };
				ev->ageSec = 1.0f;
			}
			if (!ev) return;
			const float in = std::clamp(ev->ageSec / 0.35f, 0.0f, 1.0f), out = std::clamp((ev->lifeSec - ev->ageSec) / 0.6f, 0.0f, 1.0f);
			const float show = in * in * (3.0f - 2.0f * in) * out;
			const float alpha = a_alpha * show;
			if (alpha <= 0.01f) return;

			ImFont*     font = ImGui::GetFont();
			const float base = ImGui::GetFontSize() * std::clamp(a_w.style.fontScale * a_w.scale, 0.5f, 3.0f);
			const float cx = (a_min.x + a_max.x) * 0.5f, inner = std::max(60.0f, (a_max.x - a_min.x) * 0.86f);
			struct Row
			{
				std::string text;
				float       size;
				ImVec4      col;
				float       gap;  // above it
			};
			std::vector<Row> rows;
			// a text in as many rows as it needs
			const auto add = [&](const std::string& a_text, float a_size, const ImVec4& a_col, float a_gap) {
				const char* p = a_text.c_str();
				const char* end = p + a_text.size();
				while (p < end && rows.size() < 24) {
					const char* cut = font->CalcWordWrapPosition(a_size, p, end, inner);
					if (cut == p) cut = p + std::max(1, ImTextCountUtf8BytesFromChar(p, end));
					rows.push_back({ std::string(p, cut), a_size, a_col, a_gap });
					a_gap = 0.0f;
					p = cut;
					while (p < end && (*p == ' ' || *p == '\n')) ++p;
				}
			};
			const ImVec4 text = a_w.style.textColor, accent = a_w.style.fillColorStart;
			ImVec4       soft = text;
			soft.w *= 0.72f;
			if (!ev->status.empty()) add(ev->status, base * 0.86f, accent, 0.0f);
			if (!ev->title.empty()) add(ev->title, base * 1.45f, text, base * 0.10f);
			bool first = true;
			for (const auto& [line, status] : ev->lines) {
				add(status.empty() ? line : std::format("{}  -  {}", line, status), base, status.empty() ? text : soft, std::exchange(first, false) ? base * 0.45f : base * 0.12f);
			}
			const float barGap = base * 0.55f, barH = std::max(3.0f, base * 0.22f);
			if (ev->levelUp) add(UI::Tr("Level up: choose what to raise in the skills menu", "Новый уровень: выберите, что повысить, в меню навыков"), base * 0.95f, accent, base * 0.35f);
			const float pad = base * 0.65f;
			float       h = pad * 2.0f;
			for (const auto& r : rows) h += r.gap + r.size * 1.14f;
			if (ev->pct >= 0.0f) h += barGap + barH;
			h = std::max(h, a_max.y - a_min.y);
			// it grows away from the edge it is anchored to
			const bool up = a_w.anchor == AnchorPoint::BottomLeft || a_w.anchor == AnchorPoint::BottomCenter || a_w.anchor == AnchorPoint::BottomRight;
			const float slide = (1.0f - in) * base * (up ? 0.8f : -0.8f);
			const float top = (up ? a_max.y - h : a_min.y) + slide, bottom = top + h;

			const ImU32 mid = ColWithAlpha(a_w.style.bgColor, alpha), none = ColWithAlpha(a_w.style.bgColor, 0.0f);
			const auto  whole = [](float a_x) { return HudScale::Pixel() == 1.0f ? std::floor(a_x) : HudScale::Snap(ImVec2(a_x, 0.0f)).x; };
			const float q0 = whole(a_min.x + (a_max.x - a_min.x) * 0.28f), q1 = whole(a_max.x - (a_max.x - a_min.x) * 0.28f);
			a_dl->AddRectFilledMultiColor(ImVec2(a_min.x, top), ImVec2(q0, bottom), none, mid, mid, none);
			a_dl->AddRectFilled(ImVec2(q0, top), ImVec2(q1, bottom), mid);
			a_dl->AddRectFilledMultiColor(ImVec2(q1, top), ImVec2(a_max.x, bottom), mid, none, none, mid);
			if (a_w.style.borderThickness > 0.05f) {
				const float half = (a_max.x - a_min.x) * 0.5f * (0.35f + 0.65f * in), th = std::max(1.0f, a_w.style.borderThickness);
				const ImU32 on = ColWithAlpha(accent, alpha * 0.9f), off = ColWithAlpha(accent, 0.0f);
				for (const float y : { top, bottom - th }) {
					a_dl->AddRectFilledMultiColor(ImVec2(cx - half, y), ImVec2(cx, y + th), off, on, on, off);
					a_dl->AddRectFilledMultiColor(ImVec2(cx, y), ImVec2(cx + half, y + th), on, off, off, on);
				}
			}
			float y = top + pad;
			for (const auto& r : rows) {
				y += r.gap;
				const float w = font->CalcTextSizeA(r.size, FLT_MAX, 0.0f, r.text.c_str()).x;
				DrawShadowText(a_dl, font, r.size, ImVec2(std::floor(cx - w * 0.5f), std::floor(y)), ColWithAlpha(r.col, alpha), a_w.style.showTextShadow, r.text.c_str());
				y += r.size * 1.14f;
			}
			if (ev->pct >= 0.0f) {
				y += barGap;
				const float half = (a_max.x - a_min.x) * 0.26f;
				a_dl->AddRectFilled(ImVec2(cx - half, y), ImVec2(cx + half, y + barH), ColWithAlpha(a_w.style.borderColor, alpha * 0.45f), barH * 0.5f);
				a_dl->AddRectFilled(ImVec2(cx - half, y), ImVec2(cx - half + half * 2.0f * std::clamp(ev->pct, 0.0f, 1.0f), y + barH), ColWithAlpha(accent, alpha), barH * 0.5f);
			}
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
		const auto  pub = showcase_ ? showcase_ : engine->GetPublished();
		if (!pub) return;

		struct OwnFont
		{
			OwnFont() { ImGui::PushFont(nullptr, kFont); }
			~OwnFont() { ImGui::PopFont(); }
		} ownFont;
		const bool atGameSize = !a_editorOpen || gameSize_ || std::chrono::steady_clock::now() < peekUntil_;
		scale_.Prepare(*pub, a_displaySize, atGameSize ? Core::ConfigManager::GetSingleton()->GetHudScaleFast() : 1.0f, a_dt);
		if (scale_.On() && a_editorOpen) a_canDragCanvas = false;

		const HudPreset& preset = pub->preset;
		const auto* cfgMgr = Core::ConfigManager::GetSingleton();
		const bool  snapGrid = cfgMgr->IsSnapToGridFast();
		const float gridSz = cfgMgr->GetGridSizeFast();
		const bool  showGuides = cfgMgr->IsShowGuidesFast();

		const bool  preview = (a_editorOpen && engine->IsPreviewMode()) || showcase_ != nullptr;
		const auto  prevVals = engine->GetPreviewState();
		const auto  selectedId = engine->GetSelectedWidgetId();
		ImDrawList* bg = ImGui::GetBackgroundDrawList();
		auto*       tracker = Game::CombatTracker::GetSingleton();

		const auto activeBoss = pub->needsBoss ? tracker->GetActiveBossCopy() : std::nullopt;
		if (activeBoss) lastBoss_ = activeBoss;  // the bar fades out with the name it had, not as "Boss 0/100"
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

		if (!showcase_) {
			drawn_.clear();
			drawnAt_ = std::chrono::steady_clock::now();
			drawnScreen_ = a_displaySize;
		}
		for (const std::size_t idx : pub->sortedIndices) {
			const auto& w = preset.widgets[idx];
			if (!w.enabled) continue;

			const WidgetRect wr = scale_.Local(w, ComputeWidgetRect(w, a_displaySize, preset.safeZoneMarginX, preset.safeZoneMarginY));
			if (a_editorOpen) {
				hitList_.push_back({ w.id, scale_.Of(w.id).To(wr), w.locked });
			}

			float  curV = 0.0f, maxV = 100.0f, pct = 1.0f;
			char   lBuf[160];
			char   rBuf[96];
			std::snprintf(lBuf, sizeof(lBuf), "%s", WidgetLabel(w.label));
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
				if (w.kindOpts.showName) std::snprintf(lBuf, sizeof(lBuf), "%s", preview ? "Unrelenting Force" : (a_snap.shoutName.empty() ? WidgetLabel(w.label) : a_snap.shoutName.c_str()));
				else lBuf[0] = '\0';
				if (!w.kindOpts.showCooldown) rBuf[0] = '\0';
				else if (curV > 0.05f) std::snprintf(rBuf, sizeof(rBuf), "%.1f%s", curV, UI::Tr("s", "с"));
				else std::snprintf(rBuf, sizeof(rBuf), "%s", UI::Tr("Ready", "Готов"));
			} else if (w.kind == WidgetKind::TargetBar) {
				// in Studio with no target: the sample, not "[Lv.0] 0/0"
				const bool sample = preview || (a_editorOpen && !a_snap.targetValid);
				maxV = sample ? 850.0f : a_snap.targetHpMax;
				curV = sample ? (maxV * prevVals.targetPct) : a_snap.targetHpCur;
				pct = std::clamp(curV / std::max(1.0f, maxV), 0.0f, 1.0f);
				const auto lvl = sample ? 42 : a_snap.targetLevel;
				const char* tname = sample ? "Ancient Dragon" : a_snap.targetName.c_str();
				const bool  boss = sample ? prevVals.targetBoss : a_snap.targetIsBoss;
				const bool  hostile = sample ? prevVals.targetHostile : a_snap.targetHostile;
				{
					const auto& ko = w.kindOpts;
					const char* bossTag = boss ? UI::Tr("Boss ", "Босс ") : "";
					if (ko.showLevel && ko.showName) std::snprintf(lBuf, sizeof(lBuf), "[%s%s%u] %s", bossTag, UI::Tr("Lv.", "Ур."), lvl, tname);
					else if (ko.showLevel) std::snprintf(lBuf, sizeof(lBuf), "[%s%s%u]", bossTag, UI::Tr("Lv.", "Ур."), lvl);
					else if (ko.showName) std::snprintf(lBuf, sizeof(lBuf), "%s", tname);
					else lBuf[0] = '\0';
				}
				if (!hostile && w.kindOpts.recolorFriendly) {
					fillStart = ImVec4(0.30f, 0.78f, 0.46f, 1.0f);
					fillEnd = ImVec4(0.16f, 0.50f, 0.28f, 1.0f);
				}
				formatStandardNums();
			} else if (w.kind == WidgetKind::BossBar) {
				if (const auto& shown = activeBoss || a_editorOpen || preview ? activeBoss : lastBoss_; shown) {
					maxV = shown->hpMax;
					curV = shown->hpCur;
					pct = std::clamp(curV / std::max(1.0f, maxV), 0.0f, 1.0f);
					const auto& ko = w.kindOpts;
					if (ko.showName && ko.showLevel) std::snprintf(lBuf, sizeof(lBuf), "%s (%s%u)", shown->name.c_str(), UI::Tr("Lv.", "Ур."), shown->level);
					else if (ko.showName) std::snprintf(lBuf, sizeof(lBuf), "%s", shown->name.c_str());
					else if (ko.showLevel) std::snprintf(lBuf, sizeof(lBuf), "%s%u", UI::Tr("Lv.", "Ур."), shown->level);
					else lBuf[0] = '\0';
				} else if (preview || a_editorOpen) {
					// in Studio with no boss: the sample, not "Boss 0/100"
					maxV = 2400.0f;
					curV = maxV * prevVals.targetPct;
					pct = prevVals.targetPct;
					const auto& ko = w.kindOpts;
					if (ko.showName && ko.showLevel) std::snprintf(lBuf, sizeof(lBuf), "Alduin, World-Eater (%s50)", UI::Tr("Lv.", "Ур."));
					else if (ko.showName) std::snprintf(lBuf, sizeof(lBuf), "Alduin, World-Eater");
					else if (ko.showLevel) std::snprintf(lBuf, sizeof(lBuf), "%s50", UI::Tr("Lv.", "Ур."));
					else lBuf[0] = '\0';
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
				if (w.kindOpts.showLevel) std::snprintf(lBuf, sizeof(lBuf), "%s%u", UI::Tr("Lv.", "Ур."), preview ? 25u : static_cast<unsigned>(a_snap.playerLevel));
				else lBuf[0] = '\0';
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

			std::optional<API::ExternalWidgetState> extState;
			bool extHiddenByApi = false;
			if (w.kind == WidgetKind::ExternalPluginWidget) {
				extState = API::EleriumApiServer::GetSingleton()->GetWidgetState(w.externalPlugin, w.externalKey);
				if (extState) {
					if (!extState->visible && !preview) extHiddenByApi = true;
					maxV = std::max(0.001f, extState->maxVal);
					curV = extState->curVal;
					pct = (extState->visualKind == EleriumAPI::WidgetVisualKind::TextBadge)
					          ? 1.0f
					          : std::clamp(curV / maxV, 0.0f, 1.0f);
					if (!extState->label.empty()) {
						std::snprintf(lBuf, sizeof(lBuf), "%s", extState->label.c_str());
					}
					if (!extState->textOverride.empty()) {
						std::snprintf(rBuf, sizeof(rBuf), "%s", extState->textOverride.c_str());
					} else if (extState->visualKind != EleriumAPI::WidgetVisualKind::TextBadge) {
						formatStandardNums();
					}
					if (extState->hasColorOverride) {
						fillStart = extState->fillStart;
						fillEnd = extState->fillEnd;
					}
				} else if (preview) {
					curV = 68.0f;
					maxV = 100.0f;
					pct = 0.68f;
					formatStandardNums();
				} else {
					extHiddenByApi = true;
					pct = 0.0f;
					std::snprintf(rBuf, sizeof(rBuf), "offline");
				}
			}

			// Animate fade & phantom bar
			auto& anim = animStates_[w.id];
			const char* hidden = preview ? nullptr
			                     : extHiddenByApi ? (extState ? "hidden_by_plugin" : "plugin_offline")
			                     : API::EleriumApiServer::GetSingleton()->IsWidgetHiddenByApi(w.id) ? "hidden_by_plugin"
			                     : HiddenBecause(w, a_snap, pct, activeBoss.has_value(), !companions.empty());
			// the target the boss bar already shows: one bar, not two
			if (w.kind == WidgetKind::TargetBar && !a_editorOpen && !preview && activeBoss && activeBoss->formId == a_snap.targetFormId) hidden = "shown_by_boss_bar";
			if (!preview && a_editorOpen && w.id == selectedId) {
				hidden = nullptr;
			}
			const bool  wantShow = hidden == nullptr;
			const bool  gone = !wantShow && (extHiddenByApi || GoneBecause(w, a_snap) || std::string_view(hidden) == "hidden_by_plugin" || std::string_view(hidden) == "shown_by_boss_bar");
			const float targetAlpha = wantShow ? w.visibility.maxOpacity : gone ? 0.0f : w.visibility.minOpacity;
			// out of a menu's way at once
			const float fadeRate = (targetAlpha > anim.currentAlpha) ? w.visibility.fadeInSpeed : gone ? std::max(10.0f, w.visibility.fadeOutSpeed) : w.visibility.fadeOutSpeed;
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
			if (!showcase_) {
				auto& d = drawn_[w.id];
				d.scale = scale_.Of(w.id).k;
				d.rect = scale_.Of(w.id).To(wr);
				d.alpha = drawAlpha;
				d.hidden = hidden;
				d.label = lBuf;
				d.text = rBuf;
				d.cur = curV;
				d.max = maxV;
				d.pct = pct;
				d.sample = preview;
				d.bar = w.kind == WidgetKind::HealthBar || w.kind == WidgetKind::MagickaBar || w.kind == WidgetKind::StaminaBar || w.kind == WidgetKind::ShoutCooldown ||
				        w.kind == WidgetKind::TargetBar || w.kind == WidgetKind::BossBar || w.kind == WidgetKind::CustomGlobalBar || w.kind == WidgetKind::ActorValueBar ||
				        w.kind == WidgetKind::SurvivalBar || w.kind == WidgetKind::WeaponChargeBar || w.kind == WidgetKind::OxygenBar || w.kind == WidgetKind::XpProgressBar ||
				        w.kind == WidgetKind::ExternalPluginWidget;
			}
			if (drawAlpha <= 0.01f && !a_editorOpen) continue;

			scale_.Begin(bg, w, wr);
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
			case WidgetKind::ExternalPluginWidget:
				BarPrimitives::DrawProgressBar(
					bg, w, wr.min, wr.max, drawAlpha, anim.smoothPct, anim.phantomPct,
					fillStart, fillEnd, lBuf, rBuf, ResolveIconForBarWidget(w), w.itemOpts.customIconPath);
				break;
			case WidgetKind::CompassStrip: {
				const auto compassSnap = preview
				                             ? Game::CompassTracker::BuildPreviewSnapshot(a_snap.headingDeg)
				                             : Game::CompassTracker::GetSingleton()->GetSnapshotCopy();
				CompassRenderer::DrawCompassStrip(bg, w, wr.min, wr.max, drawAlpha, a_snap.headingDeg,
					preview ? "Whiterun" : std::string_view(a_snap.locationName), compassSnap);
				break;
			}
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
			case WidgetKind::QuickSlotBar:
				DrawQuickSlotBarWidget(bg, w, wr.min, drawAlpha, preview);
				break;
			case WidgetKind::PlayerInfoClock: {
				const bool  enc = a_snap.carryCur > a_snap.carryMax;
				const auto& ko = w.kindOpts;
				char l0[96], l1[96], l2[96];
				l0[0] = l1[0] = l2[0] = '\0';
				const char* timeS = a_snap.gameTimeStr.empty() ? "14:25" : a_snap.gameTimeStr.c_str();
				if (ko.showTime && ko.showLevel) std::snprintf(l0, sizeof(l0), "%s  |  %s%u", timeS, UI::Tr("Lv.", "Ур."), a_snap.playerLevel);
				else if (ko.showTime) std::snprintf(l0, sizeof(l0), "%s", timeS);
				else if (ko.showLevel) std::snprintf(l0, sizeof(l0), "%s%u", UI::Tr("Lv.", "Ур."), a_snap.playerLevel);
				if (ko.showGold && ko.showWeight) {
					std::snprintf(l1, sizeof(l1), "%s: %d  |  %s: %.0f/%.0f", UI::Tr("Gold", "Золото"), a_snap.goldAmount, UI::Tr("Weight", "Вес"), a_snap.carryCur, a_snap.carryMax);
				} else if (ko.showGold) {
					std::snprintf(l1, sizeof(l1), "%s: %d", UI::Tr("Gold", "Золото"), a_snap.goldAmount);
				} else if (ko.showWeight) {
					std::snprintf(l1, sizeof(l1), "%s: %.0f/%.0f", UI::Tr("Weight", "Вес"), a_snap.carryCur, a_snap.carryMax);
				}
				if (ko.showDate) std::snprintf(l2, sizeof(l2), "%s", a_snap.gameDateStr.c_str());
				const char* lines[3] = { l0, l1, l2 };
				// over the limit: the weight is red, not the gold beside it
				const char*       bar = ko.showGold ? std::strstr(l1, "|  ") : nullptr;
				const std::size_t weightAt = bar ? static_cast<std::size_t>(bar - l1) + 3 : 0;
				const ImU32 cols[3] = {
					ColWithAlpha(w.style.fillColorStart, drawAlpha),
					ColWithAlpha(w.style.textColor, drawAlpha),
					ColWithAlpha(UI::Theme::kMuted, drawAlpha)
				};
				DrawInfoPanelLines(bg, w, wr.min, wr.max, drawAlpha, lines, cols, 3, enc && ko.showWeight ? 1 : SIZE_MAX, weightAt);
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
				DrawInfoPanelLines(bg, w, wr.min, wr.max, drawAlpha, lines, cols, w.kindOpts.maxRows > 0 ? static_cast<std::size_t>(std::min(3, w.kindOpts.maxRows)) : 3);
				break;
			}
			case WidgetKind::CompanionBars:
				DrawCompanionBarsWidget(bg, w, wr.min, wr.max, drawAlpha, companions, preview);
				break;
			case WidgetKind::EventBanner:
				DrawEventBanner(bg, w, wr.min, wr.max, drawAlpha, a_dt, preview);
				break;
			case WidgetKind::NotificationFeed:
				DrawNotificationFeedWidget(bg, w, wr.min, wr.max, drawAlpha, tracker->GetNotificationsCopy(), preview);
				break;
			}
			scale_.End();

			// Visual editor wireframe + 8 handles
			if (a_editorOpen && !scale_.On()) {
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
			clicked_.reset();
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
				const std::string at = WidgetAt(mouse);
				clicked_ = at;
				if (at.empty()) engine->SetSelectedWidgetId({});  // an empty place: nothing is selected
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
							if (activeDrag_ != DragHandle::Move && IsSlotSquares(w)) {
								// squares keep square: the handles set the slot size, the box hugs the slots
								const bool west = activeDrag_ == DragHandle::W || activeDrag_ == DragHandle::NW || activeDrag_ == DragHandle::SW;
								const bool east = activeDrag_ == DragHandle::E || activeDrag_ == DragHandle::NE || activeDrag_ == DragHandle::SE;
								const bool north = activeDrag_ == DragHandle::N || activeDrag_ == DragHandle::NW || activeDrag_ == DragHandle::NE;
								const bool south = activeDrag_ == DragHandle::S || activeDrag_ == DragHandle::SW || activeDrag_ == DragHandle::SE;
								SlotSquaresFromBox(w, w.width, w.height, west || east, north || south);
								if (west) newMin.x = newMax.x - w.width * sc;
								if (north) newMin.y = newMax.y - w.height * sc;
							}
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

	std::string HudCanvasRenderer::WidgetAt(ImVec2 a_p) const
	{
		for (auto it = hitList_.rbegin(); it != hitList_.rend(); ++it) {
			const auto& r = it->rect;
			if (a_p.x >= r.min.x - 3.0f && a_p.y >= r.min.y - 3.0f && a_p.x <= r.max.x + 3.0f && a_p.y <= r.max.y + 3.0f) return it->id;
		}
		return {};
	}
}

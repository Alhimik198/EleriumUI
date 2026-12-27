#include "HUD/WorldHudRenderer.h"
#include "HUD/HudCanvasRenderer.h"
#include "Core/Config.h"
#include "Game/CombatTracker.h"
#include "Game/GameTelemetry.h"
#include "HUD/BarPrimitives.h"
#include "HUD/HudLayoutEngine.h"
#include "HUD/IconRenderer.h"
#include "UI/Localization.h"

namespace Elerium::HUD
{
	namespace
	{
		constexpr float kNearClipW = 0.25f;

		ImVec4 ColorForDamageKind(Game::DamageKind a_k, const FloatingDamageConfig& a_cfg) noexcept
		{
			switch (a_k) {
			case Game::DamageKind::Crit: return a_cfg.colorCrit;
			case Game::DamageKind::Sneak: return a_cfg.colorSneak;
			case Game::DamageKind::PowerAttack: return a_cfg.colorPowerAttack;
			case Game::DamageKind::Blocked: return a_cfg.colorBlocked;
			case Game::DamageKind::Fire: return a_cfg.colorFire;
			case Game::DamageKind::Frost: return a_cfg.colorFrost;
			case Game::DamageKind::Shock: return a_cfg.colorShock;
			case Game::DamageKind::Poison: return a_cfg.colorPoison;
			case Game::DamageKind::Magic: return a_cfg.colorShock;
			case Game::DamageKind::Heal: return a_cfg.colorHeal;
			case Game::DamageKind::PlayerTaken: return a_cfg.colorPlayerTaken;
			default: return a_cfg.colorNormal;
			}
		}

		bool RectsOverlap(const ImVec4& a, const ImVec4& b) noexcept
		{
			return a.x < b.z && a.z > b.x && a.y < b.w && a.w > b.y;
		}
	}

	WorldHudRenderer* WorldHudRenderer::GetSingleton()
	{
		static WorldHudRenderer instance;
		return &instance;
	}

	CameraProj WorldHudRenderer::BuildCameraProj(RE::NiCamera* a_cam, float a_viewW, float a_viewH) noexcept
	{
		CameraProj proj{};
		if (!a_cam || a_viewW <= 1.0f || a_viewH <= 1.0f) return proj;

		std::memcpy(proj.worldToCam, a_cam->GetRuntimeData().worldToCam, sizeof(proj.worldToCam));
		proj.port = a_cam->GetRuntimeData2().port;
		proj.viewW = a_viewW;
		proj.viewH = a_viewH;

		const auto  portArr = std::bit_cast<std::array<float, 4>>(proj.port);
		const float wSpan = portArr[1] - portArr[0];
		const float hSpan = portArr[2] - portArr[3];
		proj.portScaleX = (0.5f * wSpan) * a_viewW;
		proj.portBiasX = (portArr[0] + 0.5f * wSpan) * a_viewW;
		proj.portScaleY = -(0.5f * hSpan) * a_viewH;
		proj.portBiasY = (1.0f - (portArr[3] + 0.5f * hSpan)) * a_viewH;
		proj.valid = true;
		return proj;
	}

	bool WorldHudRenderer::ProjectPoint(const CameraProj& a_proj, const RE::NiPoint3& a_pt, ImVec2& a_outScreen) noexcept
	{
		if (!a_proj.valid) return false;
		const auto& m = a_proj.worldToCam;
		const float cx = m[0][0] * a_pt.x + m[0][1] * a_pt.y + m[0][2] * a_pt.z + m[0][3];
		const float cy = m[1][0] * a_pt.x + m[1][1] * a_pt.y + m[1][2] * a_pt.z + m[1][3];
		const float cw = m[3][0] * a_pt.x + m[3][1] * a_pt.y + m[3][2] * a_pt.z + m[3][3];
		if (cw <= kNearClipW) return false;

		const float invW = 1.0f / cw;
		const ImVec2 s(
			(cx * invW) * a_proj.portScaleX + a_proj.portBiasX,
			(cy * invW) * a_proj.portScaleY + a_proj.portBiasY);
		if (s.x < -a_proj.viewW * 0.25f || s.x > a_proj.viewW * 1.25f ||
			s.y < -a_proj.viewH * 0.25f || s.y > a_proj.viewH * 1.25f) {
			return false;
		}
		a_outScreen = s;
		return true;
	}

	void WorldHudRenderer::Render(
		ImDrawList*                       a_dl,
		const Game::HudTelemetrySnapshot& a_snap,
		const WorldHudConfig&             a_cfg,
		ImVec2                            a_displaySize,
		float                             a_dt,
		bool                              a_previewMode,
		int&                              a_outActiveBars,
		int&                              a_outActivePopups)
	{
		a_outActiveBars = 0;
		a_outActivePopups = 0;
		if (!a_dl) return;
		if (!a_previewMode && (!a_snap.inGame || a_snap.hideForMenu)) return;

		elapsedSec_ += a_dt;
		const float size = Core::ConfigManager::GetSingleton()->GetHudScaleFast();  // the whole HUD's; there is room enough here
		auto* tracker = Game::CombatTracker::GetSingleton();
		const CameraProj proj = a_snap.inGame
		                            ? BuildCameraProj(RE::Main::WorldRootCamera(), a_displaySize.x, a_displaySize.y)
		                            : CameraProj{};

		// -------------------------------------------------------------------
		// 1. 3D Floating Actor Health / Stamina / Magicka Bars
		// -------------------------------------------------------------------
		placedBarRects_.clear();
		if (a_cfg.enemyBars.enabled) {
			const auto& eb = a_cfg.enemyBars;
			auto actors = a_snap.inGame ? tracker->GetWorldActorsCopy() : std::vector<Game::WorldActorInfo>{};

			// Sort back-to-front so nearer bars render cleanly on top
			std::ranges::sort(actors, [](const Game::WorldActorInfo& a, const Game::WorldActorInfo& b) {
				return a.distance > b.distance;
			});

			HudWidgetConfig barCfg;
			barCfg.barShape = eb.barShape;
			barCfg.fillDir = FillDirection::LeftToRight;
			barCfg.textLayout = TextLayout::None;
			barCfg.style.bgColor = eb.bgColor;
			barCfg.style.borderColor = eb.borderColor;
			barCfg.style.borderThickness = 1.1f;
			barCfg.style.rounding = 3.0f;
			barCfg.style.skewDeg = -12.0f;
			barCfg.style.enablePhantom = eb.showPhantomTrail;

			ImFont*     font = ImGui::GetFont();
			const float baseFont = HudCanvasRenderer::kFont * size;

			bool                targetShown = false;
			std::vector<ImVec4> hudBars;  // where the HUD drew them in the last frame
			for (const auto& w : HudLayoutEngine::GetSingleton()->GetPublished()->preset.widgets) {
				if (!w.enabled || (w.kind != WidgetKind::TargetBar && w.kind != WidgetKind::BossBar && w.kind != WidgetKind::CompassStrip)) continue;
				const auto& all = HudCanvasRenderer::GetSingleton()->LastDrawn();
				const auto  it = all.find(w.id);
				if (it == all.end() || it->second.alpha < 0.05f) continue;
				targetShown |= w.kind == WidgetKind::TargetBar;
				const auto& r = it->second.rect;
				if (r.min.y > a_displaySize.y * 0.5f) continue;  // those at the top only
				const float words = w.textLayout == TextLayout::Above ? 22.0f * it->second.scale : 0.0f;
				hudBars.emplace_back(r.min.x, r.min.y - words, r.max.x, r.max.y);
			}

			std::ranges::sort(hudBars, {}, &ImVec4::y);
			const std::string bossTag = std::format("[{}] ", UI::Tr("Boss", "Босс"));
			auto drawOneActorBar = [&](const Game::WorldActorInfo& a_act, ImVec2 a_headPx, float a_distScale) {
				const float bw = eb.barWidth * a_distScale * size;
				const float bh = eb.barHeight * a_distScale * size;
				ImVec4 rect(a_headPx.x - bw * 0.5f, a_headPx.y - bh, a_headPx.x + bw * 0.5f, a_headPx.y);

				// a near enemy's bar at the top of the screen goes under what the HUD has there; the target's own, shown
				// up there already, is left out
				{
					const float words = (eb.showName || eb.showLevel ? 18.0f : 2.0f) * size;
					float       down = std::max(0.0f, words + 2.0f - rect.y);  // not over the edge either
					for (const auto& hb : hudBars) {
						if (RectsOverlap(ImVec4(rect.x, rect.y + down - words, rect.z, rect.w + down), hb)) down = hb.w + words + 4.0f - rect.y;
					}
					if (down > 0.0f && targetShown && a_act.formId == a_snap.targetFormId) return;
					// a head far above the screen is not brought down
					if (down > 0.0f && rect.w < 0.0f) return;
					rect.y += down;
					rect.w += down;
				}
				// Vertical de-overlap with previously placed actor bars
				for (int iter = 0; iter < 4; ++iter) {
					bool hit = false;
					for (const auto& pr : placedBarRects_) {
						if (RectsOverlap(rect, pr)) {
							const float shift = (rect.w - pr.y) + 18.0f * size;
							rect.y -= shift;
							rect.w -= shift;
							hit = true;
						}
					}
					if (!hit) break;
				}
				placedBarRects_.push_back(rect);

				const float pct = std::clamp(a_act.hpCur / std::max(1.0f, a_act.hpMax), 0.0f, 1.0f);
				auto& anim = actorAnims_[a_act.formId];
				if (elapsedSec_ - anim.lastSeenSec > 3.0f) {
					anim.smoothPct = pct;
					anim.phantomPct = pct;
				}
				anim.lastSeenSec = elapsedSec_;
				anim.smoothPct += (pct - anim.smoothPct) * std::min(1.0f, a_dt * 18.0f);
				if (anim.smoothPct >= anim.phantomPct) {
					anim.phantomPct = anim.smoothPct;
					anim.phantomHold = 0.35f;
				} else if (anim.phantomHold > 0.0f) {
					anim.phantomHold = std::max(0.0f, anim.phantomHold - a_dt);
				} else {
					anim.phantomPct = std::max(anim.smoothPct, anim.phantomPct - a_dt * 0.9f);
				}

				const ImVec4 c0 = a_act.isTeammate ? eb.allyStart : (a_act.isHostile ? eb.hostileStart : eb.neutralStart);
				const ImVec4 c1 = a_act.isTeammate ? eb.allyEnd : (a_act.isHostile ? eb.hostileEnd : eb.neutralEnd);
				if (a_act.isBoss) {
					barCfg.style.borderColor = eb.bossAccent;
					barCfg.style.borderThickness = 1.6f;
				} else {
					barCfg.style.borderColor = eb.borderColor;
					barCfg.style.borderThickness = 1.1f;
				}

				BarPrimitives::DrawProgressBar(
					a_dl, barCfg,
					ImVec2(rect.x, rect.y), ImVec2(rect.z, rect.w),
					0.94f, anim.smoothPct, anim.phantomPct, c0, c1, "", "");

				// Optional Magicka + Stamina slim sub-bars underneath
				if (eb.showSubBars) {
					const float subH = std::max(2.5f, bh * 0.35f);
					const float mpPct = std::clamp(a_act.mpCur / std::max(1.0f, a_act.mpMax), 0.0f, 1.0f);
					const float spPct = std::clamp(a_act.spCur / std::max(1.0f, a_act.spMax), 0.0f, 1.0f);
					const ImVec2 mpMin(rect.x, rect.w + 2.0f);
					const ImVec2 mpMax(rect.x + bw * 0.49f, rect.w + 2.0f + subH);
					const ImVec2 spMin(rect.x + bw * 0.51f, rect.w + 2.0f);
					const ImVec2 spMax(rect.z, rect.w + 2.0f + subH);
					a_dl->AddRectFilled(mpMin, mpMax, IM_COL32(10, 14, 20, 190));
					a_dl->AddRectFilled(mpMin, ImVec2(mpMin.x + (mpMax.x - mpMin.x) * mpPct, mpMax.y), IM_COL32(60, 145, 245, 235));
					a_dl->AddRectFilled(spMin, spMax, IM_COL32(10, 14, 20, 190));
					a_dl->AddRectFilled(spMin, ImVec2(spMin.x + (spMax.x - spMin.x) * spPct, spMax.y), IM_COL32(60, 210, 115, 235));
				}

				// Name + Level caption above bar
				if (eb.showName || eb.showLevel) {
					char lblBuf[160];
					if (eb.showName && eb.showLevel) {
						std::snprintf(lblBuf, sizeof(lblBuf), "%s%s%u %s",
							a_act.isBoss ? bossTag.c_str() : "", UI::Tr("Lv.", "Ур."), a_act.level, a_act.name.c_str());
					} else if (eb.showLevel) {
						std::snprintf(lblBuf, sizeof(lblBuf), "%s%u", UI::Tr("Lv.", "Ур."), a_act.level);
					} else {
						std::snprintf(lblBuf, sizeof(lblBuf), "%s", a_act.name.c_str());
					}
					const float fSz = baseFont * std::clamp(0.84f * a_distScale, 0.60f, 1.15f);
					const ImVec2 tsz = font->CalcTextSizeA(fSz, FLT_MAX, 0.0f, lblBuf);
					ImU32 nameCol = IM_COL32(244, 246, 250, 245);
					if (a_act.isBoss) {
						nameCol = BarPrimitives::ColWithAlpha(eb.bossAccent, 1.0f);
					} else if (a_act.level >= a_snap.playerLevel + 6) {
						nameCol = IM_COL32(250, 115, 95, 245);
					} else if (a_act.level + 5 <= a_snap.playerLevel) {
						nameCol = IM_COL32(180, 200, 215, 235);
					}
					BarPrimitives::DrawShadowText(
						a_dl, font, fSz, ImVec2(a_headPx.x - tsz.x * 0.5f, rect.y - tsz.y - 2.0f),
						nameCol, true, lblBuf);
				}

				if (eb.showHpNumbers) {
					char hpBuf[48];
					std::snprintf(hpBuf, sizeof(hpBuf), "%.0f / %.0f", a_act.hpCur, a_act.hpMax);
					const float fSz = baseFont * std::clamp(0.76f * a_distScale, 0.55f, 1.05f);
					const ImVec2 hsz = font->CalcTextSizeA(fSz, FLT_MAX, 0.0f, hpBuf);
					const float  yHp = eb.showSubBars ? (rect.w + 8.0f) : (rect.w + 2.0f);
					BarPrimitives::DrawShadowText(
						a_dl, font, fSz, ImVec2(a_headPx.x - hsz.x * 0.5f, yHp),
						IM_COL32(235, 240, 246, 235), true, hpBuf);
				}
				++a_outActiveBars;
			};

			if (proj.valid) {
				// the one the boss bar shows has no second bar over the head
				const auto pub = HudLayoutEngine::GetSingleton()->GetPublished();
				const auto boss = pub && pub->needsBoss ? tracker->GetActiveBossCopy() : std::nullopt;
				for (const auto& act : actors) {
					if (boss && boss->formId == act.formId) continue;
					ImVec2 px{};
					if (!ProjectPoint(proj, act.headWorldPos, px)) continue;
					const float dScale = eb.scaleWithDistance
					                         ? std::clamp(850.0f / std::max(240.0f, act.distance), eb.minScale, eb.maxScale)
					                         : 1.0f;
					drawOneActorBar(act, px, dScale);
				}
			}

			if (a_previewMode && actors.empty()) {
				Game::WorldActorInfo demo;
				demo.formId = 0xDEADBEEFu;
				demo.name = "Draugr Deathlord (3D Preview)";
				demo.level = static_cast<std::uint16_t>(std::max(1, static_cast<int>(a_snap.playerLevel) + 5));
				demo.hpCur = 420.0f;
				demo.hpMax = 650.0f;
				demo.mpCur = 120.0f;
				demo.mpMax = 200.0f;
				demo.spCur = 180.0f;
				demo.spMax = 240.0f;
				demo.isHostile = true;
				demo.isBoss = true;
				drawOneActorBar(demo, ImVec2(a_displaySize.x * 0.5f, a_displaySize.y * 0.28f), 1.0f);
			}
		}

		// Periodically prune stale 3D actor anim state
		if (actorAnims_.size() > 64) {
			for (auto it = actorAnims_.begin(); it != actorAnims_.end();) {
				if (elapsedSec_ - it->second.lastSeenSec > 8.0f) it = actorAnims_.erase(it);
				else ++it;
			}
		}

		// -------------------------------------------------------------------
		// 2. Floating Damage & Healing Numbers
		// -------------------------------------------------------------------
		if (a_cfg.floatingDamage.enabled) {
			const auto& fd = a_cfg.floatingDamage;
			const auto  popups = tracker->GetPopupsCopy();
			ImFont*     font = ImGui::GetFont();
			const float baseFont = HudCanvasRenderer::kFont * size;

			for (const auto& p : popups) {
				ImVec2 screenAnchor{};
				if (p.screenSpaceDemo) {
					screenAnchor = ImVec2(a_displaySize.x * 0.5f, a_displaySize.y * 0.42f);
				} else if (!proj.valid || !ProjectPoint(proj, p.worldPos, screenAnchor)) {
					continue;
				}

				const float progress = std::clamp(p.ageSec / std::max(0.1f, p.durationSec), 0.0f, 1.0f);
				const float alpha = (progress > 0.65f) ? std::clamp((1.0f - progress) / 0.35f, 0.0f, 1.0f) : 1.0f;
				const float popEase = (progress < 0.14f) ? (1.0f + (1.0f - progress / 0.14f) * 0.35f) : 1.0f;
				const float critMul = p.isCrit ? fd.critScaleMul : 1.0f;
				const float fSz = baseFont * fd.fontScale * critMul * popEase;

				// under 1 point (a weak DoT tick): one decimal, not a "0"
				char num[16];
				std::snprintf(num, sizeof(num), std::abs(p.amount) < 0.95f ? "%.1f" : "%.0f", p.amount);
				char buf[32];
				if (p.kind == Game::DamageKind::Heal) {
					std::snprintf(buf, sizeof(buf), "+%s", num);
				} else if (p.kind == Game::DamageKind::Blocked) {
					std::snprintf(buf, sizeof(buf), "(%s)", num);
				} else if (p.isPlayerTarget) {
					std::snprintf(buf, sizeof(buf), "-%s", num);
				} else if (p.isCrit) {
					std::snprintf(buf, sizeof(buf), "%s!", num);
				} else {
					std::snprintf(buf, sizeof(buf), "%s", num);
				}

				const ImVec2 tsz = font->CalcTextSizeA(fSz, FLT_MAX, 0.0f, buf);
				const ImVec2 drawPos(
					screenAnchor.x + p.offsetX - tsz.x * 0.5f,
					screenAnchor.y + p.offsetY - tsz.y * 0.5f);
				const ImVec4 col4 = ColorForDamageKind(p.kind, fd);
				const ImU32  col32 = BarPrimitives::ColWithAlpha(col4, alpha);

				if (fd.showTypeIcon && p.icon != IconId::None) {
					const float icoSz = std::clamp(fSz * 0.85f, 10.0f, 26.0f);
					const ImVec2 iMin(drawPos.x - icoSz - 4.0f, drawPos.y + (tsz.y - icoSz) * 0.5f);
					IconRenderer::GetSingleton()->DrawIcon(
						a_dl, p.icon, iMin, ImVec2(iMin.x + icoSz, iMin.y + icoSz), col32, alpha);
				}

				// Subtle dark outline for high readability in any lighting
				const ImU32 outCol = IM_COL32(6, 8, 12, static_cast<int>(215.0f * alpha));
				a_dl->AddText(font, fSz, ImVec2(drawPos.x - 1.0f, drawPos.y), outCol, buf);
				a_dl->AddText(font, fSz, ImVec2(drawPos.x + 1.0f, drawPos.y), outCol, buf);
				a_dl->AddText(font, fSz, ImVec2(drawPos.x, drawPos.y - 1.0f), outCol, buf);
				a_dl->AddText(font, fSz, ImVec2(drawPos.x, drawPos.y + 1.0f), outCol, buf);
				a_dl->AddText(font, fSz, drawPos, col32, buf);
				++a_outActivePopups;
			}
		}

		// -------------------------------------------------------------------
		// 3. Center Reticle Hit Marker
		// -------------------------------------------------------------------
		if (a_cfg.hitMarker.enabled) {
			const auto hm = tracker->GetHitMarkerState();
			if (hm.remainingSec > 0.001f && hm.totalSec > 0.001f) {
				const float t = std::clamp(hm.remainingSec / hm.totalSec, 0.0f, 1.0f);
				const ImVec4 baseC = hm.isKill ? a_cfg.hitMarker.colorKill
				                               : (hm.isCrit ? a_cfg.hitMarker.colorCrit : a_cfg.hitMarker.colorNormal);
				const ImU32 col = BarPrimitives::ColWithAlpha(baseC, t);
				const ImVec2 ctr(a_displaySize.x * 0.5f, a_displaySize.y * 0.5f);
				const float  inner = 4.0f + (1.0f - t) * 4.0f;
				const float  outer = inner + a_cfg.hitMarker.size * (hm.isCrit ? 1.25f : 1.0f);
				const float  th = a_cfg.hitMarker.thickness;

				a_dl->AddLine(ImVec2(ctr.x - inner, ctr.y - inner), ImVec2(ctr.x - outer, ctr.y - outer), col, th);
				a_dl->AddLine(ImVec2(ctr.x + inner, ctr.y - inner), ImVec2(ctr.x + outer, ctr.y - outer), col, th);
				a_dl->AddLine(ImVec2(ctr.x - inner, ctr.y + inner), ImVec2(ctr.x - outer, ctr.y + outer), col, th);
				a_dl->AddLine(ImVec2(ctr.x + inner, ctr.y + inner), ImVec2(ctr.x + outer, ctr.y + outer), col, th);
			}
		}
	}
}

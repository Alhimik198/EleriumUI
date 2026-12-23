#include "HUD/NifIconRenderer.h"
#include "HUD/IconStore.h"
#include "Utils/SafeStage.h"

#include <NifFile.hpp>

#include <DDSTextureLoader.h>
#include <DirectXMath.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <cfloat>
#include <condition_variable>
#include <deque>

// Modelled on Mesh Rendering Framework (QTR-Modding / Thiago099, GPL-3.0): Mesh::Load (shapes, skinned
// posing, materials, texture slots) and RenderManager (the private device, the shading). Rewritten for
// still item icons: one render per item, no shadows, animation or face morphs.

namespace Elerium::HUD::NifIconRenderer
{
	namespace
	{
		using Microsoft::WRL::ComPtr;

		constexpr UINT        kSize = 512;                 // the render; IconStore crops and scales it down
		constexpr std::size_t kTexBudget = 384ull << 20;   // texture cache (file bytes)
		constexpr std::size_t kMaxFile = 256ull << 20;
		constexpr std::size_t kTexMaxDim = 1024;           // bigger mips are skipped on load

		// ------------------------------------------------------------------ the model, as drawn

		struct Vertex
		{
			float pos[3]{};
			float nrm[3]{ 0.0f, 0.0f, 1.0f };
			float tan[4]{ 1.0f, 0.0f, 0.0f, 1.0f };
			float uv[2]{};
			float col[4]{ 1.0f, 1.0f, 1.0f, 1.0f };
		};

		enum class Alpha
		{
			kOpaque,
			kCutout,
			kBlend,
			kAdditive
		};

		enum Slot : std::size_t
		{
			kDiffuse = 0,
			kNormal = 1,
			kGlow = 2,
			kHeight = 3,
			kEnv = 4,
			kEnvMask = 5,
			kInner = 6,
			kSpecular = 7,
			kSlots = 8
		};

		struct Part
		{
			std::string                    shape;  // lower case
			std::vector<Vertex>            verts;
			std::vector<std::uint16_t>     idx;
			std::array<std::string, kSlots> tex;
			Alpha                          alpha{ Alpha::kOpaque };
			float                          alphaThreshold{ -1.0f };
			float                          materialAlpha{ 1.0f };
			float                          spec[3]{ 1.0f, 1.0f, 1.0f };
			float                          specStrength{ 1.0f };
			float                          gloss{ 16.0f };
			bool                           specEnabled{ true };
			float                          emissive[3]{};
			float                          emissiveMult{ 0.0f };
			bool                           emissiveEnabled{ false };
			float                          envScale{ 0.0f };
			bool                           envEnabled{ false };
			float                          uvScale[2]{ 1.0f, 1.0f };
			float                          uvOffset[2]{};
			bool                           modelSpace{ false };
			bool                           vertexColors{ true };
			bool                           vertexAlpha{ true };
			bool                           unlit{ false };  // BSEffectShaderProperty
			float                          rot[3][3]{ { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };  // shape -> icon space
			float                          depth{ 0.0f };
		};

		struct Model
		{
			std::vector<Part> parts;
			float             center[3]{};
			float             radius{ 0.0f };
		};

		// ------------------------------------------------------------------ the game's files

		std::string Lower(std::string a_s)
		{
			std::ranges::transform(a_s, a_s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_s;
		}

		std::string NormalizePath(std::string a_path, std::string_view a_root)
		{
			std::ranges::replace(a_path, '/', '\\');
			while (a_path.starts_with(".\\")) a_path.erase(0, 2);
			while (!a_path.empty() && a_path.front() == '\\') a_path.erase(a_path.begin());
			std::string low = Lower(a_path);
			if (low.starts_with("data\\")) {
				a_path.erase(0, 5);
				low.erase(0, 5);
			}
			if (!low.starts_with(std::string(a_root) + "\\")) a_path.insert(0, std::string(a_root) + "\\");
			return a_path;
		}

		// loose files and archives, through the game's own resource system (what MO2's VFS shows too)
		bool ReadResource(const std::string& a_path, std::vector<std::uint8_t>& a_out)
		{
			RE::BSResourceNiBinaryStream s(a_path);
			if (!s.good() || !s.stream) return false;
			const std::uint32_t n = s.stream->totalSize;
			if (n == 0 || n > kMaxFile) return false;
			a_out.resize(n);
			return s.read(reinterpret_cast<char*>(a_out.data()), n);
		}

		// ------------------------------------------------------------------ nifly -> parts

		bool ShapeVisible(nifly::NifFile& a_nif, nifly::NiShape* a_shape)
		{
			constexpr std::uint32_t kAppCulled = 1u;
			for (nifly::NiAVObject* o = a_shape; o; o = a_nif.GetParentNode(o)) {
				if (o->flags & kAppCulled) return false;
			}
			const std::string name = Lower(a_shape->name.get());
			return !name.starts_with("editormarker") && !name.starts_with("marker");
		}

		nifly::MatTransform ShapeToGlobal(nifly::NifFile& a_nif, nifly::NiShape* a_shape)
		{
			if (a_shape->IsSkinned()) {
				nifly::MatTransform globalToSkin;
				if (a_nif.CalcShapeTransformGlobalToSkin(a_shape, globalToSkin)) return globalToSkin.InverseTransform();
			}
			nifly::MatTransform t = a_shape->GetTransformToParent();
			for (nifly::NiNode* p = a_nif.GetParentNode(a_shape); p; p = a_nif.GetParentNode(p)) t = p->GetTransformToParent().ComposeTransforms(t);
			return t;
		}

		// a skinned ground model keeps its vertices in skin space: put them where their bones are
		bool PoseSkinned(nifly::NifFile& a_nif, nifly::NiShape* a_shape, const std::vector<nifly::Vector3>& a_pos, const std::vector<nifly::Vector3>* a_nrm,
			std::vector<nifly::Vector3>& a_outPos, std::vector<nifly::Vector3>& a_outNrm)
		{
			if (!a_shape->IsSkinned() || a_pos.empty()) return false;
			std::vector<std::string> bones;
			if (a_nif.GetShapeBoneList(a_shape, bones) == 0) return false;
			a_outPos.assign(a_pos.size(), {});
			a_outNrm.assign(a_pos.size(), {});
			std::vector<float> weightSum(a_pos.size(), 0.0f);
			std::size_t        applied = 0;
			for (std::uint32_t b = 0; b < bones.size(); ++b) {
				nifly::MatTransform boneToGlobal, skinToBone;
				if (!a_nif.GetNodeTransformToGlobal(bones[b], boneToGlobal) || !a_nif.GetShapeTransformSkinToBone(a_shape, b, skinToBone)) continue;
				std::unordered_map<std::uint16_t, float> weights;
				if (a_nif.GetShapeBoneWeights(a_shape, b, weights) == 0) continue;
				const nifly::MatTransform skinToGlobal = boneToGlobal.ComposeTransforms(skinToBone);
				for (const auto& [vi, w] : weights) {
					if (vi >= a_pos.size() || w <= 0.0f) continue;
					a_outPos[vi] += skinToGlobal.ApplyTransform(a_pos[vi]) * w;
					if (a_nrm && vi < a_nrm->size()) a_outNrm[vi] += skinToGlobal.ApplyTransformToDir((*a_nrm)[vi]) * w;
					weightSum[vi] += w;
				}
				++applied;
			}
			if (applied == 0) return false;
			const nifly::MatTransform fallback = ShapeToGlobal(a_nif, a_shape);
			for (std::size_t i = 0; i < a_pos.size(); ++i) {
				if (weightSum[i] > 1e-5f) {
					a_outPos[i] /= weightSum[i];
					a_outNrm[i].Normalize();
				} else {
					a_outPos[i] = fallback.ApplyTransform(a_pos[i]);
					if (a_nrm && i < a_nrm->size()) a_outNrm[i] = fallback.ApplyTransformToDir((*a_nrm)[i]);
					a_outNrm[i].Normalize();
				}
			}
			return true;
		}

		// the rotation the inventory shows the item in (BSInvMarker: milliradians)
		void InventoryRotation(nifly::NifFile& a_nif, float a_out[3][3])
		{
			float rx = 0.0f, ry = 0.0f, rz = 0.0f;
			auto& hdr = a_nif.GetHeader();
			for (std::uint32_t i = 0; i < hdr.GetNumBlocks(); ++i) {
				if (auto* m = hdr.GetBlock<nifly::BSInvMarker>(i)) {
					rx = m->rotationX / 1000.0f;
					ry = m->rotationY / 1000.0f;
					rz = m->rotationZ / 1000.0f;
					break;
				}
			}
			RE::NiMatrix3 r;
			r.SetEulerAnglesXYZ(rx, ry, rz);
			for (int i = 0; i < 3; ++i)
				for (int j = 0; j < 3; ++j) a_out[i][j] = r.entry[i][j];
		}

		void Mul(const float a_m[3][3], const float a_v[3], float a_out[3])
		{
			for (int i = 0; i < 3; ++i) a_out[i] = a_m[i][0] * a_v[0] + a_m[i][1] * a_v[1] + a_m[i][2] * a_v[2];
		}

		void Normalize3(float a_v[3])
		{
			const float l = std::sqrt(a_v[0] * a_v[0] + a_v[1] * a_v[1] + a_v[2] * a_v[2]);
			if (l > 1e-6f) {
				a_v[0] /= l;
				a_v[1] /= l;
				a_v[2] /= l;
			}
		}

		void Tangents(Part& a_p)
		{
			std::vector<DirectX::XMFLOAT3> tsum(a_p.verts.size(), { 0, 0, 0 }), bsum(a_p.verts.size(), { 0, 0, 0 });
			for (std::size_t i = 0; i + 2 < a_p.idx.size(); i += 3) {
				const Vertex& v0 = a_p.verts[a_p.idx[i]];
				const Vertex& v1 = a_p.verts[a_p.idx[i + 1]];
				const Vertex& v2 = a_p.verts[a_p.idx[i + 2]];
				const float e1[3] = { v1.pos[0] - v0.pos[0], v1.pos[1] - v0.pos[1], v1.pos[2] - v0.pos[2] };
				const float e2[3] = { v2.pos[0] - v0.pos[0], v2.pos[1] - v0.pos[1], v2.pos[2] - v0.pos[2] };
				const float du1 = v1.uv[0] - v0.uv[0], dv1 = v1.uv[1] - v0.uv[1];
				const float du2 = v2.uv[0] - v0.uv[0], dv2 = v2.uv[1] - v0.uv[1];
				const float det = du1 * dv2 - du2 * dv1;
				if (std::fabs(det) < 1e-6f) continue;
				const float r = 1.0f / det;
				const DirectX::XMFLOAT3 t{ (e1[0] * dv2 - e2[0] * dv1) * r, (e1[1] * dv2 - e2[1] * dv1) * r, (e1[2] * dv2 - e2[2] * dv1) * r };
				const DirectX::XMFLOAT3 b{ (e2[0] * du1 - e1[0] * du2) * r, (e2[1] * du1 - e1[1] * du2) * r, (e2[2] * du1 - e1[2] * du2) * r };
				for (std::size_t k = 0; k < 3; ++k) {
					auto& ts = tsum[a_p.idx[i + k]];
					auto& bs = bsum[a_p.idx[i + k]];
					ts.x += t.x, ts.y += t.y, ts.z += t.z;
					bs.x += b.x, bs.y += b.y, bs.z += b.z;
				}
			}
			for (std::size_t i = 0; i < a_p.verts.size(); ++i) {
				Vertex&     v = a_p.verts[i];
				const float* n = v.nrm;
				float        t[3] = { tsum[i].x, tsum[i].y, tsum[i].z };
				const float  d = n[0] * t[0] + n[1] * t[1] + n[2] * t[2];
				for (int k = 0; k < 3; ++k) t[k] -= n[k] * d;
				if (t[0] * t[0] + t[1] * t[1] + t[2] * t[2] < 1e-6f) {
					// any direction across the normal
					const float ref[3] = { 0.0f, std::fabs(n[2]) < 0.999f ? 0.0f : 1.0f, std::fabs(n[2]) < 0.999f ? 1.0f : 0.0f };
					t[0] = ref[1] * n[2] - ref[2] * n[1];
					t[1] = ref[2] * n[0] - ref[0] * n[2];
					t[2] = ref[0] * n[1] - ref[1] * n[0];
				}
				Normalize3(t);
				const float bx = n[1] * t[2] - n[2] * t[1], by = n[2] * t[0] - n[0] * t[2], bz = n[0] * t[1] - n[1] * t[0];
				const float hand = (bx * bsum[i].x + by * bsum[i].y + bz * bsum[i].z) < 0.0f ? -1.0f : 1.0f;
				v.tan[0] = t[0];
				v.tan[1] = t[1];
				v.tan[2] = t[2];
				v.tan[3] = hand;
			}
		}

		void ReadMaterial(nifly::NifFile& a_nif, nifly::NiShape* a_shape, Part& a_p)
		{
			if (auto* ap = a_nif.GetAlphaProperty(a_shape)) {
				const bool blend = (ap->flags & 1u) != 0;
				const bool test = (ap->flags & (1u << 9)) != 0;
				const std::uint32_t dst = (ap->flags >> 5) & 0xF;
				if (test) {
					a_p.alpha = Alpha::kCutout;
					a_p.alphaThreshold = static_cast<float>(ap->threshold) / 255.0f;
				} else if (blend) {
					a_p.alpha = dst == 0 ? Alpha::kAdditive : Alpha::kBlend;  // GL_ONE as the destination factor
				}
			}

			std::array<std::string, kSlots> raw;
			std::array<std::uint32_t, kSlots> source{};
			for (std::size_t i = 0; i < kSlots; ++i) source[i] = a_nif.GetTextureSlot(a_shape, raw[i], static_cast<std::uint32_t>(i));
			if (source[0] == 3) {
				// an old NiTexturingProperty: other slot meanings
				a_p.tex[kDiffuse] = raw[0];
				a_p.tex[kGlow] = raw[4];
				a_p.tex[kNormal] = raw[5];
				if (!raw[4].empty()) {
					a_p.emissiveEnabled = true;
					a_p.emissive[0] = a_p.emissive[1] = a_p.emissive[2] = 1.0f;
					a_p.emissiveMult = 1.0f;
				}
			} else {
				a_p.tex = raw;
			}

			nifly::NiShader* sh = a_nif.GetShader(a_shape);
			if (!sh) return;
			a_p.materialAlpha = std::clamp(sh->GetAlpha(), 0.0f, 1.0f);
			if (a_p.materialAlpha < 0.999f && a_p.alpha == Alpha::kOpaque) a_p.alpha = Alpha::kBlend;
			const nifly::Vector3 sc = sh->GetSpecularColor();
			a_p.spec[0] = sc.x;
			a_p.spec[1] = sc.y;
			a_p.spec[2] = sc.z;
			a_p.specStrength = std::max(sh->GetSpecularStrength(), 0.0f);
			a_p.gloss = std::clamp(sh->GetGlossiness(), 1.0f, 128.0f);
			a_p.specEnabled = sh->HasSpecular();
			const nifly::Color4 ec = sh->GetEmissiveColor();
			a_p.emissive[0] = ec.r;
			a_p.emissive[1] = ec.g;
			a_p.emissive[2] = ec.b;
			a_p.emissiveMult = std::max(sh->GetEmissiveMultiple(), 0.0f);
			a_p.emissiveEnabled = a_p.emissiveEnabled || sh->IsEmissive() || sh->HasGlowmap();
			a_p.envScale = std::max(sh->GetEnvironmentMapScale(), 0.0f);
			a_p.envEnabled = sh->HasEnvironmentMapping();
			a_p.modelSpace = sh->IsModelSpace();
			a_p.vertexColors = sh->HasVertexColors();
			a_p.vertexAlpha = sh->HasVertexAlpha();
			const nifly::Vector2 us = sh->GetUVScale(), uo = sh->GetUVOffset();
			a_p.uvScale[0] = us.u;
			a_p.uvScale[1] = us.v;
			a_p.uvOffset[0] = uo.u;
			a_p.uvOffset[1] = uo.v;

			if (auto* ls = dynamic_cast<nifly::BSLightingShaderProperty*>(sh)) {
				if (ls->HasGlowmap()) {
					if (a_p.emissive[0] + a_p.emissive[1] + a_p.emissive[2] < 1e-4f) a_p.emissive[0] = a_p.emissive[1] = a_p.emissive[2] = 1.0f;
					a_p.emissiveMult = std::max(a_p.emissiveMult, 1.0f);
				} else {
					a_p.tex[kGlow].clear();  // slot 2 is a skin / detail / tint map then, not a glow map
				}
				const auto type = ls->GetShaderType();
				a_p.envEnabled = a_p.envEnabled || type == nifly::BSLSP_ENVMAP || type == nifly::BSLSP_EYE;
				if (a_p.modelSpace) {
					// slot 7 is the specular map of a model-space normal material, a backlight mask otherwise
					if (!a_p.tex[kSpecular].empty()) a_p.specEnabled = true;
				} else {
					a_p.tex[kSpecular].clear();
				}
			} else if (auto* es = dynamic_cast<nifly::BSEffectShaderProperty*>(sh)) {
				a_p.unlit = true;
				a_p.tex = {};
				a_p.tex[kDiffuse] = es->sourceTexture.get();
				a_p.emissive[0] = es->baseColor.r * es->baseColorScale;
				a_p.emissive[1] = es->baseColor.g * es->baseColorScale;
				a_p.emissive[2] = es->baseColor.b * es->baseColorScale;
				a_p.materialAlpha *= std::clamp(es->baseColor.a, 0.0f, 1.0f);
				a_p.envEnabled = false;
				a_p.vertexColors = true;
				a_p.vertexAlpha = true;
			}
		}

		bool LoadModel(const Request& a_req, Model& a_out)
		{
			const std::string path = NormalizePath(a_req.model, "meshes");
			std::vector<std::uint8_t> bytes;
			if (!ReadResource(path, bytes)) {
				logger::info("[NifIcons] '{}': {} is not in the game's files.", a_req.key, path);
				return false;
			}
			std::istringstream in(std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()), std::ios::in | std::ios::binary);
			bytes = {};
			nifly::NifFile nif;
			if (nif.Load(in) != 0 || !nif.IsValid()) {
				logger::info("[NifIcons] '{}': {} could not be read.", a_req.key, path);
				return false;
			}

			float inv[3][3];
			InventoryRotation(nif, inv);

			std::unordered_map<std::string, const TextureSwap*> swaps;
			for (const auto& s : a_req.swaps) swaps[Lower(s.shape)] = &s;

			for (nifly::NiShape* shape : nif.GetShapes()) {
				if (!shape || !ShapeVisible(nif, shape)) continue;
				auto* dyn = dynamic_cast<nifly::BSDynamicTriShape*>(shape);
				if (!shape->HasVertices() && !dyn) continue;
				std::vector<nifly::Vector3>        dynPos;
				const std::vector<nifly::Vector3>* pos = nullptr;
				if (dyn && !dyn->dynamicData.empty()) {
					dynPos.reserve(dyn->dynamicData.size());
					for (const auto& d : dyn->dynamicData) dynPos.push_back({ d.x, d.y, d.z });
					pos = &dynPos;
				} else {
					pos = nif.GetVertsForShape(shape);
				}
				if (!pos || pos->empty() || pos->size() > 65535) continue;
				std::vector<nifly::Triangle> tris;
				if (!shape->GetTriangles(tris) || tris.empty()) continue;

				const auto* nrm = nif.GetNormalsForShape(shape);
				const auto* uvs = nif.GetUvsForShape(shape);
				const auto* col = nif.GetColorsForShape(shape);
				const nifly::MatTransform   toGlobal = ShapeToGlobal(nif, shape);
				std::vector<nifly::Vector3> posed, posedN;
				const bool                  skinned = PoseSkinned(nif, shape, *pos, nrm, posed, posedN);

				Part p;
				p.shape = Lower(shape->name.get());
				ReadMaterial(nif, shape, p);
				if (const auto it = swaps.find(p.shape); it != swaps.end()) {
					for (std::size_t i = 0; i < kSlots; ++i) {
						if (!it->second->textures[i].empty()) p.tex[i] = it->second->textures[i];
					}
				}

				// shape -> icon space rotation (model-space normal maps): inventory rotation * the shape's own
				for (int i = 0; i < 3; ++i) {
					for (int j = 0; j < 3; ++j) {
						float s = 0.0f;
						for (int k = 0; k < 3; ++k) s += inv[i][k] * toGlobal.rotation[k][j];
						p.rot[i][j] = s;
					}
				}

				p.verts.resize(pos->size());
				for (std::size_t i = 0; i < pos->size(); ++i) {
					Vertex&              v = p.verts[i];
					const nifly::Vector3 gp = skinned ? posed[i] : toGlobal.ApplyTransform((*pos)[i]);
					const float          g[3] = { gp.x, gp.y, gp.z };
					Mul(inv, g, v.pos);
					if (nrm && i < nrm->size()) {
						const nifly::Vector3 gn = skinned ? posedN[i] : toGlobal.ApplyTransformToDir((*nrm)[i]);
						const float          n[3] = { gn.x, gn.y, gn.z };
						Mul(inv, n, v.nrm);
						Normalize3(v.nrm);
					}
					if (uvs && i < uvs->size()) {
						v.uv[0] = (*uvs)[i].u;
						v.uv[1] = (*uvs)[i].v;
					}
					if (col && i < col->size()) {
						v.col[0] = (*col)[i].r;
						v.col[1] = (*col)[i].g;
						v.col[2] = (*col)[i].b;
						v.col[3] = (*col)[i].a;
					}
				}
				p.idx.reserve(tris.size() * 3);
				for (const auto& t : tris) {
					if (t.p1 >= p.verts.size() || t.p2 >= p.verts.size() || t.p3 >= p.verts.size()) continue;
					p.idx.push_back(t.p1);
					p.idx.push_back(t.p2);
					p.idx.push_back(t.p3);
				}
				if (p.idx.empty()) continue;
				Tangents(p);
				a_out.parts.push_back(std::move(p));
			}
			if (a_out.parts.empty()) {
				logger::info("[NifIcons] '{}': {} has nothing to draw.", a_req.key, path);
				return false;
			}

			float lo[3] = { FLT_MAX, FLT_MAX, FLT_MAX }, hi[3] = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
			for (auto& p : a_out.parts) {
				for (const auto& v : p.verts) {
					for (int k = 0; k < 3; ++k) {
						lo[k] = std::min(lo[k], v.pos[k]);
						hi[k] = std::max(hi[k], v.pos[k]);
					}
				}
			}
			for (int k = 0; k < 3; ++k) a_out.center[k] = (lo[k] + hi[k]) * 0.5f;
			float r2 = 0.0f;
			for (auto& p : a_out.parts) {
				float ysum = 0.0f;
				for (const auto& v : p.verts) {
					const float dx = v.pos[0] - a_out.center[0], dy = v.pos[1] - a_out.center[1], dz = v.pos[2] - a_out.center[2];
					r2 = std::max(r2, dx * dx + dy * dy + dz * dz);
					ysum += v.pos[1];
				}
				p.depth = ysum / static_cast<float>(p.verts.size());
			}
			a_out.radius = std::sqrt(r2);
			if (!std::isfinite(a_out.radius) || a_out.radius < 1e-3f) {
				logger::info("[NifIcons] '{}': {} has no size.", a_req.key, path);
				return false;
			}
			return true;
		}

		// ------------------------------------------------------------------ shaders

		constexpr const char* kVS = R"(
cbuffer Scene : register(b0)
{
	row_major float4x4 wvp;
	float4 camPos;
	float4 lightDir[3];
	float4 lightCol[3];
	float4 ambient;
	float4 render;
};
struct VIn { float3 pos : POSITION; float3 nrm : NORMAL; float4 tan : TANGENT; float2 uv : TEXCOORD0; float4 col : COLOR0; };
struct PIn { float4 pos : SV_POSITION; float3 wpos : TEXCOORD1; float3 nrm : NORMAL; float4 tan : TANGENT; float2 uv : TEXCOORD0; float4 col : COLOR0; };
PIn main(VIn i)
{
	PIn o;
	o.pos = mul(float4(i.pos, 1.0f), wvp);
	o.wpos = i.pos;
	o.nrm = i.nrm;
	o.tan = i.tan;
	o.uv = i.uv;
	o.col = i.col;
	return o;
}
)";

		constexpr const char* kPS = R"(
Texture2D   tDiffuse : register(t0);
Texture2D   tNormal  : register(t1);
Texture2D   tGlow    : register(t2);
TextureCube tEnv     : register(t3);
Texture2D   tEnvMask : register(t4);
Texture2D   tSpec    : register(t5);
SamplerState s0 : register(s0);
cbuffer Scene : register(b0)
{
	row_major float4x4 wvp;
	float4 camPos;
	float4 lightDir[3];
	float4 lightCol[3];
	float4 ambient;
	float4 render;   // x exposure
};
cbuffer Material : register(b1)
{
	row_major float4x4 shapeRot;
	float4 specCol;  // rgb colour, a strength
	float4 emis;     // rgb colour * multiple
	float4 p0;       // alpha threshold, material alpha, glossiness, environment scale
	float4 p1;       // has normal map, model-space normals, has glow map, has environment cube
	float4 p2;       // has environment mask, has specular map, vertex colours, vertex alpha
	float4 p3;       // unlit, mode (0 opaque 1 cutout 2 blend 3 additive), specular on, emissive on
	float4 uvSO;
};
struct PIn { float4 pos : SV_POSITION; float3 wpos : TEXCOORD1; float3 nrm : NORMAL; float4 tan : TANGENT; float2 uv : TEXCOORD0; float4 col : COLOR0; };

float3 ToDisplay(float3 c)
{
	c = max(c * render.x, 0.0f);
	float l = dot(c, float3(0.2126f, 0.7152f, 0.0722f));
	if (l > 0.0f) c *= (l / (1.0f + 0.35f * l)) / l;   // soft shoulder: no hard clipping of highlights
	return pow(saturate(c), 1.0f / 2.2f);
}

float4 Out(float3 c, float a)
{
	if (p3.y > 2.5f) {
		float g = saturate(max(c.r, max(c.g, c.b))) * a;
		return float4(c * a, g);              // additive: its brightness as coverage
	}
	if (p3.y > 1.5f) return float4(c * a, a); // blended (premultiplied)
	return float4(c, 1.0f);
}

float4 main(PIn i, bool ff : SV_IsFrontFace) : SV_TARGET
{
	float2 uv = i.uv * uvSO.xy + uvSO.zw;
	float4 d = tDiffuse.Sample(s0, uv);
	float3 albedo = d.rgb * lerp(float3(1.0f, 1.0f, 1.0f), i.col.rgb, p2.z);
	float a = d.a * lerp(1.0f, i.col.a, p2.w) * p0.y;
	if (p3.y > 0.5f && p3.y < 1.5f) clip(a - p0.x);

	if (p3.x > 0.5f) return Out(ToDisplay(albedo * emis.rgb), a);

	float sgn = ff ? 1.0f : -1.0f;
	float3 N = normalize(i.nrm) * sgn;
	float3 T = normalize(i.tan.xyz - N * dot(i.tan.xyz, N));
	float3 B = cross(N, T) * i.tan.w;
	float4 ns = tNormal.Sample(s0, uv);
	float3 n = N;
	if (p1.x > 0.5f) {
		if (p1.y > 0.5f) {
			float3 m = normalize(ns.xzy * 2.0f - 1.0f);
			n = normalize(mul(m, (float3x3)shapeRot)) * sgn;
		} else {
			float2 xy = ns.xy * 2.0f - 1.0f;
			float z = sqrt(saturate(1.0f - dot(xy, xy)));
			n = normalize(xy.x * T + xy.y * B + z * N);
		}
	}
	float3 V = normalize(camPos.xyz - i.wpos);
	float specMask = p2.y > 0.5f ? tSpec.Sample(s0, uv).r : ((p1.x > 0.5f && p1.y < 0.5f) ? ns.a : 0.5f);
	specMask *= p3.z;

	float3 c = albedo * ambient.rgb;
	[unroll] for (int k = 0; k < 3; ++k) {
		float3 L = normalize(lightDir[k].xyz);
		float ndl = saturate(dot(n, L));
		float3 H = normalize(L + V);
		float sp = pow(saturate(dot(n, H)), max(p0.z, 1.0f)) * specMask * step(0.0f, ndl);
		c += (albedo * ndl + specCol.rgb * specCol.a * sp) * lightCol[k].rgb;
	}
	if (p3.w > 0.5f) {
		float3 g = p1.z > 0.5f ? tGlow.Sample(s0, uv).rgb : float3(1.0f, 1.0f, 1.0f);
		c += g * emis.rgb;
	}
	if (p1.w > 0.5f) {
		float3 R = reflect(-V, n);
		float m = p2.x > 0.5f ? tEnvMask.Sample(s0, uv).r : specMask;
		c += tEnv.Sample(s0, R).rgb * m * p0.w;
	}
	return Out(ToDisplay(c), a);
}
)";

		struct SceneCB
		{
			DirectX::XMFLOAT4X4 wvp;
			DirectX::XMFLOAT4   camPos;
			DirectX::XMFLOAT4   lightDir[3];
			DirectX::XMFLOAT4   lightCol[3];
			DirectX::XMFLOAT4   ambient;
			DirectX::XMFLOAT4   render;
		};

		struct MaterialCB
		{
			DirectX::XMFLOAT4X4 shapeRot;
			DirectX::XMFLOAT4   specCol;
			DirectX::XMFLOAT4   emis;
			DirectX::XMFLOAT4   p0, p1, p2, p3;
			DirectX::XMFLOAT4   uvSO;
		};

		// ------------------------------------------------------------------ the device

		struct Gpu
		{
			ComPtr<ID3D11Device>             dev;
			ComPtr<ID3D11DeviceContext>      ctx;
			ComPtr<ID3D11VertexShader>       vs;
			ComPtr<ID3D11PixelShader>        ps;
			ComPtr<ID3D11InputLayout>        layout;
			ComPtr<ID3D11Buffer>             sceneCB, matCB;
			ComPtr<ID3D11SamplerState>       sampler;
			ComPtr<ID3D11RasterizerState>    raster;
			ComPtr<ID3D11BlendState>         opaque, premul;
			ComPtr<ID3D11DepthStencilState>  depthWrite, depthRead;
			ComPtr<ID3D11Texture2D>          color, depth, resolved, staging;
			ComPtr<ID3D11RenderTargetView>   rtv;
			ComPtr<ID3D11DepthStencilView>   dsv;
			ComPtr<ID3D11ShaderResourceView> white, flatNormal, black;
			UINT                             samples{ 1 };
		};

		struct TexEntry
		{
			ComPtr<ID3D11ShaderResourceView> srv;
			std::size_t                      bytes{ 0 };
			std::uint64_t                    used{ 0 };
			bool                             cube{ false };
		};

		// ------------------------------------------------------------------ state shared with the game's thread

		std::mutex              s_mtx;
		std::condition_variable s_cv;
		std::deque<Request>     s_queue;
		std::vector<Done>       s_done;
		std::atomic<int>        s_state{ 0 };  // 0 starting, 1 ready, -1 unavailable
		std::atomic<bool>       s_started{ false };
		std::atomic<bool>       s_clearTextures{ false };
		std::atomic<std::size_t> s_pending{ 0 };

		// worker-only
		Gpu                                       g;
		std::unordered_map<std::string, TexEntry> s_tex;
		std::size_t                               s_texBytes{ 0 };
		std::uint64_t                             s_texTick{ 0 };

		bool Compile(const char* a_src, const char* a_target, ComPtr<ID3DBlob>& a_out)
		{
			ComPtr<ID3DBlob> err;
			const HRESULT    hr = D3DCompile(a_src, std::strlen(a_src), nullptr, nullptr, nullptr, "main", a_target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
					   a_out.GetAddressOf(), err.GetAddressOf());
			if (FAILED(hr)) {
				logger::error("[NifIcons] shader ({}) did not compile: {}", a_target, err ? static_cast<const char*>(err->GetBufferPointer()) : "?");
				return false;
			}
			return true;
		}

		bool Solid(std::uint32_t a_rgba, ComPtr<ID3D11ShaderResourceView>& a_out)
		{
			D3D11_TEXTURE2D_DESC d{};
			d.Width = d.Height = 1;
			d.MipLevels = d.ArraySize = 1;
			d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			d.SampleDesc.Count = 1;
			d.Usage = D3D11_USAGE_IMMUTABLE;
			d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
			D3D11_SUBRESOURCE_DATA init{ &a_rgba, 4, 4 };
			ComPtr<ID3D11Texture2D> t;
			return SUCCEEDED(g.dev->CreateTexture2D(&d, &init, t.GetAddressOf())) && SUCCEEDED(g.dev->CreateShaderResourceView(t.Get(), nullptr, a_out.GetAddressOf()));
		}

		bool InitGpu(IDXGIAdapter* a_adapter, D3D_FEATURE_LEVEL a_level)
		{
			const D3D_FEATURE_LEVEL levels[] = { a_level, D3D_FEATURE_LEVEL_11_0 };
			HRESULT hr = D3D11CreateDevice(a_adapter, a_adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
				a_level == D3D_FEATURE_LEVEL_11_0 ? 1u : 2u, D3D11_SDK_VERSION, g.dev.GetAddressOf(), nullptr, g.ctx.GetAddressOf());
			if (FAILED(hr)) {
				logger::warn("[NifIcons] no Direct3D 11 device of our own ({:08X}).", static_cast<std::uint32_t>(hr));
				return false;
			}

			ComPtr<ID3DBlob> vsb, psb;
			if (!Compile(kVS, "vs_5_0", vsb) || !Compile(kPS, "ps_5_0", psb)) return false;
			if (FAILED(g.dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, g.vs.GetAddressOf())) ||
			    FAILED(g.dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, g.ps.GetAddressOf()))) {
				return false;
			}
			const D3D11_INPUT_ELEMENT_DESC il[] = {
				{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, pos), D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, nrm), D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, tan), D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv), D3D11_INPUT_PER_VERTEX_DATA, 0 },
				{ "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, col), D3D11_INPUT_PER_VERTEX_DATA, 0 },
			};
			if (FAILED(g.dev->CreateInputLayout(il, static_cast<UINT>(std::size(il)), vsb->GetBufferPointer(), vsb->GetBufferSize(), g.layout.GetAddressOf()))) return false;

			D3D11_BUFFER_DESC cb{};
			cb.Usage = D3D11_USAGE_DEFAULT;
			cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
			cb.ByteWidth = sizeof(SceneCB);
			if (FAILED(g.dev->CreateBuffer(&cb, nullptr, g.sceneCB.GetAddressOf()))) return false;
			cb.ByteWidth = sizeof(MaterialCB);
			if (FAILED(g.dev->CreateBuffer(&cb, nullptr, g.matCB.GetAddressOf()))) return false;

			D3D11_SAMPLER_DESC sd{};
			sd.Filter = D3D11_FILTER_ANISOTROPIC;
			sd.MaxAnisotropy = 8;
			sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
			sd.MaxLOD = D3D11_FLOAT32_MAX;
			if (FAILED(g.dev->CreateSamplerState(&sd, g.sampler.GetAddressOf()))) return false;

			D3D11_RASTERIZER_DESC rd{};
			rd.FillMode = D3D11_FILL_SOLID;
			rd.CullMode = D3D11_CULL_NONE;  // both sides: back faces get their normal flipped in the shader
			rd.DepthClipEnable = TRUE;
			rd.MultisampleEnable = TRUE;
			if (FAILED(g.dev->CreateRasterizerState(&rd, g.raster.GetAddressOf()))) return false;

			D3D11_BLEND_DESC bd{};
			bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
			if (FAILED(g.dev->CreateBlendState(&bd, g.opaque.GetAddressOf()))) return false;
			auto& rt = bd.RenderTarget[0];
			rt.BlendEnable = TRUE;
			rt.SrcBlend = D3D11_BLEND_ONE;
			rt.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
			rt.BlendOp = D3D11_BLEND_OP_ADD;
			rt.SrcBlendAlpha = D3D11_BLEND_ONE;
			rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
			rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
			if (FAILED(g.dev->CreateBlendState(&bd, g.premul.GetAddressOf()))) return false;

			D3D11_DEPTH_STENCIL_DESC dd{};
			dd.DepthEnable = TRUE;
			dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
			dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
			if (FAILED(g.dev->CreateDepthStencilState(&dd, g.depthWrite.GetAddressOf()))) return false;
			dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
			if (FAILED(g.dev->CreateDepthStencilState(&dd, g.depthRead.GetAddressOf()))) return false;

			// 4x multisampling where the card has it
			for (UINT s : { 4u, 2u }) {
				UINT q = 0;
				if (SUCCEEDED(g.dev->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM, s, &q)) && q > 0) {
					UINT qd = 0;
					if (SUCCEEDED(g.dev->CheckMultisampleQualityLevels(DXGI_FORMAT_D24_UNORM_S8_UINT, s, &qd)) && qd > 0) {
						g.samples = s;
						break;
					}
				}
			}
			D3D11_TEXTURE2D_DESC td{};
			td.Width = td.Height = kSize;
			td.MipLevels = td.ArraySize = 1;
			td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			td.SampleDesc.Count = g.samples;
			td.Usage = D3D11_USAGE_DEFAULT;
			td.BindFlags = D3D11_BIND_RENDER_TARGET;
			if (FAILED(g.dev->CreateTexture2D(&td, nullptr, g.color.GetAddressOf())) || FAILED(g.dev->CreateRenderTargetView(g.color.Get(), nullptr, g.rtv.GetAddressOf()))) return false;
			td.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
			td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
			if (FAILED(g.dev->CreateTexture2D(&td, nullptr, g.depth.GetAddressOf())) || FAILED(g.dev->CreateDepthStencilView(g.depth.Get(), nullptr, g.dsv.GetAddressOf()))) return false;
			td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			td.SampleDesc.Count = 1;
			td.BindFlags = 0;
			if (g.samples > 1 && FAILED(g.dev->CreateTexture2D(&td, nullptr, g.resolved.GetAddressOf()))) return false;
			td.Usage = D3D11_USAGE_STAGING;
			td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
			if (FAILED(g.dev->CreateTexture2D(&td, nullptr, g.staging.GetAddressOf()))) return false;

			if (!Solid(0xFFFFFFFFu, g.white) || !Solid(0x40FF8080u, g.flatNormal) || !Solid(0x00000000u, g.black)) return false;
			logger::info("[NifIcons] own renderer ready: {}x{}, {}x multisampling.", kSize, kSize, g.samples);
			return true;
		}

		// ------------------------------------------------------------------ textures

		void TrimTextures()
		{
			while (s_texBytes > kTexBudget && !s_tex.empty()) {
				auto oldest = s_tex.begin();
				for (auto it = s_tex.begin(); it != s_tex.end(); ++it) {
					if (it->second.used < oldest->second.used) oldest = it;
				}
				s_texBytes -= oldest->second.bytes;
				s_tex.erase(oldest);
			}
		}

		const TexEntry* Texture(const std::string& a_path, bool a_color)
		{
			if (a_path.empty()) return nullptr;
			const std::string full = NormalizePath(a_path, "textures");
			const std::string key = Lower(full) + (a_color ? "|c" : "|l");
			if (auto it = s_tex.find(key); it != s_tex.end()) {
				it->second.used = ++s_texTick;
				return it->second.srv ? &it->second : nullptr;
			}
			TexEntry e;
			e.used = ++s_texTick;
			std::vector<std::uint8_t> bytes;
			bool                      read = false;
			Utils::SafeStage("NifIcons.ReadTexture", 0, [&]() { read = ReadResource(full, bytes); });
			if (read) {
				ComPtr<ID3D11Resource> res;
				const auto flags = a_color ? DirectX::DDS_LOADER_FORCE_SRGB : DirectX::DDS_LOADER_IGNORE_SRGB;
				if (SUCCEEDED(DirectX::CreateDDSTextureFromMemoryEx(g.dev.Get(), bytes.data(), bytes.size(), kTexMaxDim, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE,
						0, 0, flags, res.GetAddressOf(), e.srv.GetAddressOf())) &&
				    e.srv) {
					D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
					e.srv->GetDesc(&vd);
					e.cube = vd.ViewDimension == D3D11_SRV_DIMENSION_TEXTURECUBE;
					e.bytes = std::min<std::size_t>(bytes.size(), kTexMaxDim * kTexMaxDim * 4 * (e.cube ? 6 : 1));
				} else {
					e.srv.Reset();
				}
			}
			s_texBytes += e.bytes;
			s_tex[key] = std::move(e);
			TrimTextures();
			const auto it = s_tex.find(key);
			return it != s_tex.end() && it->second.srv ? &it->second : nullptr;
		}

		// ------------------------------------------------------------------ one icon

		bool Render(const Request& a_req, const Model& a_m, std::vector<std::uint8_t>& a_rgba)
		{
			auto* ctx = g.ctx.Get();
			const float clear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			ctx->ClearState();
			ctx->ClearRenderTargetView(g.rtv.Get(), clear);
			ctx->ClearDepthStencilView(g.dsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
			ID3D11RenderTargetView* rtv = g.rtv.Get();
			ctx->OMSetRenderTargets(1, &rtv, g.dsv.Get());
			const D3D11_VIEWPORT vp{ 0.0f, 0.0f, static_cast<float>(kSize), static_cast<float>(kSize), 0.0f, 1.0f };
			ctx->RSSetViewports(1, &vp);
			ctx->RSSetState(g.raster.Get());
			ctx->IASetInputLayout(g.layout.Get());
			ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			ctx->VSSetShader(g.vs.Get(), nullptr, 0);
			ctx->PSSetShader(g.ps.Get(), nullptr, 0);
			ID3D11SamplerState* smp = g.sampler.Get();
			ctx->PSSetSamplers(0, 1, &smp);

			// the inventory's view: the camera looks along +Y, X to the right, Z up
			constexpr float kFov = 0.5236f;  // 30 degrees
			const float     r = a_m.radius;
			const float     dist = r / std::sin(kFov * 0.5f) * 1.02f;
			using namespace DirectX;
			const XMVECTOR at = XMVectorSet(a_m.center[0], a_m.center[1], a_m.center[2], 1.0f);
			const XMVECTOR eye = XMVectorSet(a_m.center[0], a_m.center[1] - dist, a_m.center[2], 1.0f);
			const XMMATRIX view = XMMatrixLookAtRH(eye, at, XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f));
			const XMMATRIX proj = XMMatrixPerspectiveFovRH(kFov, 1.0f, std::max(dist - r * 1.1f, r * 0.01f), dist + r * 1.1f);
			SceneCB sc{};
			XMStoreFloat4x4(&sc.wvp, view * proj);
			sc.camPos = { a_m.center[0], a_m.center[1] - dist, a_m.center[2], 1.0f };
			// key from the upper left front, a cool fill from the right, a rim from behind
			sc.lightDir[0] = { -0.55f, -1.0f, 0.9f, 0.0f };
			sc.lightCol[0] = { 2.1f, 2.0f, 1.9f, 0.0f };
			sc.lightDir[1] = { 1.0f, -0.6f, 0.15f, 0.0f };
			sc.lightCol[1] = { 0.55f, 0.6f, 0.7f, 0.0f };
			sc.lightDir[2] = { 0.35f, 1.0f, 0.6f, 0.0f };
			sc.lightCol[2] = { 0.9f, 0.9f, 0.95f, 0.0f };
			sc.ambient = { 0.34f, 0.34f, 0.37f, 1.0f };
			sc.render = { 1.15f, 0.0f, 0.0f, 0.0f };
			ctx->UpdateSubresource(g.sceneCB.Get(), 0, nullptr, &sc, 0, 0);
			ID3D11Buffer* cbs[2] = { g.sceneCB.Get(), g.matCB.Get() };
			ctx->VSSetConstantBuffers(0, 1, cbs);
			ctx->PSSetConstantBuffers(0, 2, cbs);

			// opaque and cut-out first, then the see-through parts from the back to the front
			std::vector<const Part*> order;
			for (const auto& p : a_m.parts) {
				if (p.alpha == Alpha::kOpaque || p.alpha == Alpha::kCutout) order.push_back(&p);
			}
			const std::size_t        solid = order.size();
			std::vector<const Part*> see;
			for (const auto& p : a_m.parts) {
				if (p.alpha == Alpha::kBlend || p.alpha == Alpha::kAdditive) see.push_back(&p);
			}
			std::ranges::sort(see, [](const Part* a, const Part* b) { return a->depth > b->depth; });  // far (+Y) first
			order.insert(order.end(), see.begin(), see.end());

			std::size_t drawn = 0;
			for (std::size_t i = 0; i < order.size(); ++i) {
				const Part& p = *order[i];
				const bool  blended = i >= solid;
				ctx->OMSetBlendState(blended ? g.premul.Get() : g.opaque.Get(), nullptr, 0xFFFFFFFFu);
				ctx->OMSetDepthStencilState(blended ? g.depthRead.Get() : g.depthWrite.Get(), 0);

				D3D11_BUFFER_DESC      bd{};
				D3D11_SUBRESOURCE_DATA init{};
				ComPtr<ID3D11Buffer>   vb, ib;
				bd.Usage = D3D11_USAGE_IMMUTABLE;
				bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
				bd.ByteWidth = static_cast<UINT>(p.verts.size() * sizeof(Vertex));
				init.pSysMem = p.verts.data();
				if (FAILED(g.dev->CreateBuffer(&bd, &init, vb.GetAddressOf()))) continue;
				bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
				bd.ByteWidth = static_cast<UINT>(p.idx.size() * sizeof(std::uint16_t));
				init.pSysMem = p.idx.data();
				if (FAILED(g.dev->CreateBuffer(&bd, &init, ib.GetAddressOf()))) continue;

				const TexEntry* diffuse = Texture(p.tex[kDiffuse], true);
				const TexEntry* normal = p.unlit ? nullptr : Texture(p.tex[kNormal], false);
				const TexEntry* glow = (!p.unlit && p.emissiveEnabled) ? Texture(p.tex[kGlow], true) : nullptr;
				const TexEntry* env = (!p.unlit && p.envEnabled && p.envScale > 0.0f) ? Texture(p.tex[kEnv], true) : nullptr;
				if (env && !env->cube) env = nullptr;
				const TexEntry* envMask = env ? Texture(p.tex[kEnvMask], false) : nullptr;
				const TexEntry* spec = (!p.unlit && p.modelSpace) ? Texture(p.tex[kSpecular], false) : nullptr;

				ID3D11ShaderResourceView* srvs[6] = {
					diffuse ? diffuse->srv.Get() : g.white.Get(),
					normal ? normal->srv.Get() : g.flatNormal.Get(),
					glow ? glow->srv.Get() : g.black.Get(),
					env ? env->srv.Get() : nullptr,
					envMask ? envMask->srv.Get() : g.white.Get(),
					spec ? spec->srv.Get() : g.white.Get(),
				};
				ctx->PSSetShaderResources(0, 6, srvs);

				MaterialCB m{};
				XMStoreFloat4x4(&m.shapeRot, XMMatrixIdentity());
				for (int a = 0; a < 3; ++a)
					for (int b = 0; b < 3; ++b) m.shapeRot.m[a][b] = p.rot[b][a];  // a row vector times it rotates
				m.specCol = { p.spec[0], p.spec[1], p.spec[2], p.specStrength };
				const float em = p.unlit ? 1.0f : p.emissiveMult;
				m.emis = { p.emissive[0] * em, p.emissive[1] * em, p.emissive[2] * em, 0.0f };
				m.p0 = { p.alphaThreshold, p.materialAlpha, p.gloss, p.envScale };
				m.p1 = { normal ? 1.0f : 0.0f, p.modelSpace ? 1.0f : 0.0f, glow ? 1.0f : 0.0f, env ? 1.0f : 0.0f };
				m.p2 = { envMask ? 1.0f : 0.0f, spec ? 1.0f : 0.0f, p.vertexColors ? 1.0f : 0.0f, p.vertexAlpha ? 1.0f : 0.0f };
				m.p3 = { p.unlit ? 1.0f : 0.0f, static_cast<float>(static_cast<int>(p.alpha)), p.specEnabled ? 1.0f : 0.0f, p.emissiveEnabled ? 1.0f : 0.0f };
				m.uvSO = { p.uvScale[0], p.uvScale[1], p.uvOffset[0], p.uvOffset[1] };
				ctx->UpdateSubresource(g.matCB.Get(), 0, nullptr, &m, 0, 0);

				const UINT    stride = sizeof(Vertex), offset = 0;
				ID3D11Buffer* vbp = vb.Get();
				ctx->IASetVertexBuffers(0, 1, &vbp, &stride, &offset);
				ctx->IASetIndexBuffer(ib.Get(), DXGI_FORMAT_R16_UINT, 0);
				ctx->DrawIndexed(static_cast<UINT>(p.idx.size()), 0, 0);
				++drawn;
			}
			if (drawn == 0) return false;

			ID3D11Resource* src = g.color.Get();
			if (g.samples > 1) {
				ctx->ResolveSubresource(g.resolved.Get(), 0, g.color.Get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM);
				src = g.resolved.Get();
			}
			ctx->CopyResource(g.staging.Get(), src);
			D3D11_MAPPED_SUBRESOURCE mp{};
			if (FAILED(ctx->Map(g.staging.Get(), 0, D3D11_MAP_READ, 0, &mp))) return false;  // waits for the card: this is our own thread
			a_rgba.resize(static_cast<std::size_t>(kSize) * kSize * 4);
			for (UINT y = 0; y < kSize; ++y) std::memcpy(a_rgba.data() + static_cast<std::size_t>(y) * kSize * 4, static_cast<const std::uint8_t*>(mp.pData) + static_cast<std::size_t>(mp.RowPitch) * y, kSize * 4);
			ctx->Unmap(g.staging.Get(), 0);
			ctx->ClearState();
			(void)a_req;
			return true;
		}

		bool Process(const Request& a_req)
		{
			Model model;
			bool  loaded = false;
			// a broken .nif in a mod must not take the game down: the reading and the parsing are guarded
			Utils::SafeStage("NifIcons.Load", 0, [&]() { loaded = LoadModel(a_req, model); });
			if (!loaded) return false;
			std::vector<std::uint8_t> rgba;
			if (!Render(a_req, model, rgba)) return false;

			// IconStore mattes two passes (over black, over white); a premultiplied render gives both at once
			IconStore::CaptureData c;
			c.key = a_req.key;
			c.w = static_cast<int>(kSize);
			c.h = static_cast<int>(kSize);
			c.fmt = DXGI_FORMAT_R8G8B8A8_UNORM;
			c.iconSize = a_req.iconSize;
			c.brightness = a_req.brightness;
			c.save = a_req.save;
			c.black.resize(rgba.size());
			c.white.resize(rgba.size());
			for (std::size_t i = 0; i < rgba.size(); i += 4) {
				const int a = rgba[i + 3];
				for (int k = 0; k < 3; ++k) {
					const int v = rgba[i + k];
					c.black[i + k] = static_cast<std::uint8_t>(v);
					c.white[i + k] = static_cast<std::uint8_t>(std::min(255, v + 255 - a));
				}
				c.black[i + 3] = c.white[i + 3] = 255;
			}
			IconStore::SubmitCapture(std::move(c));
			return true;
		}

		void Worker(ComPtr<IDXGIAdapter> a_adapter, D3D_FEATURE_LEVEL a_level)
		{
			const bool ok = InitGpu(a_adapter.Get(), a_level);
			a_adapter.Reset();
			s_state = ok ? 1 : -1;
			if (!ok) logger::warn("[NifIcons] the own renderer is unavailable: icons are captured from the engine's item scene.");
			for (;;) {
				Request req;
				{
					std::unique_lock lk(s_mtx);
					s_cv.wait(lk, [] { return !s_queue.empty(); });
					req = std::move(s_queue.front());
					s_queue.pop_front();
				}
				if (s_clearTextures.exchange(false)) {
					s_tex.clear();
					s_texBytes = 0;
				}
				bool done = false;
				if (ok) {
					const auto t0 = std::chrono::steady_clock::now();
					done = Process(req);
					const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
					if (ms > 250) logger::info("[NifIcons] '{}' took {} ms.", req.key, ms);
				}
				{
					std::scoped_lock lk(s_mtx);
					s_done.push_back({ req.key, done });
				}
				--s_pending;
			}
		}
	}

	bool Start()
	{
		if (s_started.exchange(true)) return s_state.load() >= 0;
		auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton();
		auto* gameDev = data ? reinterpret_cast<ID3D11Device*>(data->forwarder) : nullptr;
		if (!gameDev) {
			logger::warn("[NifIcons] the game's device is not there yet: the own renderer is not started.");
			s_started = false;
			return false;
		}
		// the same video card as the game's
		ComPtr<IDXGIAdapter> adapter;
		{
			ComPtr<IDXGIDevice> dxgi;
			if (SUCCEEDED(gameDev->QueryInterface(IID_PPV_ARGS(dxgi.GetAddressOf())))) dxgi->GetAdapter(adapter.GetAddressOf());
		}
		const D3D_FEATURE_LEVEL level = std::max(gameDev->GetFeatureLevel(), D3D_FEATURE_LEVEL_11_0);
		std::thread(Worker, std::move(adapter), level).detach();  // lives as long as the game; never joined
		return true;
	}

	bool Available() noexcept { return s_started.load() && s_state.load() >= 0; }

	void Submit(Request a_request)
	{
		++s_pending;
		{
			std::scoped_lock lk(s_mtx);
			s_queue.push_back(std::move(a_request));
		}
		s_cv.notify_one();
	}

	std::size_t Pending() noexcept { return s_pending.load(); }

	std::vector<Done> TakeDone()
	{
		std::scoped_lock lk(s_mtx);
		return std::exchange(s_done, {});
	}

	void ClearTextureCache() { s_clearTextures = true; }
}

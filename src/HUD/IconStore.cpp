#include "HUD/IconStore.h"
#include "Utils/FormUtils.h"

#include <condition_variable>
#include <cstdio>
#include <io.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace Elerium::HUD::IconStore
{
	namespace
	{
		using Microsoft::WRL::ComPtr;

		constexpr std::uint32_t kFileMagic = 0x4B504945;  // 'EIPK'
		constexpr std::uint32_t kFileVersion = 1;
		constexpr std::uint32_t kRecMagic = 0x31524945;   // 'EIR1'
		constexpr std::uint16_t kFlagDeleted = 1;
		constexpr std::size_t   kMaxKey = 512;
		constexpr std::uint32_t kMaxData = 16u << 20;

		struct RecHeader
		{
			std::uint32_t magic;
			std::uint16_t keyLen;
			std::uint16_t flags;
			std::uint32_t dataLen;
		};
		static_assert(sizeof(RecHeader) == 12);

		std::filesystem::path Root() { return std::filesystem::path{ "Data" } / "SKSE" / "Plugins" / "EleriumUI" / "ItemIcons"; }
		std::filesystem::path PackPath() { return Root() / "v4" / "icons.pack"; }
		std::filesystem::path OldDir() { return Root() / "v3"; }
		std::filesystem::path MovedMarker() { return Root() / "v4" / "v3_moved.txt"; }

		// ---------------------------------------------------------------- the thread and its queues
		// All of it is created once and never destroyed: the thread may still be busy when the game exits.
		struct State
		{
			std::mutex                         mtx;
			std::condition_variable            cv;
			std::deque<std::function<void()>>  tasks;
			std::atomic<std::size_t>           backlog{ 0 };

			std::mutex          outMtx;
			std::vector<Ready>  ready;
			std::vector<std::string> newKeys;
			std::atomic<bool>   indexReady{ false };
			bool                started{ false };
		};
		State& S()
		{
			static auto* s = new State;
			return *s;
		}

		void Post(std::function<void()> a_task)
		{
			auto& s = S();
			{
				std::scoped_lock lk(s.mtx);
				s.tasks.push_back(std::move(a_task));
				++s.backlog;
			}
			s.cv.notify_one();
		}

		void Deliver(Ready a_r)
		{
			auto& s = S();
			std::scoped_lock lk(s.outMtx);
			s.ready.push_back(std::move(a_r));
		}

		void PublishKey(std::string a_key)
		{
			auto& s = S();
			std::scoped_lock lk(s.outMtx);
			s.newKeys.push_back(std::move(a_key));
		}

		// ---------------------------------------------------------------- the pack (this thread only)
		struct Entry
		{
			std::uint64_t offset;  // of the data
			std::uint32_t length;
		};

		std::FILE*                             g_pack = nullptr;
		std::unordered_map<std::string, Entry> g_index;
		std::uint64_t                          g_dead = 0;  // bytes of records something newer replaced

		std::uint64_t FileSize(std::FILE* a_f)
		{
			const auto at = _ftelli64(a_f);
			_fseeki64(a_f, 0, SEEK_END);
			const auto size = _ftelli64(a_f);
			_fseeki64(a_f, at, SEEK_SET);
			return size < 0 ? 0 : static_cast<std::uint64_t>(size);
		}

		bool WriteHeader(std::FILE* a_f)
		{
			const std::uint32_t h[2]{ kFileMagic, kFileVersion };
			_fseeki64(a_f, 0, SEEK_SET);
			return std::fwrite(h, sizeof h, 1, a_f) == 1 && std::fflush(a_f) == 0;
		}

		bool OpenFresh()
		{
			std::error_code ec;
			std::filesystem::create_directories(PackPath().parent_path(), ec);
			if (g_pack) std::fclose(g_pack);
			g_pack = _wfopen(PackPath().c_str(), L"w+b");
			g_index.clear();
			g_dead = 0;
			return g_pack && WriteHeader(g_pack);
		}

		// reads every record's header; a record cut short (the game closed while writing) ends the pack
		void ReadIndex()
		{
			g_index.clear();
			g_dead = 0;
			const std::uint64_t size = FileSize(g_pack);
			std::uint32_t       h[2]{};
			_fseeki64(g_pack, 0, SEEK_SET);
			if (size < sizeof h || std::fread(h, sizeof h, 1, g_pack) != 1 || h[0] != kFileMagic || h[1] != kFileVersion) {
				logger::warn("[IconStore] the icon pack is not one of ours or of another version: started anew.");
				OpenFresh();
				return;
			}
			std::uint64_t pos = sizeof h;
			std::string   key;
			while (pos + sizeof(RecHeader) <= size) {
				RecHeader rh{};
				_fseeki64(g_pack, static_cast<long long>(pos), SEEK_SET);
				if (std::fread(&rh, sizeof rh, 1, g_pack) != 1 || rh.magic != kRecMagic || rh.keyLen == 0 || rh.keyLen > kMaxKey ||
				    rh.dataLen > kMaxData || pos + sizeof rh + rh.keyLen + rh.dataLen > size) {
					break;
				}
				key.resize(rh.keyLen);
				if (std::fread(key.data(), 1, rh.keyLen, g_pack) != rh.keyLen) break;
				const std::uint64_t recSize = sizeof rh + rh.keyLen + rh.dataLen;
				if (auto it = g_index.find(key); it != g_index.end()) {
					g_dead += sizeof rh + key.size() + it->second.length;
					g_index.erase(it);
				}
				if (rh.flags & kFlagDeleted) {
					g_dead += recSize;
				} else {
					g_index.emplace(key, Entry{ pos + sizeof rh + rh.keyLen, rh.dataLen });
				}
				pos += recSize;
			}
			if (pos < size) {
				logger::warn("[IconStore] the icon pack ends in a broken record at {} of {} bytes: cut there.", pos, size);
				std::fflush(g_pack);
				_chsize_s(_fileno(g_pack), static_cast<long long>(pos));
			}
		}

		bool Append(const std::string& a_key, const std::uint8_t* a_data, std::uint32_t a_len, std::uint16_t a_flags = 0)
		{
			if (!g_pack || a_key.empty() || a_key.size() > kMaxKey) return false;
			_fseeki64(g_pack, 0, SEEK_END);
			const auto      pos = static_cast<std::uint64_t>(_ftelli64(g_pack));
			const RecHeader rh{ kRecMagic, static_cast<std::uint16_t>(a_key.size()), a_flags, a_len };
			const bool      ok = std::fwrite(&rh, sizeof rh, 1, g_pack) == 1 && std::fwrite(a_key.data(), 1, a_key.size(), g_pack) == a_key.size() &&
			                (a_len == 0 || std::fwrite(a_data, 1, a_len, g_pack) == a_len) && std::fflush(g_pack) == 0;
			if (!ok) {
				logger::warn("[IconStore] could not write '{}' to the icon pack.", a_key);
				return false;
			}
			if (auto it = g_index.find(a_key); it != g_index.end()) g_dead += sizeof rh + a_key.size() + it->second.length;
			if (a_flags & kFlagDeleted) {
				g_index.erase(a_key);
			} else {
				g_index[a_key] = Entry{ pos + sizeof rh + a_key.size(), a_len };
			}
			return true;
		}

		bool Read(const std::string& a_key, std::vector<std::uint8_t>& a_out)
		{
			const auto it = g_index.find(a_key);
			if (!g_pack || it == g_index.end()) return false;
			a_out.resize(it->second.length);
			_fseeki64(g_pack, static_cast<long long>(it->second.offset), SEEK_SET);
			return std::fread(a_out.data(), 1, a_out.size(), g_pack) == a_out.size();
		}

		// many replaced records: the live ones are written to a new pack that takes the old one's place
		void CompactIfWorth()
		{
			const std::uint64_t size = FileSize(g_pack);
			if (g_dead < (4u << 20) || g_dead * 10 < size * 3) return;
			const auto tmpPath = std::filesystem::path(PackPath()).concat(L".tmp");
			std::FILE* out = _wfopen(tmpPath.c_str(), L"w+b");
			if (!out) return;
			bool                      ok = WriteHeader(out);
			std::vector<std::uint8_t> buf;
			for (const auto& [key, e] : g_index) {
				if (!ok) break;
				if (!Read(key, buf)) continue;
				const RecHeader rh{ kRecMagic, static_cast<std::uint16_t>(key.size()), 0, static_cast<std::uint32_t>(buf.size()) };
				ok = std::fwrite(&rh, sizeof rh, 1, out) == 1 && std::fwrite(key.data(), 1, key.size(), out) == key.size() &&
				     std::fwrite(buf.data(), 1, buf.size(), out) == buf.size();
			}
			ok = ok && std::fflush(out) == 0;
			std::fclose(out);
			if (!ok) {
				std::error_code ec;
				std::filesystem::remove(tmpPath, ec);
				return;
			}
			std::fclose(g_pack);
			g_pack = nullptr;
			if (!::MoveFileExW(tmpPath.c_str(), PackPath().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
				logger::warn("[IconStore] the compacted icon pack could not replace the old one.");
			}
			g_pack = _wfopen(PackPath().c_str(), L"r+b");
			if (!g_pack) {
				OpenFresh();
				return;
			}
			ReadIndex();
			logger::info("[IconStore] icon pack compacted: {} -> {} bytes.", size, FileSize(g_pack));
		}

		// ---------------------------------------------------------------- WIC (this thread only)
		IWICImagingFactory* Wic()
		{
			static IWICImagingFactory* f = [] {
				IWICImagingFactory* p = nullptr;
				::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&p));
				return p;
			}();
			return f;
		}

		bool DecodePng(const std::vector<std::uint8_t>& a_png, std::vector<std::uint8_t>& a_rgba, int& a_w, int& a_h)
		{
			auto* f = Wic();
			if (!f || a_png.empty()) return false;
			ComPtr<IWICStream>            stream;
			ComPtr<IWICBitmapDecoder>     dec;
			ComPtr<IWICBitmapFrameDecode> frame;
			ComPtr<IWICFormatConverter>   conv;
			UINT                          w = 0, h = 0;
			if (FAILED(f->CreateStream(&stream)) ||
			    FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(a_png.data()), static_cast<DWORD>(a_png.size()))) ||
			    FAILED(f->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &dec)) ||
			    FAILED(dec->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || w > 4096 || h > 4096 ||
			    FAILED(f->CreateFormatConverter(&conv)) ||
			    FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
				return false;
			}
			a_rgba.resize(static_cast<std::size_t>(w) * h * 4);
			if (FAILED(conv->CopyPixels(nullptr, w * 4, static_cast<UINT>(a_rgba.size()), a_rgba.data()))) return false;
			a_w = static_cast<int>(w);
			a_h = static_cast<int>(h);
			return true;
		}

		bool EncodePng(const std::vector<std::uint8_t>& a_rgba, int a_w, int a_h, std::vector<std::uint8_t>& a_png)
		{
			auto* f = Wic();
			if (!f) return false;
			std::vector<std::uint8_t> bgra(a_rgba.size());  // WIC's common PNG path wants BGRA
			for (std::size_t i = 0; i + 3 < a_rgba.size(); i += 4) {
				bgra[i + 0] = a_rgba[i + 2];
				bgra[i + 1] = a_rgba[i + 1];
				bgra[i + 2] = a_rgba[i + 0];
				bgra[i + 3] = a_rgba[i + 3];
			}
			ComPtr<IStream> mem;
			if (FAILED(::CreateStreamOnHGlobal(nullptr, TRUE, &mem))) return false;
			ComPtr<IWICBitmapEncoder>     enc;
			ComPtr<IWICBitmapFrameEncode> frame;
			WICPixelFormatGUID            fmt = GUID_WICPixelFormat32bppBGRA;
			if (FAILED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) || FAILED(enc->Initialize(mem.Get(), WICBitmapEncoderNoCache)) ||
			    FAILED(enc->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr)) ||
			    FAILED(frame->SetSize(static_cast<UINT>(a_w), static_cast<UINT>(a_h))) || FAILED(frame->SetPixelFormat(&fmt)) ||
			    fmt != GUID_WICPixelFormat32bppBGRA ||
			    FAILED(frame->WritePixels(static_cast<UINT>(a_h), static_cast<UINT>(a_w * 4), static_cast<UINT>(bgra.size()), bgra.data())) ||
			    FAILED(frame->Commit()) || FAILED(enc->Commit())) {
				return false;
			}
			STATSTG st{};
			if (FAILED(mem->Stat(&st, STATFLAG_NONAME))) return false;
			a_png.resize(static_cast<std::size_t>(st.cbSize.QuadPart));
			const LARGE_INTEGER zero{};
			ULONG               got = 0;
			return SUCCEEDED(mem->Seek(zero, STREAM_SEEK_SET, nullptr)) &&
			       SUCCEEDED(mem->Read(a_png.data(), static_cast<ULONG>(a_png.size()), &got)) && got == a_png.size();
		}

		// ---------------------------------------------------------------- the capture's pixels
		struct Rgb
		{
			float r, g, b;
		};

		inline Rgb ReadPixel(const std::uint8_t* a_p, DXGI_FORMAT a_fmt)
		{
			switch (a_fmt) {
			case DXGI_FORMAT_B8G8R8A8_UNORM:
			case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
			case DXGI_FORMAT_B8G8R8X8_UNORM:
			case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
				return { a_p[2] / 255.0f, a_p[1] / 255.0f, a_p[0] / 255.0f };
			case DXGI_FORMAT_R10G10B10A2_UNORM:
				{
					std::uint32_t v;
					std::memcpy(&v, a_p, 4);
					return { (v & 0x3FF) / 1023.0f, ((v >> 10) & 0x3FF) / 1023.0f, ((v >> 20) & 0x3FF) / 1023.0f };
				}
			default:  // R8G8B8A8 family
				return { a_p[0] / 255.0f, a_p[1] / 255.0f, a_p[2] / 255.0f };
			}
		}

		// Lifts a dark capture towards a target mean brightness. The curve f(c) = g*c / (1 + (g-1)*c)
		// is steep near black and keeps white white, so highlights never clip; the gain is capped so
		// black things stay dark, and bright icons are left alone.
		void NormalizeBrightness(std::vector<std::uint8_t>& a_rgba, float a_target)
		{
			if (a_target <= 0.0f) return;
			std::vector<float> luma;
			std::vector<float> wgt;
			luma.reserve(a_rgba.size() / 4);
			wgt.reserve(a_rgba.size() / 4);
			for (std::size_t i = 0; i + 3 < a_rgba.size(); i += 4) {
				const float a = a_rgba[i + 3] / 255.0f;
				if (a < 0.5f) continue;
				luma.push_back((0.2126f * a_rgba[i] + 0.7152f * a_rgba[i + 1] + 0.0722f * a_rgba[i + 2]) / 255.0f);
				wgt.push_back(a);
			}
			if (luma.size() < 16) return;
			auto meanAt = [&](float g) {
				double s = 0.0, w = 0.0;
				for (std::size_t i = 0; i < luma.size(); ++i) {
					s += wgt[i] * (g * luma[i] / (1.0f + (g - 1.0f) * luma[i]));
					w += wgt[i];
				}
				return static_cast<float>(s / w);
			};
			if (meanAt(1.0f) >= a_target) return;
			constexpr float kMaxGain = 3.0f;
			float lo = 1.0f, hi = kMaxGain;
			if (meanAt(hi) <= a_target) {
				lo = hi;
			} else {
				for (int k = 0; k < 18; ++k) {
					const float mid = 0.5f * (lo + hi);
					(meanAt(mid) < a_target ? lo : hi) = mid;
				}
			}
			const float g = lo;
			if (g <= 1.01f) return;
			std::uint8_t lut[256];
			for (int c = 0; c < 256; ++c) {
				const float v = c / 255.0f;
				lut[c] = static_cast<std::uint8_t>(std::clamp(g * v / (1.0f + (g - 1.0f) * v), 0.0f, 1.0f) * 255.0f + 0.5f);
			}
			for (std::size_t i = 0; i + 3 < a_rgba.size(); i += 4) {
				a_rgba[i] = lut[a_rgba[i]];
				a_rgba[i + 1] = lut[a_rgba[i + 1]];
				a_rgba[i + 2] = lut[a_rgba[i + 2]];
			}
		}

		// Matte (colour from the black pass, alpha from the difference of the two), crop to what was
		// drawn, fit into the icon size (box filter on premultiplied colour), even out the brightness.
		bool BuildIcon(const CaptureData& a_c, std::vector<std::uint8_t>& a_out, int& a_ow, int& a_oh)
		{
			const int w = a_c.w, h = a_c.h;
			if (w <= 0 || h <= 0 || a_c.black.size() < static_cast<std::size_t>(w) * h * 4 || a_c.white.size() < a_c.black.size()) return false;
			std::vector<float> rgba(static_cast<std::size_t>(w) * h * 4, 0.0f);
			int minX = w, minY = h, maxX = -1, maxY = -1;
			for (int y = 0; y < h; ++y) {
				const auto* rowB = a_c.black.data() + static_cast<std::size_t>(y) * w * 4;
				const auto* rowW = a_c.white.data() + static_cast<std::size_t>(y) * w * 4;
				for (int x = 0; x < w; ++x) {
					const Rgb   b = ReadPixel(rowB + x * 4, a_c.fmt);
					const Rgb   wh = ReadPixel(rowW + x * 4, a_c.fmt);
					const float diff = ((wh.r - b.r) + (wh.g - b.g) + (wh.b - b.b)) / 3.0f;
					const float a = std::clamp(1.0f - diff, 0.0f, 1.0f);
					if (a < 0.02f) continue;
					float* o = &rgba[(static_cast<std::size_t>(y) * w + x) * 4];
					o[0] = std::clamp(b.r, 0.0f, a);  // premultiplied colour is the black pass itself
					o[1] = std::clamp(b.g, 0.0f, a);
					o[2] = std::clamp(b.b, 0.0f, a);
					o[3] = a;
					minX = std::min(minX, x);
					minY = std::min(minY, y);
					maxX = std::max(maxX, x);
					maxY = std::max(maxY, y);
				}
			}
			if (maxX < minX || maxY < minY) return false;  // nothing was drawn
			minX = std::max(0, minX - 2);
			minY = std::max(0, minY - 2);
			maxX = std::min(w - 1, maxX + 2);
			maxY = std::min(h - 1, maxY + 2);
			const int   tw = maxX - minX + 1;
			const int   th = maxY - minY + 1;
			const float scale = std::min(1.0f, static_cast<float>(a_c.iconSize) / static_cast<float>(std::max(tw, th)));
			const int   ow = std::max(1, static_cast<int>(std::lround(tw * scale)));
			const int   oh = std::max(1, static_cast<int>(std::lround(th * scale)));
			a_out.assign(static_cast<std::size_t>(ow) * oh * 4, 0);
			const float inv = 1.0f / scale;
			for (int oy = 0; oy < oh; ++oy) {
				const int sy0 = minY + static_cast<int>(oy * inv);
				const int sy1 = std::min(maxY + 1, minY + std::max(static_cast<int>((oy + 1) * inv), static_cast<int>(oy * inv) + 1));
				for (int ox = 0; ox < ow; ++ox) {
					const int sx0 = minX + static_cast<int>(ox * inv);
					const int sx1 = std::min(maxX + 1, minX + std::max(static_cast<int>((ox + 1) * inv), static_cast<int>(ox * inv) + 1));
					float     acc[4]{ 0, 0, 0, 0 };
					int       n = 0;
					for (int sy = sy0; sy < sy1; ++sy) {
						for (int sx = sx0; sx < sx1; ++sx) {
							const float* p = &rgba[(static_cast<std::size_t>(sy) * w + sx) * 4];
							acc[0] += p[0];
							acc[1] += p[1];
							acc[2] += p[2];
							acc[3] += p[3];
							++n;
						}
					}
					if (n == 0 || acc[3] <= 0.0f) continue;
					const float a = acc[3] / n;
					auto*       d = &a_out[(static_cast<std::size_t>(oy) * ow + ox) * 4];
					d[0] = static_cast<std::uint8_t>(std::clamp(acc[0] / acc[3], 0.0f, 1.0f) * 255.0f + 0.5f);
					d[1] = static_cast<std::uint8_t>(std::clamp(acc[1] / acc[3], 0.0f, 1.0f) * 255.0f + 0.5f);
					d[2] = static_cast<std::uint8_t>(std::clamp(acc[2] / acc[3], 0.0f, 1.0f) * 255.0f + 0.5f);
					d[3] = static_cast<std::uint8_t>(std::clamp(a, 0.0f, 1.0f) * 255.0f + 0.5f);
				}
			}
			NormalizeBrightness(a_out, a_c.brightness);
			a_ow = ow;
			a_oh = oh;
			return true;
		}

		// ---------------------------------------------------------------- the first task
		void LoadAndMove()
		{
			std::error_code ec;
			std::filesystem::create_directories(PackPath().parent_path(), ec);
			g_pack = _wfopen(PackPath().c_str(), L"r+b");
			if (!g_pack) {
				OpenFresh();
			} else {
				ReadIndex();
				CompactIfWorth();
			}
			for (const auto& [key, e] : g_index) PublishKey(key);
			S().indexReady.store(true, std::memory_order_release);
			logger::info("[IconStore] icon pack: {} icon(s).", g_index.size());

			// the icons of the folder before the pack: moved in once (the folder itself is left as it is)
			if (std::filesystem::exists(MovedMarker(), ec) || !std::filesystem::exists(OldDir(), ec)) return;
			std::size_t               moved = 0;
			std::vector<std::uint8_t> buf;
			for (const auto& e : std::filesystem::directory_iterator(OldDir(), ec)) {
				if (!e.is_regular_file(ec)) continue;
				const auto& p = e.path();
				if (FormUtils::ToLower(FormUtils::PathToUtf8(p.extension())) != ".png") continue;
				const std::string key = FormUtils::ToLower(FormUtils::PathToUtf8(p.stem()));
				if (key.empty() || g_index.contains(key)) continue;
				std::FILE* in = _wfopen(p.c_str(), L"rb");
				if (!in) continue;
				const std::uint64_t size = FileSize(in);
				buf.resize(static_cast<std::size_t>(std::min<std::uint64_t>(size, kMaxData)));
				const bool got = !buf.empty() && std::fread(buf.data(), 1, buf.size(), in) == buf.size();
				std::fclose(in);
				if (got && Append(key, buf.data(), static_cast<std::uint32_t>(buf.size()))) {
					PublishKey(key);
					++moved;
				}
			}
			if (std::FILE* m = _wfopen(MovedMarker().c_str(), L"wb")) {
				std::fputs("The icons of ItemIcons\\v3 are in icons.pack now; that folder is no longer read and can be deleted.\n", m);
				std::fclose(m);
			}
			logger::info("[IconStore] {} icon(s) moved from the v3 folder into the pack.", moved);
		}

		void ThreadMain()
		{
			::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
			auto& s = S();
			for (;;) {
				std::function<void()> task;
				{
					std::unique_lock lk(s.mtx);
					s.cv.wait(lk, [&] { return !s.tasks.empty(); });
					task = std::move(s.tasks.front());
					s.tasks.pop_front();
				}
				try {
					task();
				} catch (const std::exception& e) {
					logger::error("[IconStore] task failed: {}", e.what());
				} catch (...) {
					logger::error("[IconStore] task failed.");
				}
				--s.backlog;
			}
		}
	}

	void Start()
	{
		auto& s = S();
		{
			std::scoped_lock lk(s.mtx);
			if (s.started) return;
			s.started = true;
		}
		std::thread(ThreadMain).detach();
		Post(LoadAndMove);
	}

	bool IndexReady() noexcept { return S().indexReady.load(std::memory_order_acquire); }

	std::vector<std::string> TakeNewDiskKeys()
	{
		auto& s = S();
		std::scoped_lock lk(s.outMtx);
		return std::exchange(s.newKeys, {});
	}

	void RequestRead(std::string a_key)
	{
		Post([key = std::move(a_key)]() mutable {
			Ready r;
			r.key = std::move(key);
			std::vector<std::uint8_t> png;
			if (Read(r.key, png) && DecodePng(png, r.rgba, r.w, r.h)) {
				r.ok = true;
			} else if (g_index.contains(r.key)) {
				logger::warn("[IconStore] '{}' could not be read back: it will be captured again.", r.key);
				Append(r.key, nullptr, 0, kFlagDeleted);
			}
			Deliver(std::move(r));
		});
	}

	void SubmitCapture(CaptureData a_data)
	{
		Post([c = std::move(a_data)]() {
			Ready r;
			r.key = c.key;
			r.captured = true;
			if (BuildIcon(c, r.rgba, r.w, r.h)) {
				r.ok = true;
				std::vector<std::uint8_t> png;
				if (c.save && EncodePng(r.rgba, r.w, r.h, png)) Append(c.key, png.data(), static_cast<std::uint32_t>(png.size()));
			} else {
				logger::info("[ItemCapture] '{}' rendered empty; using the fallback icon.", c.key);
			}
			Deliver(std::move(r));
		});
	}

	std::vector<Ready> TakeReady(std::size_t a_max)
	{
		auto&              s = S();
		std::vector<Ready> out;
		std::scoped_lock   lk(s.outMtx);
		if (s.ready.size() <= a_max) return std::exchange(s.ready, {});
		out.reserve(a_max);
		std::move(s.ready.begin(), s.ready.begin() + static_cast<std::ptrdiff_t>(a_max), std::back_inserter(out));
		s.ready.erase(s.ready.begin(), s.ready.begin() + static_cast<std::ptrdiff_t>(a_max));
		return out;
	}

	void ResetAll()
	{
		Post([]() {
			OpenFresh();
			logger::info("[IconStore] every icon on disk dropped.");
		});
	}

	std::size_t Backlog() noexcept { return S().backlog.load(std::memory_order_relaxed); }
}

#include "tape.h"
#define NOMINMAX
#include <windows.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
using Microsoft::WRL::ComPtr;
namespace pv {
Jpeg::Jpeg() { com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)); CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)); }
Jpeg::~Jpeg() { if (wic) wic->Release(); if (com) CoUninitialize(); }
bool Jpeg::pack(const uint8_t *px, int stride, int w, int h, std::vector<uint8_t> &out) {
	if (!wic) return false;
	bgr.resize((size_t)w * h * 3); for (int y = 0; y < h; y++) { const uint8_t *a = px + (size_t)y * stride; uint8_t *o = &bgr[(size_t)y * w * 3]; for (int x = 0; x < w; x++, a += 4, o += 3) { o[0] = a[0]; o[1] = a[1]; o[2] = a[2]; } }
	ComPtr<IStream> s; s.Attach(SHCreateMemStream(nullptr, 0)); ComPtr<IWICBitmapEncoder> e; ComPtr<IWICBitmapFrameEncode> f; ComPtr<IPropertyBag2> p; if (!s) return false;
	if (FAILED(wic->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &e)) || FAILED(e->Initialize(s.Get(), WICBitmapEncoderNoCache)) || FAILED(e->CreateNewFrame(&f, &p))) return false;
	PROPBAG2 o = {}; o.pstrName = const_cast<LPOLESTR>(L"ImageQuality"); VARIANT v; VariantInit(&v); v.vt = VT_R4; v.fltVal = .8f; p->Write(1, &o, &v);
	WICPixelFormatGUID k = GUID_WICPixelFormat24bppBGR;
	if (FAILED(f->Initialize(p.Get())) || FAILED(f->SetSize(w, h)) || FAILED(f->SetPixelFormat(&k)) || k != GUID_WICPixelFormat24bppBGR || FAILED(f->WritePixels(h, w * 3, (UINT)bgr.size(), bgr.data())) || FAILED(f->Commit()) || FAILED(e->Commit())) return false;
	STATSTG z; if (FAILED(s->Stat(&z, STATFLAG_NONAME))) return false; out.resize((size_t)z.cbSize.QuadPart); LARGE_INTEGER zero = {}; ULONG got = 0; s->Seek(zero, STREAM_SEEK_SET, nullptr);
	return SUCCEEDED(s->Read(out.data(), (ULONG)out.size(), &got)) && got == out.size();
}
bool Jpeg::unpack(const std::vector<uint8_t> &in, int w, int h, std::vector<uint8_t> &out) {
	ComPtr<IWICStream> s; ComPtr<IWICBitmapDecoder> d; ComPtr<IWICBitmapFrameDecode> f; ComPtr<IWICFormatConverter> c; out.resize((size_t)w * h * 4);
	return wic && SUCCEEDED(wic->CreateStream(&s)) && SUCCEEDED(s->InitializeFromMemory(const_cast<BYTE *>(in.data()), (DWORD)in.size())) && SUCCEEDED(wic->CreateDecoderFromStream(s.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &d)) && SUCCEEDED(d->GetFrame(0, &f))
		&& SUCCEEDED(wic->CreateFormatConverter(&c)) && SUCCEEDED(c->Initialize(f.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) && SUCCEEDED(c->CopyPixels(nullptr, w * 4, (UINT)out.size(), out.data()));
}
void Tape::add(Still &&s) { std::lock_guard<std::mutex> l(mx); n += s.jpg.size(); q.push_back(std::move(s)); while (q.size() > 1 && (q.back().t - q.front().t > SECONDS || q.back().t < q.front().t || n > BYTES)) { n -= q.front().jpg.size(); q.pop_front(); } }
std::vector<Still> Tape::cut(double a, double b) const { std::lock_guard<std::mutex> l(mx); std::vector<Still> o; for (auto &s : q) if (s.t >= a && s.t <= b) o.push_back(s); return o; }
size_t Tape::bytes() const { std::lock_guard<std::mutex> l(mx); return n; }
size_t Tape::count() const { std::lock_guard<std::mutex> l(mx); return q.size(); }
void Tape::clear() { std::lock_guard<std::mutex> l(mx); q.clear(); n = 0; }
static const double LEAD = .35, TAIL = .18, BACK = 2.8, STEP = 1 / 60., FINE = 1 / 240.;
V2 Replay::at(double t) const {
	if (t <= path.front().t) return {path.front().x, path.front().y}; if (t >= path.back().t) return {path.back().x, path.back().y};
	auto b = std::lower_bound(path.begin(), path.end(), t, [](const Spot &s, double v) { return s.t < v; }), a = b - 1; double k = (t - a->t) / std::max(1e-6, b->t - a->t); return {a->x + (b->x - a->x) * k, a->y + (b->y - a->y) * k};
}
bool Replay::seen(double t) const { auto b = std::lower_bound(path.begin(), path.end(), t, [](const Spot &s, double v) { return s.t < v; }); return (b != path.end() && b->t - t < .08) || (b != path.begin() && t - (b - 1)->t < .08); }
static V2 along(const std::vector<V2> &v, double i) { i = std::clamp(i, 0., v.size() - 1.); size_t a = (size_t)i, b = std::min(a + 1, v.size() - 1); double k = i - a; return {v[a].x + (v[b].x - v[a].x) * k, v[a].y + (v[b].y - v[a].y) * k}; }
V2 Replay::look(double t) const { return along(cam, (t - from) / STEP); }
V2 Replay::ball(double t) const { return along(line, (t - start) / FINE); }
static std::vector<V2> smooth(const Replay &r, double a, double b, double step, double sigma) {
	std::vector<V2> o; int n = (int)((b - a) / step) + 1, R = (int)(3 * sigma / step);
	for (int i = 0; i < n; i++) { V2 s; double k = 0; for (int j = -R; j <= R; j++) { double u = j * step / sigma, g = std::exp(-u * u / 2); V2 q = r.at(a + (i + j) * step); s.x += q.x * g; s.y += q.y * g; k += g; } o.push_back({s.x / k, s.y / k}); }
	return o;
}

std::shared_ptr<Replay> Replay::make(const Tape &tape, std::vector<Spot> p, double end, double L, const std::string &player, const std::string &drain, std::string &why) {
	auto r = std::make_shared<Replay>(); std::sort(p.begin(), p.end(), [](const Spot &a, const Spot &b) { return a.t != b.t ? a.t < b.t : a.low > b.low; });
	// Walk back from the drain and only keep what one ball could have done
	for (auto i = p.rbegin(); i != p.rend(); ++i) {
		if (i->t > end + .02) continue; if (r->path.empty()) { if (end - i->t > .3) break; r->path.push_back(*i); continue; }
		const Spot &n = r->path.back(); double d = n.t - i->t; if (d < .004) continue; if (d > .8 || i->t < end - BACK) break;
		if (std::hypot(n.x - i->x, n.y - i->y) < 48 * d * 60 + .4 * L) r->path.push_back(*i);
	}
	std::reverse(r->path.begin(), r->path.end()); if (r->path.size() < 10) { why = "only " + std::to_string(r->path.size()) + " looks at the ball"; return nullptr; }
	r->start = r->path.front().t; r->end = r->path.back().t; if (r->end - r->start < .6) { why = "only " + std::to_string((int)((r->end - r->start) * 1000)) + " ms of the ball"; return nullptr; } r->L = L;
	auto f = tape.cut(r->start - LEAD, r->end + TAIL + .02); if (f.empty()) { why = "no pictures"; return nullptr; }
	for (auto &s : f) if (s.x == f.back().x && s.y == f.back().y && s.w == f.back().w && s.h == f.back().h) r->frames.push_back(std::move(s));      // the picture's edges can move once, right after the start
	auto &z = r->frames; if (z.size() < 30 || z.front().t > r->start + .1 || z.back().t < r->end) { why = "pictures don't cover the drain"; return nullptr; }
	r->from = z.front().t; r->stop = z.back().t; r->w = z[0].w; r->h = z[0].h; for (auto &s : r->path) { s.x -= z[0].x; s.y -= z[0].y; }
	r->cam = smooth(*r, r->from, r->stop, STEP, .16); r->line = smooth(*r, r->start, r->end, FINE, .02);
	r->title = "Drain replay"; r->line1 = player; r->line2 = drain; return r;
}
}

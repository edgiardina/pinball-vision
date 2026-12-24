#define NOMINMAX
#include <windows.h>
#include <objidl.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>
using std::min; using std::max;                                              // gdiplus.h wants these
#include <gdiplus.h>
#include "net.h"
#include "heat.h"

namespace pv {
static const int CELL = 8;
static double nowMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static std::string base64(const uint8_t *p, size_t n) {
	const char *a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; std::string o; o.reserve(n * 4 / 3 + 4);
	for (size_t i = 0; i < n; i += 3) { uint32_t v = p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0); o += a[v >> 18]; o += a[v >> 12 & 63]; o += i + 1 < n ? a[v >> 6 & 63] : '='; o += i + 2 < n ? a[v & 63] : '='; }
	return o;
}
static std::string jpeg(std::vector<uint8_t> &bgr, int w, int h) {
	using namespace Gdiplus; std::string out; ULONG_PTR tok; GdiplusStartupInput si; if (GdiplusStartup(&tok, &si, nullptr) != Ok) return out;
	{
		Bitmap bm(w, h, PixelFormat24bppRGB); BitmapData d; Rect all(0, 0, w, h);
		if (bm.LockBits(&all, ImageLockModeWrite, PixelFormat24bppRGB, &d) == Ok) { for (int y = 0; y < h; y++) memcpy((uint8_t *)d.Scan0 + (ptrdiff_t)y * d.Stride, &bgr[(size_t)y * w * 3], (size_t)w * 3); bm.UnlockBits(&d); }
		CLSID id; CLSIDFromString(L"{557CF401-1A04-11D3-9A73-0000F81EF32E}", &id);    // the JPEG encoder that comes with Windows
		ULONG q = 88; EncoderParameters ep; ep.Count = 1; ep.Parameter[0].Guid = EncoderQuality; ep.Parameter[0].Type = EncoderParameterValueTypeLong; ep.Parameter[0].NumberOfValues = 1; ep.Parameter[0].Value = &q;
		IStream *s = nullptr; if (CreateStreamOnHGlobal(nullptr, TRUE, &s) == S_OK) {
			HGLOBAL g; STATSTG st; if (bm.Save(s, &id, &ep) == Ok && s->Stat(&st, STATFLAG_NONAME) == S_OK && GetHGlobalFromStream(s, &g) == S_OK) { out = base64((uint8_t *)GlobalLock(g), (size_t)st.cbSize.QuadPart); GlobalUnlock(g); }
			s->Release();
		}
	}
	GdiplusShutdown(tok); return out;
}

Heat::Heat(const std::wstring &d, bool g) : dir(d), gpu(g) {}
Heat::~Heat() = default;
Box Heat::box() const { std::lock_guard<std::mutex> g(mx); return bx; }

void Heat::aim(const Arm &a, const Arm &b, const std::vector<Arm> &all, int split, bool moved) {
	std::lock_guard<std::mutex> g(mx); l = a; r = b; L = std::max(a.L, b.L); splitY = split; xa = a.p.x; xb = b.p.x;
	for (auto &q : all) if (std::abs(q.p.y - a.p.y) < 2 * L) { xa = std::min(xa, q.p.x); xb = std::max(xb, q.p.x); }
	if (moved) { steps.clear(); idle.clear(); watched = 0; }
	sum.clear(); sums = 0; sure = false; snaps.clear(); panel = {}; int gen = bx.gen + 1; bx = {}; bx.gen = gen;
}

// Streams put the playfield camera in a panel somewhere in the frame. Its sides are dead straight lines, which nothing on a playfield is,
// so average some frames and take the nearest full-length line on each side of the flippers.
void Heat::findPanel() {
	const int W = 960, H = 540; auto scan = [&](bool rows, int from, int to, int a0, int a1, double need) {      // walks from `from` to `to`, returns where the line is or -1
		int n = rows ? H : W, dir = to > from ? 1 : -1; a0 = std::max(0, a0); a1 = std::min(rows ? W : H, a1); from = std::clamp(from, 9, n - 10); to = std::clamp(to, 9, n - 10);
		auto at = [&](int p, int a) { return rows ? sum[(size_t)p * W + a] : sum[(size_t)a * W + p]; }; auto grad = [&](int p, int a) { return std::abs(at(p + 1, a) - at(p - 1, a)) / sums; };
		std::vector<double> v; for (int p = from; dir * (to - p) >= 0; p += dir) {
			int k = 0; for (int a = a0; a < a1; a++) { bool hit = false; for (int o = 0; o < 2 && !hit; o++) { float e = grad(p + o, a); if (e <= 6) continue; hit = true; for (int d = 3; d < 8 && hit; d++) hit = e > grad(p + o - d < 1 ? 1 : p + o - d, a) && e > grad(std::min(n - 2, p + o + d), a); } k += hit; }
			v.push_back((double)k / std::max(1, a1 - a0));
		}
		double top = v.empty() ? 0 : *std::max_element(v.begin(), v.end()); if (top < need) return -1;
		for (size_t i = 0; i < v.size(); i++) if (v[i] >= .75 * top) return from + dir * (int)i;
		return -1; };
	double y = std::max(l.p.y, r.p.y), cx = (l.p.x + r.p.x) / 2; int y0 = (int)((y - 11 * L) / 2), y1 = (int)((y + L) / 2);
	int a = scan(false, (int)((xa - 1.5 * L) / 2), (int)((cx - 6.2 * L) / 2), y0, y1, .45), b = scan(false, (int)((xb + 1.5 * L) / 2), (int)((cx + 6.2 * L) / 2), y0, y1, .45); sure = a >= 0 && b >= 0;
	double x0 = a >= 0 ? a * 2 + 4 : cx - 5 * L, x1 = b >= 0 ? b * 2 - 2 : cx + 5 * L; x0 = std::max(0., x0); x1 = std::min(1920., x1);
	int c = scan(true, (int)((y - 12 * L) / 2), (int)((y - 24 * L) / 2), (int)x0 / 2, (int)x1 / 2, .7), d = scan(true, (int)((y + 1.6 * L) / 2), (int)((y + 6 * L) / 2), (int)x0 / 2, (int)x1 / 2, .7);
	double p0 = c >= 0 ? c * 2 + 4 : std::max(6., y - 24 * L), p1 = d >= 0 ? d * 2 - 2 : std::min(1074., y + 6 * L);
	int nx = (int)x0 & ~1, ny = (int)p0 & ~1, nw = (int)(x1 - x0) & ~1, nh = (int)(p1 - p0) & ~1; if (panel.w && std::abs(nx - panel.x) + std::abs(nx + nw - panel.x - panel.w) + std::abs(ny - panel.y) + std::abs(ny + nh - panel.y - panel.h) < 12) return;
	panel.x = nx; panel.y = ny; panel.w = nw; panel.h = nh; snaps.clear();
	Box q; q.gen = bx.gen + 1; q.x = panel.x; q.y = panel.y; q.w = panel.w; q.h = (int)(splitY + 1.5 * L) - panel.y; double s = 58 / L;
	if (q.h > 2 * L) { q.outW = std::max(2, (int)std::lround(q.w * s / 32)) * 32; q.outH = std::max(2, (int)std::lround(q.h * s / 32)) * 32; } else q.w = 0;
	bx = q;
}

std::vector<Spot> Heat::path(double a, double b) const { std::lock_guard<std::mutex> g(mx); std::vector<Spot> o; for (auto &s : spots) if (s.t >= a && s.t <= b) o.push_back(s); return o; }
Box Heat::whole() const { std::lock_guard<std::mutex> g(mx); Box b; b.x = panel.x; b.y = panel.y; b.w = b.outW = panel.w; b.h = b.outH = panel.h; b.gen = bx.gen; return b; }
void Heat::screen(const uint8_t *px, int stride, double t) {
	std::lock_guard<std::mutex> g(mx); if (L <= 0) return;
	if (!sure && sums < 60) {
		if (sum.empty()) sum.assign(960 * 540, 0.f);
		for (int y = 0; y < 540; y++) { const uint8_t *a = px + (size_t)y * 2 * stride, *b = a + stride; float *o = &sum[(size_t)y * 960]; for (int x = 0; x < 960; x++, a += 8, b += 8) o[x] += (.114f * (a[0] + a[4] + b[0] + b[4]) + .587f * (a[1] + a[5] + b[1] + b[5]) + .299f * (a[2] + a[6] + b[2] + b[6])) / 4; }
		if (++sums == 8 || sums == 24 || sums == 60) findPanel();                  // try again with more frames if a side wasn't clear
	}
	if (!panel.w || (!snaps.empty() && t - snaps.back().t < .9)) return;
	Snap s; s.t = t; s.px.resize((size_t)panel.w * panel.h * 3);
	for (int y = 0; y < panel.h; y++) { const uint8_t *a = px + (size_t)(panel.y + y) * stride + (size_t)panel.x * 4; uint8_t *o = &s.px[(size_t)y * panel.w * 3]; for (int x = 0; x < panel.w; x++, a += 4, o += 3) { o[0] = a[0]; o[1] = a[1]; o[2] = a[2]; } }
	snaps.push_back(std::move(s)); while (snaps.size() > 16) snaps.pop_front();
}

// Same ball model as at the flippers, 15 times a second. It wants the frame plus gray from 2 and 4 frames earlier.
void Heat::feed(const uint8_t *px, int stride, double t, int gen) {
	Box b; double L; { std::lock_guard<std::mutex> g(mx); b = bx; L = this->L; } if (!b.w || gen != b.gen) return;
	std::lock_guard<std::mutex> g(fmx); double t0 = nowMs(); int W = b.outW, H = b.outH; size_t P = (size_t)W * H;
	if (netGen != gen) { if (!net || net->w != W || net->h != H) net = std::make_unique<Net>(dir + L"\\ball.onnx", 5, H, W, gpu); netGen = gen; grays.clear(); tracks.clear(); live.clear(); }
	Gray now{t, std::vector<float>(P)}; for (int y = 0; y < H; y++) { const uint8_t *r = px + (size_t)y * stride; float *o = &now.g[(size_t)y * W]; for (int x = 0; x < W; x++, r += 4) o[x] = (.299f * r[2] + .587f * r[1] + .114f * r[0]) / 255.f; }
	grays.push_back(std::move(now)); while (grays.size() > 2 && grays[1].t < t - .09) grays.pop_front();
	if (t - lastRun < 3.5 / 60 && t >= lastRun) return;
	const Gray *old[2] = {}; for (int i = 0; i < 2; i++) for (auto &q : grays) if (std::abs(q.t - (t - (i + 1) * 2 / 60.)) < .012) old[i] = &q;
	if (!old[0] || !old[1]) return;                                          // a frame got dropped
	auto &in = net->in; for (int y = 0; y < H; y++) { const uint8_t *r = px + (size_t)y * stride; size_t i = (size_t)y * W; for (int x = 0; x < W; x++, r += 4, i++) { in[i] = r[2] / 255.f; in[i + P] = r[1] / 255.f; in[i + 2 * P] = r[0] / 255.f; } }
	std::copy_n(old[0]->g.data(), P, &in[3 * P]); std::copy_n(old[1]->g.data(), P, &in[4 * P]); net->run(); lastRun = t;
	std::vector<Pt> d; double f = t * 60; const float *o = net->out.data();
	for (int i = 0; i < net->ow * net->oh; i++) if (o[i] > .3f) d.push_back({f, ((i % net->ow) * 4 + 2.) * b.w / W + b.x, ((i / net->ow) * 4 + 2.) * b.h / H + b.y, o[i], 0});
	linkHits(live, tracks, d, f, L, .8, 2); if (trails) trails->note(live, f, L, true);
	for (size_t i = 0; i < tracks.size();) if (f - tracks[i]->q.back().f > 12) {
		Track k = *tracks[i]; tracks.erase(tracks.begin() + i); add(k, 4);
	} else i++;
	{ std::lock_guard<std::mutex> g2(mx); watched += 4 / 60.; }
	ms = ms + (nowMs() - t0 - ms) * .05;
}

// Lamps, inserts and parked balls are found too, but they don't go anywhere. Only tracks that move count, and a ball
// that stops counts for half a second, otherwise one long hold on a flipper would drown out the rest.
void Heat::add(const Track &k, double step) {
	std::lock_guard<std::mutex> g(mx); auto &q = k.q; if (q.empty() || L <= 0) return; bool up = step > 1;
	double a = 1e9, b = -1e9, c = 1e9, d = -1e9; for (auto &z : q) { a = std::min(a, z.x); b = std::max(b, z.x); c = std::min(c, z.y); d = std::max(d, z.y); }
	if (q.size() < (up ? 3u : 5u) || std::hypot(b - a, d - c) <= .8 * L) { for (auto &z : q) idle[((int)z.y / 16) * 1000 + (int)z.x / 16] += step / 60; return; }
	for (auto &z : q) spots.push_back({z.f / 60, z.x, z.y, !up}); while (!spots.empty() && spots.front().t < q.back().f / 60 - 20) spots.pop_front();
	double still = 0; size_t i0 = 0, i1 = 0;
	for (size_t i = 0; i < q.size(); i++) {
		while (q[i].f - q[i0].f > 15) i0++; while (i1 + 1 < q.size() && q[i1 + 1].f - q[i].f <= 15) i1++;
		a = c = 1e9; b = d = -1e9; for (size_t j = i0; j <= i1; j++) { a = std::min(a, q[j].x); b = std::max(b, q[j].x); c = std::min(c, q[j].y); d = std::max(d, q[j].y); }
		bool mv = std::hypot(b - a, d - c) > .35 * L; double w = i ? std::min(q[i].f - q[i - 1].f, step * 2.6) : step; still = mv ? 0 : still + w; const Pt &p = q[i ? i - 1 : 0];
		if (still <= 30 && up == (q[i].y < splitY)) steps.push_back({(float)(q[i].f / 60), (float)p.x, (float)p.y, (float)q[i].x, (float)q[i].y, (float)(w / 60), mv});
	}
	if (steps.size() > 200000) steps.erase(steps.begin(), steps.begin() + 50000);
}

void Heat::ballEnd(double t, int player, int ball) { std::lock_guard<std::mutex> g(mx); ends.push_back({t, player, ball}); if (ends.size() > 50) ends.pop_front(); }
void Heat::drain(double t, const std::string &side, int player, int ball) {
	std::lock_guard<std::mutex> g(mx); double from = -1e9; bool known = false;
	for (auto &e : ends) { if (e.t < t - 3) from = std::max(from, e.t); else if (e.t < t + 12 && !known) { known = true; player = e.player; ball = e.ball; } }    // the bonus screen may have moved on to the next ball already
	if (!known) ends.push_back({t, player, ball});
	want.reset(new Want{t, from, side, player, ball});
}

std::string Heat::take(double now) {
	std::unique_ptr<Want> w; std::vector<Step> use; std::vector<const Snap *> pick; std::vector<uint8_t> img; int W, H; double total = 0; std::vector<float> heat; int gw, gh; double L;
	{
		std::lock_guard<std::mutex> g(mx); if (!want) return ""; w = std::move(want); L = this->L; if (!panel.w || snaps.empty() || now - w->t > 20) return "";
		for (auto &s : steps) if (s.t > w->from && s.t < w->t + 1) { bool lamp = false; if (!s.moves) for (int y = -1; y < 2; y++) for (int x = -1; x < 2; x++) { auto i = idle.find(((int)s.y / 16 + y) * 1000 + (int)s.x / 16 + x); lamp |= i != idle.end() && i->second > .02 * watched; } if (!lamp) use.push_back(s); }
		steps.erase(std::remove_if(steps.begin(), steps.end(), [&](const Step &s) { return s.t < w->t + 1; }), steps.end());
		if (watched > 240) { watched /= 2; for (auto &i : idle) i.second /= 2; }
		W = panel.w; H = panel.h; for (auto i = snaps.rbegin(); i != snaps.rend() && pick.size() < 9; ++i) if (i->t < w->t + .5) pick.push_back(&*i); if (pick.empty()) pick.push_back(&snaps.front());
		// The middle value of each pixel over some seconds: no ball, no hands, no flashing lamps
		size_t n = pick.size(), N = (size_t)W * H * 3; img.resize(N); uint8_t v[9]; for (size_t i = 0; i < N; i++) { for (size_t j = 0; j < n; j++) { uint8_t z = pick[j]->px[i]; size_t k = j; for (; k && v[k - 1] > z; k--) v[k] = v[k - 1]; v[k] = z; } img[i] = v[n / 2]; }
		gw = (W + CELL - 1) / CELL; gh = (H + CELL - 1) / CELL; heat.assign((size_t)gw * gh, 0.f);
		for (auto &s : use) { int n2 = std::max(1, (int)(std::hypot(s.x - s.x0, s.y - s.y0) / CELL)); for (int i = 1; i <= n2; i++) { int x = (int)std::floor((s.x0 + (s.x - s.x0) * i / n2 - panel.x) / CELL), y = (int)std::floor((s.y0 + (s.y - s.y0) * i / n2 - panel.y) / CELL); if (x >= 0 && y >= 0 && x < gw && y < gh) heat[(size_t)y * gw + x] += s.w / n2, total += s.w / n2; } }
	}
	if (total < 1.5) return "";                                              // nothing worth showing, e.g. the filter was only just added
	double sg = .28 * L / CELL; int R = (int)std::ceil(3 * sg); std::vector<float> k; for (int i = -R; i <= R; i++) k.push_back((float)std::exp(-i * i / (2 * sg * sg)));
	for (int pass = 0; pass < 2; pass++) { std::vector<float> o(heat.size()); for (int y = 0; y < gh; y++) for (int x = 0; x < gw; x++) { float s = 0; for (int i = -R; i <= R; i++) { int a = pass ? x : x + i, b = pass ? y + i : y; if (a >= 0 && b >= 0 && a < gw && b < gh) s += k[i + R] * heat[(size_t)b * gw + a]; } o[(size_t)y * gw + x] = s; } heat.swap(o); }
	auto s = heat; size_t n = s.size() * 995 / 1000; std::nth_element(s.begin(), s.begin() + n, s.end()); double top = std::max(1e-6f, s[n]);
	std::vector<uint8_t> q; for (float z : heat) q.push_back((uint8_t)std::lround(255 * std::pow(std::min(1., z / top), .6)));      // lift the quiet areas, or only the flippers show
	std::ostringstream o; o << "{\"player\":" << w->player << ",\"ball\":" << w->ball << ",\"drain\":\"" << w->side << "\",\"width\":" << W << ",\"height\":" << H << ",\"columns\":" << gw << ",\"rows\":" << gh << ",\"heat\":\"" << base64(q.data(), q.size()) << "\",\"image\":\"data:image/jpeg;base64," << jpeg(img, W, H) << "\"}";
	return o.str();
}
}

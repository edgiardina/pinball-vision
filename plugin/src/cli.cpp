// Test tool: runs the engine on a video file through ffmpeg and prints what it finds.
// pinball_cli DATA_DIR VIDEO [SECONDS, 0 for all] [gpu|cpu] [START_SECOND] [HEATMAP_FILE, one JSON line per drain] [TRAIL_FILE, one line per frame] [NUDGE_FILE, how far the game moved in each frame, in inches]
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>
#include "engine.h"
// Area-average resize, same idea as ffmpeg's "area" scaler
static void shrink(const uint8_t *s, int sw, int sh, double x0, double y0, double w, double h, uint8_t *d, int dw, int dh) {
	struct K { int a; std::vector<float> w; }; auto mk = [](double o, double len, int n, int lim) { std::vector<K> k(n); double r = len / n; for (int i = 0; i < n; i++) {
		double a = o + i * r, b = a + r; if (r < 1) { double c = (a + b) / 2 - .5; int p = std::clamp((int)std::floor(c), 0, lim - 2); float f = (float)std::clamp(c - p, 0., 1.); k[i] = {p, {1 - f, f}}; continue; }
		int p = std::max(0, (int)std::floor(a)), q = std::min(lim, (int)std::ceil(b - 1e-9)); k[i].a = p; float t = 0; for (int j = p; j < q; j++) { float z = (float)(std::min(b, j + 1.) - std::max(a, (double)j)); k[i].w.push_back(z); t += z; } for (auto &z : k[i].w) z /= t; } return k; };
	auto X = mk(x0, w, dw, sw), Y = mk(y0, h, dh, sh);
	std::vector<float> R((size_t)dw * 3), S((size_t)dw * 3); int hint = -1; std::vector<float> keep((size_t)dw * 3);
	auto row = [&](int sy, std::vector<float> &o) { const uint8_t *q = s + (size_t)sy * sw * 4; for (int x = 0; x < dw; x++) { float a = 0, b = 0, c = 0; const uint8_t *r = q + (size_t)X[x].a * 4; for (float z : X[x].w) { a += r[0] * z; b += r[1] * z; c += r[2] * z; r += 4; } o[x * 3] = a; o[x * 3 + 1] = b; o[x * 3 + 2] = c; } };
	for (int y = 0; y < dh; y++) {
		std::fill(S.begin(), S.end(), 0.f); size_t m = Y[y].w.size();
		for (size_t j = 0; j < m; j++) { int sy = Y[y].a + (int)j; if (sy != hint) { row(sy, keep); hint = sy; } float z = Y[y].w[j]; const float *k = keep.data(); float *t = S.data(); for (int x = 0; x < dw * 3; x++) t[x] += k[x] * z; }
		uint8_t *o = d + (size_t)y * dw * 4; for (int x = 0; x < dw; x++) { for (int c = 0; c < 3; c++) o[x * 4 + c] = (uint8_t)(S[(size_t)x * 3 + c] + .5f); o[x * 4 + 3] = 255; }
	}
}
int wmain(int c, wchar_t **v) {
	if (c < 3) return 1;
	wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); std::wstring d = me; d = d.substr(0, d.find_last_of(L'\\')); std::string err;
	if (!pv::Engine::loadRuntime(d, err)) { printf("%s\n", err.c_str()); return 2; }
	pv::Engine e(v[1], c < 5 || std::wstring(v[4]) != L"cpu"); e.onEvent = [](const pv::Event &x) { printf("%s %.2f %s\n", x.type.c_str(), x.t, x.side.c_str()); };
	FILE *hf = c > 6 ? _wfopen(v[6], L"wb") : nullptr; std::vector<uint8_t> z; e.heatOn = !!hf; if (hf) e.onHeat = [&](const std::string &j) { fprintf(hf, "%s\n", j.c_str()); printf("heatmap %.200s\n", j.c_str()); };
	if (FILE *nf = c > 8 ? _wfopen(v[8], L"wb") : nullptr) e.nudge.trace = [nf](double t, double x, double y, double a) { fprintf(nf, "%.3f %.4f %.4f %.2f\n", t, x, y, a); };
	FILE *tf = c > 7 ? _wfopen(v[7], L"wb") : nullptr;
	std::wstring cmd = L"ffmpeg -v quiet -threads 3 -ss " + std::wstring(c > 5 ? v[5] : L"0") + L" -i \"" + std::wstring(v[2]) + L"\" -vf \"fps=60,scale=1920:1080:force_original_aspect_ratio=decrease,pad=1920:1080:0:0\" -f rawvideo -pix_fmt bgra -";
	FILE *p = _wpopen(cmd.c_str(), L"rb"); std::vector<uint8_t> f(1920 * 1080 * 4), a(960 * 540 * 4), b; int n = 0, lim = c > 3 ? _wtoi(v[3]) * 60 : 0; auto t0 = std::chrono::steady_clock::now();
	while ((!lim || n < lim) && fread(f.data(), 1, f.size(), p) == f.size()) {
		double t = n / 60.; auto x = e.box();
		if (x.w) { b.resize((size_t)x.outW * x.outH * 4); shrink(f.data(), 1920, 1080, x.x, x.y, x.w, x.h, b.data(), x.outW, x.outH); e.feedCrop(b.data(), x.outW * 4, t, x.gen); }
		auto h = e.fieldBox(); if (hf && h.w && n % 2 == 0) { z.resize((size_t)h.outW * h.outH * 4); shrink(f.data(), 1920, 1080, h.x, h.y, h.w, h.h, z.data(), h.outW, h.outH); e.feedField(z.data(), h.outW * 4, t, h.gen); }
		if (n % 15 == 0) { shrink(f.data(), 1920, 1080, 0, 0, 1920, 1080, a.data(), 960, 540); e.feedWide(a.data(), 960 * 4, t); }
		if (n % 30 == 0) { e.feedScreen(f.data(), 1920 * 4, t); static long long was = -1; auto s = e.stats(); if (s.score != was) printf("score %.1f player %d %lld\n", t, s.player, was = s.score); }
		if (tf) { fprintf(tf, "%d %.1f", n, e.flipperLength()); for (auto &l : e.trail()) { fprintf(tf, " |"); for (auto &q : l) fprintf(tf, " %.3f,%.0f,%.0f", q.t, q.x, q.y); } fprintf(tf, "\n"); }
		n++;
	}
	_pclose(p); e.finish(); if (hf) fclose(hf);
	for (auto &q : e.arms()) printf("arm %.0f %.0f L%.0f %s\n", q.p.x, q.p.y, q.L, q.moves ? "moves" : "still");
	FILETIME q0, q1, k, u; GetProcessTimes(GetCurrentProcess(), &q0, &q1, &k, &u); double cpu = (((uint64_t)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((uint64_t)u.dwHighDateTime << 32 | u.dwLowDateTime)) / 1e7;
	printf("stats %s\nframes %d %s ball %.1fms flippers %.1fms text %.0fms field %.1fms nudge %.2fms took %.0fs cpu %.0fs\n", e.stats().json(2).c_str(), n, e.device.c_str(), e.msCrop, e.msWide, e.msText, e.msField(), e.msNudge, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), cpu);
}

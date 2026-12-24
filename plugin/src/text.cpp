#define NOMINMAX
#include "text.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace pv {
static std::map<std::string, int> D(const char *a, int x, const char *b, int y, const char *c, int z) { return {{a, x}, {b, y}, {c, z}}; }
TextReader::TextReader(const std::wstring &d, bool gpu) : find(d + L"\\text_find.onnx", 3, 1088, 1920, gpu, D("p2o.DynamicDimension.0", 1, "p2o.DynamicDimension.1", 1088, "p2o.DynamicDimension.2", 1920)) {
	int w[2] = {320, 768}; for (int i = 0; i < 2; i++) rd[i] = std::make_unique<Net>(d + L"\\text_read.onnx", 3, 48, w[i], gpu, D("p2o.DynamicDimension.0", 1, "?", 48, "p2o.DynamicDimension.1", w[i]));
	std::string m = rd[0]->meta("character"), cur; chars.push_back(""); for (char ch : m) { if (ch == '\n') { chars.push_back(cur); cur.clear(); } else if (ch != '\r') cur += ch; } if (!cur.empty()) chars.push_back(cur); chars.push_back(" ");
}
struct P2 { double x, y; };
static double cross(P2 o, P2 a, P2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }
static void bilinear(const uint8_t *s, int stride, double x, double y, float *o) {
	x = std::clamp(x, 0., 1918.99); y = std::clamp(y, 0., 1078.99); int a = (int)x, b = (int)y; float fx = (float)(x - a), fy = (float)(y - b); const uint8_t *p = s + (size_t)b * stride + a * 4, *q = p + stride;
	for (int c = 0; c < 3; c++) o[c] = (p[c] * (1 - fx) + p[c + 4] * fx) * (1 - fy) + (q[c] * (1 - fx) + q[c + 4] * fx) * fy;
}
std::vector<Text> TextReader::read(const uint8_t *px, int stride) {
	auto t0 = std::chrono::steady_clock::now(); const int W = 1920, H = 1088; size_t N = (size_t)W * H; float *in = find.in.data(); std::fill(find.in.begin(), find.in.end(), -1.f);
	for (int y = 0; y < 1080; y++) { const uint8_t *r = px + (size_t)y * stride; size_t i = (size_t)y * W; for (int x = 0; x < W; x++, i++, r += 4) for (int c = 0; c < 3; c++) in[i + c * N] = r[c] / 127.5f - 1; }
	find.run(); const float *o = find.out.data();
	// Blobs of likely text, each turned into the tightest rotated box
	std::vector<uint8_t> m(N); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (o[(size_t)y * W + x] > .3f) for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) if (y + a < H && x + b < W) m[(size_t)(y + a) * W + x + b] = 1;
	std::vector<Quad> Q; std::vector<int> st;
	for (size_t i = 0; i < N; i++) if (m[i] == 1) {
		st.assign(1, (int)i); m[i] = 2; std::map<int, std::pair<int, int>> rows; double sum = 0; int n = 0;
		while (!st.empty()) { int k = st.back(); st.pop_back(); int x = k % W, y = k / W; auto it = rows.find(y); if (it == rows.end()) rows[y] = {x, x}; else { it->second.first = std::min(it->second.first, x); it->second.second = std::max(it->second.second, x); } sum += o[k]; n++;
			for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { int a = x + dx, b = y + dy; if (a < 0 || b < 0 || a >= W || b >= H) continue; size_t j = (size_t)b * W + a; if (m[j] == 1) { m[j] = 2; st.push_back((int)j); } } }
		if (n < 30 || sum / n < .45) continue;
		std::vector<P2> p, h; for (auto &r : rows) { p.push_back({(double)r.second.first, (double)r.first}); p.push_back({(double)r.second.second, (double)r.first}); }
		std::sort(p.begin(), p.end(), [](P2 a, P2 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); }); h.resize(2 * p.size() + 2); size_t k = 0;
		for (auto &q : p) { while (k >= 2 && cross(h[k - 2], h[k - 1], q) <= 0) k--; h[k++] = q; } for (size_t q = p.size() - 1, t = k + 1; q-- > 0;) { while (k >= t && cross(h[k - 2], h[k - 1], p[q]) <= 0) k--; h[k++] = p[q]; } h.resize(k > 1 ? k - 1 : k);
		double best = 1e18; Quad b{}; for (size_t a = 0; a < h.size(); a++) { P2 e = h[(a + 1) % h.size()]; double ux = e.x - h[a].x, uy = e.y - h[a].y, l = std::hypot(ux, uy); if (l < 1e-6) continue; ux /= l; uy /= l; double a0 = 1e9, a1 = -1e9, b0 = 1e9, b1 = -1e9; for (auto &q : h) { double u = q.x * ux + q.y * uy, v = -q.x * uy + q.y * ux; a0 = std::min(a0, u); a1 = std::max(a1, u); b0 = std::min(b0, v); b1 = std::max(b1, v); }
			double area = (a1 - a0) * (b1 - b0); if (area < best) { best = area; double u = (a0 + a1) / 2, v = (b0 + b1) / 2; b = {u * ux - v * uy, u * uy + v * ux, ux, uy, (a1 - a0) / 2, (b1 - b0) / 2}; } }
		if (std::abs(b.ux) < .7071) { std::swap(b.hw, b.hh); double t = b.ux; b.ux = -b.uy; b.uy = t; } if (b.ux < 0) { b.ux = -b.ux; b.uy = -b.uy; }
		if (std::min(b.hw, b.hh) < 1.5 || b.hh > b.hw * 1.5) continue;                                        // sideways text isn't a score
		double g = 4 * b.hw * b.hh * 1.6 / (4 * (b.hw + b.hh)); b.hw += g; b.hh += g; Q.push_back(b);       // the model outlines the core of the text, grow it back
	}
	std::vector<Text> R; std::vector<Old> now;
	for (auto &q : Q) {
		Text t; t.h = 2 * q.hh; t.y = q.cy; t.x0 = q.cx - q.hw * q.ux; t.x1 = q.cx + q.hw * q.ux; t.r = t.x1; t.ry = q.cy + q.hw * q.uy; t.conf = 0;
		// A small copy tells us if the text changed since the last look. Most of the screen hasn't.
		int tw = std::clamp((int)(q.hw / q.hh * 10), 10, 160); std::vector<uint8_t> th((size_t)tw * 10); float v[3];
		for (int y = 0; y < 10; y++) for (int x = 0; x < tw; x++) { double a = (2 * (x + .5) / tw - 1) * q.hw, b = (2 * (y + .5) / 10 - 1) * q.hh; bilinear(px, stride, q.cx + a * q.ux - b * q.uy, q.cy + a * q.uy + b * q.ux, v); th[(size_t)y * tw + x] = (uint8_t)((v[0] + v[1] + v[2]) / 3); }
		bool hit = false; for (auto &p : old) if (p.thumb.size() == th.size() && std::abs(p.q.cx - q.cx) < 2 && std::abs(p.q.cy - q.cy) < 2) { int mx = 0; double d = 0; for (size_t i = 0; i < th.size(); i++) { int e = std::abs(p.thumb[i] - th[i]); mx = std::max(mx, e); d += e; } if (mx < 24 && d / th.size() < 5) { t.s = p.t.s; t.conf = p.t.conf; th = p.thumb; hit = true; break; } }
		if (hit) skipped++; else {
			reads++; double ratio = q.hw / q.hh; Net &n = *rd[ratio * 48 > 320]; int w = std::min(n.w, (int)std::ceil(ratio * 48)); size_t A = (size_t)n.w * 48; std::fill(n.in.begin(), n.in.end(), 0.f); int sub = std::max(1, (int)std::lround(q.hh * 2 / 48));
			for (int y = 0; y < 48; y++) for (int x = 0; x < w; x++) { float s[3] = {0, 0, 0}; for (int j = 0; j < sub; j++) for (int i = 0; i < sub; i++) { double a = (2 * (x + (i + .5) / sub) / w - 1) * q.hw, b = (2 * (y + (j + .5) / sub) / 48 - 1) * q.hh; bilinear(px, stride, q.cx + a * q.ux - b * q.uy, q.cy + a * q.uy + b * q.ux, v); for (int c = 0; c < 3; c++) s[c] += v[c]; } for (int c = 0; c < 3; c++) n.in[c * A + (size_t)y * n.w + x] = s[c] / (sub * sub) / 127.5f - 1; }
			n.run(); int T = (int)n.outShape[1], K = (int)n.outShape[2], prev = 0, cnt = 0; double cf = 0;
			for (int i = 0; i < T; i++) { const float *r = &n.out[(size_t)i * K]; int k = (int)(std::max_element(r, r + K) - r); if (k && k != prev && k < (int)chars.size()) { t.s += chars[k]; cf += r[k]; cnt++; } prev = k; }
			t.conf = cnt ? (float)(cf / cnt) : 0;
		}
		now.push_back({q, th, t}); if (t.conf >= .5f && !t.s.empty()) R.push_back(t);
	}
	old.swap(now); ms += (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() - ms) * .1; return R;
}

// ---- Score logic ----
// True if a is b with a digit or two lost, the usual misread on a flickering display
static bool lost(long long a, long long b) { auto s = std::to_string(a), l = std::to_string(b); if (s.size() >= l.size()) return false; size_t i = 0; for (char c : l) if (i < s.size() && s[i] == c) i++; return i == s.size(); }
long long Place::read(long long v, double t, bool ended) {
	seen++; lastSeen = t; if (v == cand || (cur > 0 && cand > cur && v > cand && v < cand * 1.5 && v % 10 == 0)) n++; else n = 1; cand = v;          // a score that climbs on every reading never shows the same number twice
	if (cur < 0) { if (n >= 2) cur = before = v; return -1; }
	if (v == cur) { for (size_t i = 1; i < low.size(); i++) if (low[i] == low[i - 1]) { dips++; break; } low.clear(); return -1; }        // went down and came back: not a score
	if (v > cur) {
		double j = (double)v / std::max(cur, 1LL); int need = j < 1.5 || cur < 1000 || v - cur < 10000 ? 2 : j < 5 ? 3 : 5;               // big jumps are often a misread extra digit
		if (n < need) return -1; if (t - last > 20) before = cur; long long g = v - cur; cur = v; up++; last = t; low.clear(); return g;
	}
	if (lost(v, cur)) return -1;                                                  // a still display repeats the same misread for as long as you like
	low.erase(std::remove_if(low.begin(), low.end(), [&](long long q) { return q > v; }), low.end()); low.push_back(v);                  // lower and climbing by itself: new game, or another player on a shared display
	if (low.size() >= (ended ? 8 : 40)) {                                // without a ball ending first it's nearly always a misread digit
		 was = cur; cur = before = v; down++; low.clear(); last = t; return 0; }
	return -1;
}
static std::string upper(const std::string &s) { std::string u; for (char c : s) if (c != ' ') u += (char)toupper((unsigned char)c); return u; }
// The displays that belong together, one for each player, in reading order
std::vector<int> Board::group(double t, bool loose) const {
	std::vector<int> v; const Place &a = P[active];
	for (auto &p : P) if (&p == &a || (p.cur >= 0 && (p.cur % 10 == 0 || (loose && p.isScore())) && p.steady(t, loose ? .3 : .7) && std::abs(p.h - a.h) < .35 * a.h && std::hypot(p.r - a.r, p.y - a.y) < 18 * a.h && (p.cur >= 1000 || p.cur == 0 || (loose && p.up > 0)))) v.push_back(int(&p - P.data()));
	return v;
}
// Same, but only if they form a clean grid or an even row, in player order. Another machine in the picture or numbers in the artwork don't line up like that
std::vector<int> Board::layout(double t) const {
	auto v = group(t, true); double h = P[active].h; std::vector<int> best; double err = 1e9; auto has2 = [&](const std::vector<int> &l) { return std::find(l.begin(), l.end(), active) != l.end(); }; auto has = [&](std::initializer_list<int> l) { return std::find(l.begin(), l.end(), active) != l.end(); };
	for (int a : v) for (int b : v) for (int c : v) for (int d : v) {                        // a b above c d
		if (a == b || a == c || a == d || b == c || b == d || c == d || !has({a, b, c, d})) continue; double w = P[b].r - P[a].r, w2 = P[d].r - P[c].r, y1 = P[c].y - P[a].y, y2 = P[d].y - P[b].y; if (std::min(w, w2) < 4 * h || std::min(y1, y2) < 2 * h) continue;
		double e = (std::abs(P[a].r - P[c].r) + std::abs(P[b].r - P[d].r) + std::abs(w - w2)) / w + std::abs(y1 - y2) / std::max(y1, y2); if (std::abs(P[a].y - P[b].y) > .5 * std::min(y1, y2) || e > .8 || e >= err) continue; err = e; best = {a, b, c, d};
	}
	if (!best.empty()) return four = best;
	if (has2(four)) return four;                                             // one of them can't be read right now
	if (v.size() != 4) return {};                                            // two or three numbers in a row can be anything
	 std::sort(v.begin(), v.end(), [&](int a, int b) { return P[a].r < P[b].r; }); double lo = 1e9, hi = 0;
	for (size_t i = 1; i < v.size(); i++) { double g = P[v[i]].r - P[v[i - 1]].r; lo = std::min(lo, g); hi = std::max(hi, g); if (std::abs(P[v[i]].y - P[v[i - 1]].y) > .3 * g) return {}; }
	if (lo < 4 * h || hi > 1.5 * lo) return {}; return four = v;
}
bool Board::layout0(double t) const { return active < 0 || layout(t).empty(); }      // no separate displays to go by
// The ball is over and the bonus has stopped counting, so the next player is up. If that's wrong (an extra ball), the next score puts it right
void Board::guessNext(double t) {
	if (!drained || guess >= 0 || active < 0 || !player || t - endT < 1 || t - P[active].last < 3) return;
	auto v = layout(t); if (v.empty() || (int)v.size() < count) return; drained = false;
	int k = int(std::find(v.begin(), v.end(), active) - v.begin()), to = (k + 1) % (top ? std::min<int>(top, (int)v.size()) : (int)v.size()); if (v[to] == active) return;
	guess = v[to]; guessT = t; score = P[guess].cur; player = guessed = to + 1; if (onEvent) onEvent("next", t);
}
void Board::number(double t) {
	// Player number from where the score is: same-looking numbers nearby, read left to right, top to bottom
	std::vector<const Place *> v; const Place &a = P[active]; for (int i : group(t, false)) v.push_back(&P[i]);
	std::sort(v.begin(), v.end(), [](auto a, auto b) { return a->y < b->y; }); int best = 1, row = 0, rows = 1, left = 0; double r0 = 1e9, r1 = -1e9;
	for (auto p : v) { r0 = std::min(r0, p->r); r1 = std::max(r1, p->r); }
	double gap = 0, cut = 0; for (size_t i = 1; i < v.size(); i++) if (v[i]->y - v[i - 1]->y > gap) { gap = v[i]->y - v[i - 1]->y; cut = v[i]->y - gap / 2; }
	if (gap > 4 * a.h && gap > .3 * (r1 - r0)) { rows = 2; row = a.y > cut; }                                   // a tilted camera also spreads one row vertically
	if (getenv("PV_DEBUG")) { printf("\n   %.1f group:", t); for (auto p : v) printf(" (%.0f,%.0f h%.0f)=%lld%s", p->r, p->y, p->h, p->cur, p == &a ? "*" : ""); }
	for (auto p : v) left += p->r < a.r - a.h;
	best = rows > 1 ? row * 2 + (r1 - r0 > 4 * a.h && a.r > (r0 + r1) / 2) + 1 : left + 1;      // two by two needs only one number per row and column to be readable
	auto g = layout(t); if (!g.empty()) { count = std::max(count, (int)g.size()); best = int(std::find(g.begin(), g.end(), active) - g.begin()) + 1; }
	if (g.empty() && toldP) { player = toldP; return; }                                  // the game tells us itself
	best = std::min(best, 4); numN = best == numCand ? numN + 1 : 1; numCand = best; if (numN < 3 && player) return; if (best != player) { player = best; if (guessed > 2 && best == 1) top = guessed - 1; guessed = 0;      // back to player 1 early: the other displays aren't in use
		 if (onEvent) onEvent("player", t); }
}
// The game itself shows who's up. Only for displays that all players share, separate displays are more reliable
void Board::told(int v, double t, double within) {
	saidN = v == said && t - saidT < within ? saidN + 1 : 1; said = v; saidT = t; if (saidN < 2 || !layout0(t)) return;
	most = std::max(most, v); count = std::max({count, most, 2}); toldP = v; if (v == player) return;
	endedSince = true; endT = std::max(endT, t - 9); if (player) score = bigWas = -1; player = v; turned = true;                 // the score we have is the last player's
	 if (onEvent) onEvent("next", t); turned = false;
}
// Dot matrix games show the scores in the corners, with a bigger one for the player who's up. It blinks, so with a corner missing
// the size has to differ more
int Board::biggest(const std::vector<Text> &X, double px0, double px1, long long &value) const {
	std::vector<const Text *> v; for (auto &x : X) { double c = (x.x0 + x.x1) / 2; int d = 0; bool ok = x.conf > .55f && !(c > px0 && c < px1); for (char q : x.s) { if (isdigit((unsigned char)q) || q == 'O') d++; else if (!strchr(",. :'", q)) ok = false; } if (ok && (d >= 4 || x.s == "00")) v.push_back(&x); }
	std::vector<double> sl; for (auto q : v) if (q->x1 - q->x0 > 1.8 * q->h) sl.push_back((q->ry - q->y) * 2 / (q->x1 - q->x0)); std::sort(sl.begin(), sl.end()); double tilt = sl.empty() ? 0 : sl[sl.size() / 2];
	auto Y = [&](const Text *q) { return q->y - tilt * (q->x0 + q->x1) / 2; };            // the camera is rarely level
	for (auto b : v) {
		std::vector<const Text *> r{b}; double hi = 0, lo = 1e9, x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
		for (auto q : v) if (q != b && std::abs(Y(q) - Y(b)) < 4 * b->h && std::max({0., q->x0 - b->x1, b->x0 - q->x1}) < 12 * b->h) { r.push_back(q); hi = std::max(hi, q->h); lo = std::min(lo, q->h); }
		if (r.size() < 3 || r.size() > 4 || hi > 1.4 * lo || b->h < (r.size() == 4 ? 1.12 : 1.2) * hi || b->h > 1.9 * hi) continue;
		for (auto q : r) { x0 = std::min(x0, q->x0); x1 = std::max(x1, q->x1); y0 = std::min(y0, Y(q)); y1 = std::max(y1, Y(q)); } if (x1 - x0 < 5 * b->h || y1 - y0 < .9 * b->h) continue;
		auto corner = [&](const Text *q) { return (Y(q) > (y0 + y1) / 2 ? 2 : 0) + ((q->x0 + q->x1) / 2 > (x0 + x1) / 2 ? 1 : 0); }; int used = 0; for (auto q : r) used |= 1 << corner(q);
		int n = 0; for (int k = 0; k < 4; k++) n += used >> k & 1; int c = corner(b) + 1; if (n == (int)r.size() && (n == 4 || !toldP || ((used >> (toldP - 1) & 1) && (c == toldP % 4 + 1 || c == 1 || c == toldP)))) { std::string d; for (char q : b->s) if (isdigit((unsigned char)q)) d += q; value = b->conf > .8f && d.size() > 3 && d.size() < 12 && b->s.find('O') == std::string::npos ? std::stoll(d) : -1; return c; }
	}
	return 0;
}
void Board::feed(const std::vector<Text> &X, double t, double px0, double px1, double py0, bool ended) {
	if (ended) endedSince = drained = true, endT = t;
	long long big = -1;
	if (int v = biggest(X, px0, px1, big)) {
		told(v, t, 20); if (v == toldP && v == player && big > 0 && layout0(t)) { if (big >= bigWas && big < bigWas * 1.5 && big > score) score = big; bigWas = big; }        // seen twice, so not a misread
	}
	long long before = score; int who = player;
	for (auto &x : X) {
		double cx = (x.x0 + x.x1) / 2; if (cx > px0 && cx < px1 && x.y > py0) continue;                                              // printed on the playfield
		std::string u = upper(x.s);
		size_t b = u.find("BALL"), w = u.find("PLAYER");      // "PLAYER 3 UP", on displays that all players share. Cards say "Player #3"
		if (w != std::string::npos && x.conf > .8f && u.size() > w + 6 && u[w + 6] >= '1' && u[w + 6] <= '4' && u.compare(w + 7, std::string::npos, "UP") == 0 && w == 0) {
			told(u[w + 6] - '0', t, 3);
		}
		if (b != std::string::npos && x.conf > .7f) {
			size_t k = b + 4; while (k < u.size() && (u[k] == '#' || u[k] == ':' || u[k] == '.')) k++;
			if ((b == 0 || !isalpha((unsigned char)u[b - 1])) && k < u.size() && u[k] >= '1' && u[k] <= '5' && k + 1 == u.size()) { int v = u[k] - '0'; bn = v == bc ? bn + 1 : 1; bc = v; if (bn >= 2 && v != ball) { ball = v; if (onEvent) onEvent("ball", t); } }
			if ((u.find("BALLSAVED") != std::string::npos || u.find("SAVEUSED") != std::string::npos) && t - savedT > 6) { savedT = t; if (onEvent) onEvent("saved", t); }
		}
		if (x.conf > .7f && u.find("SAVE") != std::string::npos) { if (t - saveT > 10 && onEvent) onEvent("savetext", t); saveT = t; }     // words that are always up don't count
		if ((u == "BONUS" || u == "TOTALBONUS" || u == "ENDOFBALLBONUS" || u == "BONUSTOTAL" || u == "BALLBONUS") && x.h > 22) { bonusN = t - bonusSeen < 1.6 ? bonusN + 1 : 1; bonusSeen = t; if (bonusN == 2 && t - bonusT > 12) { bonusT = t; endedSince = drained = true; endT = t; if (onEvent) onEvent("bonus", t); } }
		if (x.conf < .6f) continue; std::string d; bool ok = true; for (char c : x.s) { if (isdigit((unsigned char)c)) d += c; else if (!strchr(",. :'", c)) ok = false; }
		size_t dot = x.s.rfind('.'); if (!ok || d.size() < 2 || d.size() > 11 || (dot != std::string::npos && x.s.size() - dot - 1 < 3 && x.s.size() - dot - 1 > 0)) continue;
		int i = -1; for (size_t j = 0; j < P.size() && i < 0; j++) if (std::abs(P[j].y - x.ry) < .7 * P[j].h && std::abs(P[j].r - x.r) < 1.3 * P[j].h) i = (int)j;
		if (i < 0) { if (P.size() > 300) P.erase(std::remove_if(P.begin(), P.end(), [&](Place &p) { return !p.isScore() && t - p.lastSeen > 60; }), P.end()), active = guess = -1, four.clear(); P.push_back({x.r, x.ry, std::max(8., x.h)}); P.back().first = t; i = (int)P.size() - 1; }
		int same = 0; if (d.size() > 3) for (auto &o : X) same += o.conf > .6f && std::abs(o.h - x.h) < .35 * x.h && std::hypot(o.r - x.r, o.ry - x.ry) > 3 * x.h && [&] { std::string e; for (char c : o.s) if (isdigit((unsigned char)c)) e += c; return e == d; }();
		if (same && std::to_string(P[i].cur) != d) continue;                                                     // the high score, shown on every display between games
		Place &p = P[i]; p.r += .1 * (x.r - p.r); p.y += .1 * (x.ry - p.y); long long g = p.read(std::stoll(d), t, t - endT > 10 && t - endT < 60);                  // the next ball can't score any sooner, and bonus counts use the same spot on some games
		if (g > 0 && i == guess) { active = i; guess = -1; guessed = 0; endedSince = drained = false; score = p.cur; if (onPoints) onPoints(p.cur - p.before, t); continue; }        // guessed right
		bool ours = false; if (g > 0 && active >= 0 && i != active && p.cur >= 100 && p.up > 1 && p.up > p.down && t - P[active].last > 4) for (int q : layout(t)) ours |= q == i;        // one of this game's displays, even if we missed the drain
		if (g < 0 || (!p.isScore() && !ours)) continue;
		if (guess >= 0) { if (i == active && t - guessT < 8) drained = true; guess = -1; turned = true; player = 0; }                                           // guessed wrong, or the bonus wasn't done yet
		if (i != active) {
			// Only one player scores at a time, so another number can only take over once the ball has ended
			bool take = ours ? true : !p.steady(t) || (p.cur % 10 && p.up < 8) ? false : active < 0 || P[active].dips * 4 > P[active].up || (g > 0 && p.up > 2 * P[active].up) || (g > 0 && P[active].up < 8 && p.cur > 4 * P[active].cur) || (g > 0 && endedSince && t - P[active].last > 3 && p.cur > P[active].cur / 200);
			if (!take) continue; bool turn = active >= 0 && (endedSince || ours); active = i; endedSince = drained = false; score = p.cur; player = 0; turned |= turn; number(t); turned = false; if (onPoints) onPoints(turn ? p.cur - p.before : g, t); continue;
		}
		score = p.cur; number(t); turned = false; if (g == 0) { if (onEvent) { if (p.cur < p.was / 8) top = 0; onEvent(p.cur < p.was / 8 ? "newgame" : "lower", t); } }      // a new game starts near zero, anything else is a misread or another player on a shared display
		 else if (onPoints) onPoints(g, t);
	}
	// On a shared display a jackpot or someone else's score can look like the score. A real one doesn't drop or triple
	if (toldP && player == who && before > 0 && layout0(t) && (score < before || score > before * 3)) score = before;
	guessNext(t);
}
}

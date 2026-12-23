#define NOMINMAX
#include "cards.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
namespace pv {
static std::string tight(const std::string &s) { std::string u; for (char c : s) if (c != ' ') u += (char)toupper((unsigned char)c); return u; }
static bool cap(char c) { return c >= 'A' && c <= 'Z'; }
static bool low(char c) { return c >= 'a' && c <= 'z'; }
// The reader often loses the space in "Ed Giardina", but "McKinnie" is one word
static std::string spaced(const std::string &s) {
	std::string o; size_t from = 0;
	for (size_t i = 0; i < s.size(); i++) { if (s[i] == ' ') from = i + 1; if (i && cap(s[i]) && low(s[i - 1])) { std::string w = s.substr(from, i - from); if (w != "Mc" && w != "Mac" && w != "De" && w != "Di" && w != "La" && w != "Le" && w != "Van") { o += ' '; from = i; } } o += s[i]; }
	return o;
}
static double mid(const Text &t) { return (t.x0 + t.x1) / 2; }
static double gap(const Text &a, const Text &b) { return std::max({0., a.x0 - b.x1, b.x0 - a.x1}); }

// The card is one flat color, so fill from next to the text and see if a clean rectangle comes out
static bool fill(const uint8_t *px, int stride, int sx, int sy, int tol, int x0, int y0, int x1, int y1, Card &o) {
	x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(1920, x1); y1 = std::min(1080, y1); if (sx < x0 || sx >= x1 || sy < y0 || sy >= y1) return false;
	int W = x1 - x0, H = y1 - y0; std::vector<uint8_t> m((size_t)W * H); std::vector<int> st{(sy - y0) * W + sx - x0}; const uint8_t *s = px + (size_t)sy * stride + sx * 4; int c[3] = {s[0], s[1], s[2]}; m[st[0]] = 1; int a = sx, b = sx, d = sy, e = sy;
	auto go = [&](int x, int y) { if (x < x0 || y < y0 || x >= x1 || y >= y1) return; uint8_t &k = m[(size_t)(y - y0) * W + x - x0]; if (k) return; const uint8_t *p = px + (size_t)y * stride + x * 4; for (int i = 0; i < 3; i++) if (std::abs(p[i] - c[i]) > tol) return; k = 1; st.push_back((y - y0) * W + x - x0); a = std::min(a, x); b = std::max(b, x); d = std::min(d, y); e = std::max(e, y); };
	while (!st.empty()) { int i = st.back(); st.pop_back(); int x = i % W + x0, y = i / W + y0; go(x - 1, y); go(x + 1, y); go(x, y - 1); go(x, y + 1); }
	if (a == x0 && x0 > 0 || b == x1 - 1 && x1 < 1920 || d == y0 && y0 > 0 || e == y1 - 1 && y1 < 1080) return false;      // ran out of the window: that's the background, not a card
	int w = b - a + 1, h = e - d + 1; if (w < 12 || h < 12) return false; auto at = [&](int x, int y) { return m[(size_t)(y - y0) * W + x - x0]; };
	int L = 0, R = 0, T = 0, B = 0; for (int y = d; y <= e; y++) { L += at(a, y) || at(a + 1, y) || at(a + 2, y); R += at(b, y) || at(b - 1, y) || at(b - 2, y); } for (int x = a; x <= b; x++) { T += at(x, d) || at(x, d + 1) || at(x, d + 2); B += at(x, e) || at(x, e - 1) || at(x, e - 2); }
	if (std::min(L, R) < .6 * h || std::min(T, B) < .6 * w) return false; o.x = a; o.y = d; o.w = w; o.h = h; return true;
}

// Move one side of the box out to where the card ends. Walks from several spots, since text or a picture can be in the way of some
static double side(const uint8_t *px, int stride, const Card &c, int dx, int dy, double most) {
	std::vector<int> e; const int step = 2, look = 4;
	for (int i = 1; i <= 15; i++) {
		int x = (int)(dx ? (dx > 0 ? c.x + c.w : c.x) : c.x + c.w * i / 16), y = (int)(dy ? (dy > 0 ? c.y + c.h : c.y) : c.y + c.h * i / 16), n = 0; bool hit = false;
		for (; n <= most; n += step) {
			int X = x + dx * (n + look), Y = y + dy * (n + look); if (X < 0 || Y < 0 || X > 1919 || Y > 1079) { hit = true; break; }
			const uint8_t *p = px + (size_t)(y + dy * n) * stride + (x + dx * n) * 4, *q = px + (size_t)Y * stride + X * 4; if (x + dx * n < 0 || x + dx * n > 1919 || y + dy * n < 0 || y + dy * n > 1079) { hit = true; break; }
			if (std::abs(p[0] - q[0]) + std::abs(p[1] - q[1]) + std::abs(p[2] - q[2]) > 24) { hit = true; break; }
		}
		if (hit) e.push_back(n);
	}
	int best = 0; double at = 0; for (int a : e) { int k = 0; for (int b : e) k += std::abs(a - b) <= 4; if (k > best || (k == best && a > at)) { best = k; at = a; } }
	return best >= 5 ? at + look / 2 : 0;
}

void Cards::feed(const std::vector<Text> &X, const uint8_t *px, int stride, double t, double px0, double px1) {
	if (t >= last && t - last < 2) return; last = t;
	std::vector<Text> V; for (auto &x : X) if (x.conf > .6f && !(mid(x) > px0 && mid(x) < px1)) V.push_back(x);
	std::map<int, Text> A; bool numbered = true;
	for (auto &x : V) { auto u = tight(x.s); if (x.conf > .7f && u.size() > 7 && !u.compare(0, 7, "PLAYER#") && u[7] >= '1' && u[7] <= '4' && !(u.size() > 8 && isdigit((unsigned char)u[8]))) A.emplace(u[7] - '0', x); }
	if (A.size() < 2) {      // no numbers, but one card below the other with the same label in each: they're in playing order
		A.clear(); numbered = false; std::vector<Text> I; for (auto &x : V) if (x.conf > .7f && tight(x.s) == "IFPARANK") I.push_back(x);
		std::sort(I.begin(), I.end(), [](auto &a, auto &b) { return a.y < b.y; }); if (I.size() < 2 || I.size() > 4) I.clear(); double a = 1e9, b = 0;
		for (size_t i = 1; i < I.size(); i++) { double d = I[i].y - I[i - 1].y; a = std::min(a, d); b = std::max(b, d); if (std::abs(I[i].x0 - I[0].x0) > 1.5 * I[0].h) b = 1e9; }
		if (b < 1.15 * a) for (size_t i = 0; i < I.size(); i++) A[(int)i + 1] = I[i];
	}
	std::map<int, Card> now; double wide = 0;
	for (auto &i : A) {
		const Text &a = i.second; double h = a.h, dy = 1e9, below = 1e9; for (auto &j : A) { double d = j.second.y - a.y; if (std::abs(d) > 2 * h) dy = std::min(dy, std::abs(d)); if (d > 2 * h) below = std::min(below, d); }
		Card c; bool ok = false; const Text *name = nullptr; double top = a.y - std::min(.55 * dy, 5.5 * h);
		if (numbered) {
			for (auto &x : V) if (std::abs(x.x0 - a.x0) < 1.5 * h && a.y - x.y > .8 * h && a.y - x.y < 3 * h && (!name || x.y > name->y)) name = &x;
			const double at[3][2] = {{a.x0 - .35 * h, a.y}, {a.x1 + .5 * h, a.y}, {a.x0 + h, a.y - .75 * h}};
			for (int tol : {3, 5, 8, 12}) for (auto &s : at) {
				Card q; if (!fill(px, stride, (int)s[0], (int)s[1], tol, (int)(a.x0 - 45 * h), (int)(a.y - std::min(10 * h, 1.1 * dy)), (int)(a.x0 + 60 * h), (int)(a.y + std::min(10 * h, 1.1 * dy)), q) || q.w < 6 * h || q.h < 2.2 * h || q.h > 1.05 * dy) continue;
				bool only = true; for (auto &j : A) { bool in = mid(j.second) > q.x && mid(j.second) < q.x + q.w && j.second.y > q.y && j.second.y < q.y + q.h; only &= in == (j.first == i.first); }
				if (only && (!ok || q.w * q.h > c.w * c.h)) { c = q; ok = true; }
			}
		} else {
			const Text *info = nullptr; for (auto &x : V) if (tight(x.s).find("IFPA#") != std::string::npos && a.y - x.y > h && a.y - x.y < .8 * dy && (!info || x.y > info->y)) info = &x;
			if (info) { for (auto &x : V) if (std::abs(x.x0 - info->x0) < 1.5 * h && info->y - x.y > .6 * h && info->y - x.y < 3 * h && (!name || x.y > name->y)) name = &x; top = info->y - 2.4 * h; }
		}
		if (!ok) {      // no clean edges, so go around the text
			double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9, end = numbered ? a.y + (below < 1e8 ? below : dy < 1e8 ? dy : 5.1 * h) - 1.1 * h : top + dy - 3 * h;
			for (auto &x : V) {
				if (numbered) { if (x.y < a.y - .9 * h || x.y > end || gap(x, a) > 9 * h) continue; bool mine = true; for (auto &j : A) if (std::abs(j.second.y - a.y) < h && gap(x, j.second) < gap(x, a)) mine = false; if (!mine || x.x1 - x.x0 > 14 * h) continue; }
				else if (x.y < top || x.y > end || x.x0 < a.x0 - 2 * h || x.x1 > a.x0 + 45 * h) continue;
				x0 = std::min(x0, x.x0); x1 = std::max(x1, x.x1); y0 = std::min(y0, x.y - x.h / 2); y1 = std::max(y1, x.y + x.h / 2);
			}
			if (x1 < x0) continue; c.x = x0 - .6 * h; c.w = x1 - x0 + 1.2 * h; c.y = y0 - .4 * h; c.h = y1 - y0 + .8 * h; if (!numbered) {
				double r = side(px, stride, c, 1, 0, 45 * h), l = side(px, stride, c, -1, 0, 4 * h), u = side(px, stride, c, 0, -1, 5 * h), d = side(px, stride, c, 0, 1, 7 * h); c.x -= l; c.w += l + r; c.y -= u; c.h += u + d; wide = std::max(wide, c.w); }
		}
		if (name && (ok || !numbered) && name->conf > .7f && name->s.find_first_of("#:0123456789") == std::string::npos && std::count_if(name->s.begin(), name->s.end(), [](char q) { return cap(q) || low(q); }) > 2) c.name = spaced(name->s);
		c.seen = t; now[i.first] = c;
	}
	for (auto &i : now) { if (wide > 0) i.second.w = wide; auto &p = players[i.first]; if (i.second.name.empty() && std::abs(p.x - i.second.x) < 20) i.second.name = p.name; p = i.second; }
	for (auto i = players.begin(); i != players.end();) if (t - i->second.seen > 12 || t < i->second.seen) i = players.erase(i); else ++i;
}
}

// Test tool: runs only the score logic on saved screen readings. PX="LEFT RIGHT" (the playfield) replay FILE [v] [DRAIN_SECOND...], lines of "t x0 x1 y r ry h conf text"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include "text.h"
int main(int c, char **v) {
	std::ifstream f(v[1]); std::string l; pv::Board b; std::vector<pv::Text> x; double t = -1; long long pts = 0;
	b.onPoints = [&](long long p, double at) { pts += p; if (c > 2 && v[2][0] == 'v') printf("  %.1f +%lld = %lld\n", at, p, b.score); };
	b.onEvent = [&](const std::string &w, double at) { printf("%.1f %s%s score %lld; ", at, w.c_str(), w == "player" || w == "next" ? std::to_string(b.player).c_str() : w == "ball" ? std::to_string(b.ball).c_str() : "", b.score); };
	auto go = [&] { if (t >= 0) { bool e = false; for (int i = 2; i < c; i++) { double d = atof(v[i]); e |= d > 0 && t >= d && t < d + .5; } const char *f = getenv("PX"); double l = 0, r = 0; if (f) sscanf(f, "%lf %lf", &l, &r); b.feed(x, t, l, r, 0, e); static long long was = -2; if (getenv("PV_EACH") && b.score != was) printf("\n%.1f p%d %lld", t, b.player, was = b.score); } x.clear(); };
	while (std::getline(f, l)) { std::istringstream s(l); double n; pv::Text q; s >> n >> q.x0 >> q.x1 >> q.y >> q.r >> q.ry >> q.h >> q.conf; if (q.conf > 5) { q.conf -= 10; q.reel = true; } std::getline(s, q.s); if (!q.s.empty()) q.s.erase(0, 1); if (n != t) { go(); t = n; } x.push_back(q); }
	go(); printf("\n  end: player %d ball %d score %lld points %lld\n", b.player, b.ball, b.score, pts);
}

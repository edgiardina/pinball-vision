// Finds the ball save light: nearly every modern game has one in the middle, at the tips of the flippers, and it blinks
// about three times a second while the save is on. No reading of the words on it, they're too small in most streams.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace pv {
class SaveLight {
public:
	static constexpr int GW = 14, GH = 23, N = 40;                           // a grid of cells L/12 wide, N pictures at 20 a second
	static constexpr double TOP = -.25;                                      // where the grid starts, from the pivots. The light is level with them on some games
	bool flashing() const { return on; }
	double last = -1e9, since = -1e9;                                        // when it was last seen blinking, and when that started
	double x = 0, y = 0, hz = 0;                                             // where, in flipper lengths from the middle between the pivots

	void reset() { n = 0; run = 0; on = false; next = -1e9; }
	// `bright(px, py)` gives 0 to 1 for a pixel. cx, cy = middle between the two flipper pivots, L = flipper length, all in those pixels
	template <class F> void feed(F bright, int W, int H, double cx, double cy, double L, double t) {
		if (t < next && t > next - 1) return;
		next = t > next + .1 ? t + .05 : next + .05;
		if (n && t - times[(n - 1) % N] > .3) { n = 0; run = 0; on = false; }            // a gap would look like a change of speed
		auto &g = hist[n % N]; double c = L / 12;
		for (int j = 0; j < GH; j++) for (int i = 0; i < GW; i++) {
			int x0 = (int)std::lround(cx + (i - GW / 2.) * c), y0 = (int)std::lround(cy + TOP * L + j * c), x1 = std::max(x0 + 1, (int)std::lround(cx + (i + 1 - GW / 2.) * c)), y1 = std::max(y0 + 1, (int)std::lround(cy + TOP * L + (j + 1) * c));
			float s = 0; int k = 0; for (int q = std::max(0, y0); q < std::min(H, y1); q++) for (int p = std::max(0, x0); p < std::min(W, x1); p++) { s += bright(p, q); k++; }
			g[j * GW + i] = k ? s / k : 0;
		}
		times[n % N] = t; n++;
		if (on) {                                                            // watch that one spot until it stops switching
			float v = spot((n - 1) % N); bool h = lit ? v > lo + .4f * (hi - lo) : v > lo + .6f * (hi - lo);
			if (h != lit) { lit = h; last = t; } else if (t - last > .5) { on = false; run = 0; }
			if (on && n % 5 == 0) { bool l = lit; float a = lo, b = hi; bad = steady() ? 0 : bad + 1; lit = l; lo = a; hi = b; if (bad >= 4) { on = false; run = 0; } }
		} else if (n >= N && n % 5 == 0) {
			if (!look() || !steady()) run = 0; else if (++run >= 2) { on = true; last = since = t; bad = 0; }
		}
	}
private:
	float spot(int k) const { float s = 0; int a = std::clamp(int(GW / 2. + x * 12), 1, GW - 2), b = std::clamp(int((y - TOP) * 12), 1, GH - 2); for (int j = -1; j < 2; j++) for (int i = -1; i < 2; i++) s += hist[k][(b + j) * GW + a + i]; return s / 9; }
	// A lamp is on or off, with switches at even times. A ball or a flipper that goes by isn't
	bool steady() {
		float v[N], s[N]; for (int i = 0; i < N; i++) s[i] = v[i] = spot((n + i) % N); std::sort(s, s + N); lo = s[N / 10]; hi = s[N * 9 / 10]; if (hi - lo < .1f) return false;
		lit = v[0] > (lo + hi) / 2; int at = -1, k = 0, longest = 0;
		for (int i = 1; i < N; i++) { bool h = lit ? v[i] > lo + .4f * (hi - lo) : v[i] > lo + .6f * (hi - lo); if (h == lit) continue; if (at >= 0) longest = std::max(longest, i - at); lit = h; at = i; k++; }
		return k >= 6 && longest <= 9 && N - at <= 9;
	}
	bool look() {
		// Per cell: how much of the change is one steady blink?
		static const auto T = [] { std::array<std::array<std::array<float, N>, 2>, 13> a{}; for (int f = 0; f < 13; f++) for (int i = 0; i < N; i++) { double w = .5 - .5 * std::cos(2 * 3.14159265358979 * (i + .5) / N), q = 2 * 3.14159265358979 * (1.5 + f * .25) * i / 20; a[f][0][i] = float(w * std::cos(q)); a[f][1][i] = float(w * std::sin(q)); } return a; }();
		static const float W2 = [] { float s = 0; for (int i = 0; i < N; i++) { double w = .5 - .5 * std::cos(2 * 3.14159265358979 * (i + .5) / N); s += float(w * w); } return s; }();
		std::array<int, GW * GH> on{};
		for (int c = 0; c < GW * GH; c++) {
			float v[N], m = 0; for (int i = 0; i < N; i++) m += v[i] = hist[(n + i) % N][c]; m /= N;
			float s[N]; std::copy(v, v + N, s); std::sort(s, s + N); if (s[N * 9 / 10] - s[N / 10] < .12f) continue;
			float tot = 0, best = 0; int bf = 0; for (int i = 0; i < N; i++) { v[i] -= m; double w = .5 - .5 * std::cos(2 * 3.14159265358979 * (i + .5) / N); tot += float(v[i] * v[i] * w * w); }
			for (int f = 0; f < 13; f++) { float a = 0, b = 0; for (int i = 0; i < N; i++) { a += v[i] * T[f][0][i]; b += v[i] * T[f][1][i]; } float e = 2 * (a * a + b * b) / W2; if (e > best) { best = e; bf = f; } }
			if (best > .6f * tot && bf >= 2 && bf <= 11) on[c] = bf + 1;         // 2 to 4.25 a second, and not on the edge of what we tried
		}
		// The biggest patch of cells that blink together has to be round-ish and in the middle
		bool ok = false; int most = 0;
		for (int c = 0; c < GW * GH; c++) if (on[c] > 0) {
			std::vector<int> q{c}; int f = on[c]; on[c] = -f; double sx = 0, sy = 0, sf = 0; int x0 = GW, x1 = 0, y0 = GH, y1 = 0;
			for (size_t k = 0; k < q.size(); k++) { int i = q[k] % GW, j = q[k] / GW, g = -on[q[k]]; sx += i; sy += j; sf += g; x0 = std::min(x0, i); x1 = std::max(x1, i); y0 = std::min(y0, j); y1 = std::max(y1, j);
				for (int d = 0; d < 4; d++) { int a = i + (d == 0) - (d == 1), b = j + (d == 2) - (d == 3), z = b * GW + a; if (a >= 0 && a < GW && b >= 0 && b < GH && on[z] > 0 && std::abs(on[z] - g) <= 1) { on[z] = -on[z]; q.push_back(z); } } }
			int k = (int)q.size(), w = x1 - x0 + 1, h = y1 - y0 + 1; if (k < 6 || k <= most) continue; most = k;
			double X = (sx / k + .5 - GW / 2.) / 12, Y = TOP + (sy / k + .5) / 12;
			ok = std::abs(X) < .33 && Y > .05 && w <= 2.2 * h + 1 && h <= 2.2 * w + 1 && h <= 12; if (ok) { x = X; y = Y; hz = 1.5 + (sf / k - 1) * .25; }
		}
		return ok;
	}
	std::array<std::array<float, GW * GH>, N> hist{}; std::array<double, N> times{}; int n = 0, run = 0, bad = 0; bool on = false, lit = false; float lo = 0, hi = 0; double next = -1e9;
};
}

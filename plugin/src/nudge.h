// Counts nudges. The camera is on its own stand, so when a player shoves the game the whole playfield moves in the picture,
// swings back and settles. A nudge is far smaller than a pixel shift you'd notice, so this compares small patches of the
// picture with a slowly updated reference, and only believes a shift that most patches agree on. Lamps, balls and flippers
// change a few patches, never all of them the same way.
#pragma once
#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <vector>

namespace pv {
class Nudge {
public:
	static constexpr double LEAST = .07, AT_FLIP = .12, WAIT = 1.05;         // inches a nudge moves the game at least, the same right at a flip, and seconds until we decide
	std::function<void(double t, double inches)> onNudge;                    // called WAIT seconds after it happened
	std::function<void(double t, double x, double y, double agree)> trace;   // every frame, in inches, for the test tool
	double flipShake() const { if (kicks.size() < 5) return 0; auto v = std::vector<double>(kicks.begin(), kicks.end()); return mid(v); }
	// The coils shake the game too, on some games a lot. So a jolt has to beat what a flip normally does here, and by more if it comes with a flip
	double cutoff(bool atFlip) const { return atFlip ? std::max(AT_FLIP, 3.5 * flipShake()) : std::max(LEAST, 2 * flipShake()); }

	void reset() { W = H = 0; past.clear(); flips.clear(); lately.clear(); busy = false; }   // another camera, or the picture moved. How much a flip shakes this game stays known
	void flip(double t) { for (auto *q : {&flips, &lately}) { q->push_back(t); if (q->size() > 60) q->pop_front(); } }
	// gray 0 to 1, L = flipper length in these pixels. A flipper is about 3 inches long
	void feed(const float *g, int w, int h, double L, double t) {
		if (w / 2 != W || h / 2 != H || (!past.empty() && (t - past.back().t > .5 || t < past.back().t))) { reset(); W = w / 2; H = h / 2; NX = std::max(3, (int)std::lround(w / L / 1.15)); NY = std::max(3, (int)std::lround(h / L / 1.15)); n = 0; }
		shrink(g, w); if (!n) ref = f;
		if (n % 6 == 0) learn();
		double sx = 0, sy = 0, agree = 0; size_t N = (size_t)W * H;
		for (int k = 0; k < 3; k++) {
			const float *q = f.data(); if (k) { move(sx, sy); q = m.data(); }
			double dx, dy; if (!compare(q, std::hypot(sx, sy), dx, dy, agree)) { agree = 0; break; }
			sx += dx; sy += dy; if (std::hypot(dx, dy) < .03) break;
		}
		if (agree > .5) { move(sx, sy); for (size_t i = 0; i < N; i++) ref[i] += (m[i] - ref[i]) * .03f; } else for (size_t i = 0; i < N; i++) ref[i] += (f[i] - ref[i]) * .1f;
		n++; double k = 2 * 3 / L; if (trace) trace(t, sx * k, sy * k, agree); note(t, sx * k, sy * k, agree);
	}
	// How far the game is from where it normally is, in inches. agree = share of the patches that say so
	void note(double t, double x, double y, double agree) {
		past.push_back({t, x, y, agree}); while (past.front().t < t - 5) past.pop_front();
		decide(t);
	}
private:
	struct Shift { double t, x, y, agree, size = -1; };
	static double mid(std::vector<double> &v) { if (v.empty()) return 0; auto i = v.begin() + v.size() / 2; std::nth_element(v.begin(), i, v.end()); return *i; }

	// Half size, and a small blur so a shift of a fraction of a pixel changes the brightness evenly
	void shrink(const float *g, int w) {
		size_t N = (size_t)W * H; f.resize(N); m.resize(N);
		for (int y = 0; y < H; y++) { const float *a = g + (size_t)y * 2 * w, *b = a + w; float *o = &m[(size_t)y * W]; for (int x = 0; x < W; x++) o[x] = (a[2 * x] + a[2 * x + 1] + b[2 * x] + b[2 * x + 1]) * 63.75f; }
		static const float K[4] = {.2707f, .2167f, .1112f, .0366f}; tmp.resize(N);
		for (int y = 0; y < H; y++) { const float *r[7]; for (int i = -3; i < 4; i++) r[i + 3] = &m[(size_t)std::clamp(y + i, 0, H - 1) * W]; float *o = &tmp[(size_t)y * W]; for (int x = 0; x < W; x++) o[x] = K[0] * r[3][x] + K[1] * (r[2][x] + r[4][x]) + K[2] * (r[1][x] + r[5][x]) + K[3] * (r[0][x] + r[6][x]); }
		for (int y = 0; y < H; y++) { const float *r = &tmp[(size_t)y * W]; float *o = &f[(size_t)y * W]; for (int x = 3; x < W - 3; x++) o[x] = K[0] * r[x] + K[1] * (r[x - 1] + r[x + 1]) + K[2] * (r[x - 2] + r[x + 2]) + K[3] * (r[x - 3] + r[x + 3]); for (int x : {0, 1, 2, W - 3, W - 2, W - 1}) o[x] = r[x]; }
	}
	// The slopes of the reference, and per patch what turns a difference in brightness into a shift
	void learn() {
		size_t N = (size_t)W * H; base = ref; gx.assign(N, 0.f); gy.assign(N, 0.f); patches.assign((size_t)NX * NY, {});
		for (int y = 1; y < H - 1; y++) { const float *r = &base[(size_t)y * W]; float *a = &gx[(size_t)y * W], *b = &gy[(size_t)y * W]; for (int x = 1; x < W - 1; x++) { a[x] = (r[x + 1] - r[x - 1]) * .5f; b[x] = (r[x + W] - r[x - W]) * .5f; } }
		for (int p = 0; p < NX * NY; p++) {
			auto &q = patches[p]; int i = p % NX, j = p / NX; q.x0 = std::max(2, i * W / NX); q.x1 = std::min(W - 2, (i + 1) * W / NX); q.y0 = std::max(2, j * H / NY); q.y1 = std::min(H - 2, (j + 1) * H / NY); q.n = (q.x1 - q.x0) * (q.y1 - q.y0);
			float s[9] = {}; for (int y = q.y0; y < q.y1; y++) { const float *a = &gx[(size_t)y * W], *b = &gy[(size_t)y * W], *r = &base[(size_t)y * W]; float c0 = 0, c1 = 0, c2 = 0, c3 = 0, c4 = 0, c5 = 0, c6 = 0, c7 = 0, c8 = 0;
				for (int x = q.x0; x < q.x1; x++) { float z = r[x] - 128; c0 += a[x] * a[x]; c1 += a[x] * b[x]; c2 += b[x] * b[x]; c3 += a[x] * z; c4 += b[x] * z; c5 += z * z; c6 += a[x]; c7 += b[x]; c8 += z; }
				s[0] += c0; s[1] += c1; s[2] += c2; s[3] += c3; s[4] += c4; s[5] += c5; s[6] += c6; s[7] += c7; s[8] += c8; }
			double A[4][8] = {{s[0] + 20., s[1], s[3], s[6]}, {s[1], s[2] + 20., s[4], s[7]}, {s[3], s[4], s[5] + 1., s[8]}, {s[6], s[7], s[8], q.n + .001}};
			q.ok = s[0] > q.n * .5f && s[2] > q.n * .5f;                         // a flat patch can't tell
			for (int r = 0; r < 4; r++) A[r][4 + r] = 1;
			for (int c = 0; c < 4; c++) { int b = c; for (int r = c; r < 4; r++) if (std::abs(A[r][c]) > std::abs(A[b][c])) b = r; for (int k = 0; k < 8; k++) std::swap(A[c][k], A[b][k]); double d = A[c][c]; if (std::abs(d) < 1e-9) { q.ok = false; break; }
				for (int k = 0; k < 8; k++) A[c][k] /= d; for (int r = 0; r < 4; r++) if (r != c) { double e = A[r][c]; for (int k = 0; k < 8; k++) A[r][k] -= e * A[c][k]; } }
			for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) q.inv[r][c] = (float)A[r][4 + c];
		}
	}
	bool compare(const float *q, double far_, double &dx, double &dy, double &agree) {
		struct One { double x, y, off; }; std::vector<One> v; v.reserve(patches.size());
		for (auto &p : patches) if (p.ok) {
			float s0 = 0, s1 = 0, s2 = 0, s3 = 0;
			for (int y = p.y0; y < p.y1; y++) { size_t o = (size_t)y * W; const float *a = &gx[o], *b = &gy[o], *r = &base[o], *c = q + o; float t0 = 0, t1 = 0, t2 = 0, t3 = 0; for (int x = p.x0; x < p.x1; x++) { float z = c[x] - 128; t0 += a[x] * z; t1 += b[x] * z; t2 += (r[x] - 128) * z; t3 += z; } s0 += t0; s1 += t1; s2 += t2; s3 += t3; }
			float c[4]; for (int i = 0; i < 4; i++) c[i] = p.inv[i][0] * s0 + p.inv[i][1] * s1 + p.inv[i][2] * s2 + p.inv[i][3] * s3;
			float e = 0; for (int y = p.y0; y < p.y1; y++) { size_t o = (size_t)y * W; const float *a = &gx[o], *b = &gy[o], *r = &base[o], *d = q + o; float t = 0; for (int x = p.x0; x < p.x1; x++) t += std::fabs(c[0] * a[x] + c[1] * b[x] + c[2] * (r[x] - 128) + c[3] - (d[x] - 128)); e += t; }
			float gain = std::max(.2f, c[2]); v.push_back({-c[0] / gain, -c[1] / gain, e / p.n});
		}
		if (v.size() < 8) return false;
		std::sort(v.begin(), v.end(), [](const One &a, const One &b) { return a.off < b.off; }); v.resize(v.size() * 7 / 10);
		std::vector<double> x, y; for (auto &o : v) { x.push_back(o.x); y.push_back(o.y); } dx = mid(x); dy = mid(y); far_ = std::max(far_, std::hypot(dx, dy)); int k = 0;
		for (auto &o : v) k += std::hypot(o.x - dx, o.y - dy) < .15 + .25 * far_; agree = (double)k / v.size(); return true;
	}
	void move(double sx, double sy) {                                         // f shifted back into m
		sx = std::clamp(sx, -20., 20.); sy = std::clamp(sy, -20., 20.); int ix = (int)std::floor(sx), iy = (int)std::floor(sy); float ax = float(sx - ix), ay = float(sy - iy), a = (1 - ax) * (1 - ay), b = ax * (1 - ay), c = (1 - ax) * ay, d = ax * ay;
		int x0 = std::clamp(-ix, 0, W), x1 = std::clamp(W - 1 - ix, x0, W);
		for (int y = 0; y < H; y++) {
			const float *p = &f[(size_t)std::clamp(y + iy, 0, H - 1) * W], *q = &f[(size_t)std::clamp(y + iy + 1, 0, H - 1) * W]; float *o = &m[(size_t)y * W];
			for (int x = x0; x < x1; x++) o[x] = a * p[x + ix] + b * p[x + ix + 1] + c * q[x + ix] + d * q[x + ix + 1];
			for (int x = 0; x < x0; x++) o[x] = p[0]; for (int x = x1; x < W; x++) o[x] = p[W - 1];
		}
	}

	// Looks at the moment WAIT seconds ago, because it takes the time after a jolt to tell it from a camera that moved for good
	void decide(double now) {
		double at = now - WAIT; size_t i = past.size(); while (i && past[i - 1].t > at) i--; if (!i) return; auto &s = past[i - 1]; if (s.size >= 0) return;
		auto middle = [&](double a, double b, double &x, double &y) { std::vector<double> u, v; for (auto &p : past) if (p.t >= a && p.t <= b) { u.push_back(p.x); v.push_back(p.y); } x = mid(u); y = mid(v); return u.size(); };
		double x, y; middle(s.t - 1, s.t + 1, x, y); s.size = s.agree > .5 ? std::hypot(s.x - x, s.y - y) : 0;
		// A flip shakes the game too. Learn how much is normal here
		while (!flips.empty() && flips.front() < s.t - .3) { double f0 = flips.front(), top = -1; flips.pop_front(); for (auto &p : past) if (p.t > f0 - .1 && p.t < f0 + .25 && p.size >= 0) top = std::max(top, p.size); if (top >= 0) { kicks.push_back(top); if (kicks.size() > 40) kicks.pop_front(); } }
		double cut = cutoff(false);
		if (!busy) { if (s.size > cut) { busy = true; start = quiet = s.t; top = 0; middle(s.t - 1, s.t - .1, x0, y0); } else return; }
		top = std::max(top, s.size); if (s.size > .6 * cut) quiet = s.t;
		if (s.t - quiet < .3) return;
		busy = false; double x1, y1; middle(quiet + .3, now, x1, y1);
		if (std::hypot(x1 - x0, y1 - y0) > .5) return;                          // a hard shove can slide the game a little, but this far off it's the camera
		if (s.t - start > 2.5) return;                                         // a game settles within a second or two
		int all = 0, sure = 0; for (auto &p : past) if (p.t > start - .3 && p.t < start + .7) { all++; sure += p.agree > .5; }
		if (sure * 2 < all) return;                                           // hands or a head in the picture. A few frames can agree by chance
		bool atFlip = false; for (double q : lately) atFlip |= q > start - .3 && q < start + .12;
		if (atFlip && top < cutoff(true)) return;
		if (onNudge) onNudge(start, top);
	}
	struct Patch { int x0 = 0, x1 = 0, y0 = 0, y1 = 0, n = 0; bool ok = false; float inv[4][4] = {}; };
	std::vector<Patch> patches; std::vector<float> f, m, tmp, ref, base, gx, gy; int W = 0, H = 0, NX = 0, NY = 0, n = 0;
	std::deque<Shift> past; std::deque<double> flips, lately, kicks; bool busy = false; double start = 0, quiet = 0, top = 0, x0 = 0, y0 = 0;
};
}

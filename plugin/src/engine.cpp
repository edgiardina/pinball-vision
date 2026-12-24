#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "net.h"
#include <dml_provider_factory.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <sstream>
#include "engine.h"
#include "text.h"
#include "cards.h"
#include "heat.h"

namespace pv {
static const double PI = 3.14159265358979323846;
static double dist(V2 a, V2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
static double wrap(double a) { a = std::fmod(a + PI, 2 * PI); return (a < 0 ? a + 2 * PI : a) - PI; }
static double median(std::vector<double> v) {
	if (v.empty()) return 0;
	size_t n = v.size() / 2;
	std::nth_element(v.begin(), v.begin() + n, v.end());
	if (v.size() % 2) return v[n];
	double hi = v[n];
	return (hi + *std::max_element(v.begin(), v.begin() + n)) / 2;
}
static double nowMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// ---- ONNX Runtime -------------------------------------------------------------------------------------------------
// Windows has its own older onnxruntime.dll in System32, so load ours by full path instead of linking to it.
Ort::Env *env = nullptr;
bool Engine::loadRuntime(const std::wstring &d, std::string &err) {
	if (env) return true;
	LoadLibraryExW((d + L"\\DirectML.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
	HMODULE h = LoadLibraryExW((d + L"\\onnxruntime.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
	if (!h) { err = "couldn't load onnxruntime.dll, error " + std::to_string(GetLastError()); return false; }
	auto base = (const OrtApiBase *(ORT_API_CALL *)())GetProcAddress(h, "OrtGetApiBase");
	const OrtApi *api = base ? base()->GetApi(ORT_API_VERSION) : nullptr;
	if (!api) { err = "onnxruntime.dll is the wrong version"; return false; }
	Ort::InitApi(api);
	env = new Ort::Env(ORT_LOGGING_LEVEL_ERROR, "pinball");
	return true;
}

static std::mutex modelMx; static std::map<std::wstring, std::weak_ptr<Model>> models;      // several filters in one OBS use the same models
Net::Net(const std::wstring &file, int c, int h, int w, bool gpu, std::map<std::string, int> dims) : shape{1, c, h, w}, in((size_t)c * h * w), c(c), h(h), w(w) {
	if (dims.empty()) dims = {{"h", h}, {"w", w}};
	std::wstring key = file + (gpu ? L"|gpu" : L"|cpu"); for (auto &d : dims) key += L"|" + std::to_wstring(d.second);
	std::lock_guard<std::mutex> l(modelMx); if ((m = models[key].lock())) { onGpu = m->onGpu; run(); return; }
	for (int tryGpu = gpu; tryGpu >= 0 && !m; tryGpu--) {
		try {
			Ort::SessionOptions o;
			for (auto &d : dims) o.AddFreeDimensionOverrideByName(d.first.c_str(), d.second);         // fixed sizes let DirectML compile the whole graph
			o.AddConfigEntry("session.intra_op.allow_spinning", "0");             // idle threads would otherwise burn CPU that OBS needs
			if (tryGpu) {
				o.SetIntraOpNumThreads(1);
				o.DisableMemPattern();
				o.SetExecutionMode(ORT_SEQUENTIAL);
				const OrtDmlApi *dml = nullptr;
				Ort::ThrowOnError(Ort::GetApi().GetExecutionProviderApi("DML", ORT_API_VERSION, (const void **)&dml));
				Ort::ThrowOnError(dml->SessionOptionsAppendExecutionProvider_DML(o, 0));
			} else o.SetIntraOpNumThreads(4);
			m = std::make_shared<Model>(); m->s = std::make_unique<Ort::Session>(*env, file.c_str(), o);
			Ort::AllocatorWithDefaultOptions al; m->in = m->s->GetInputNameAllocated(0, al).get(); m->out = m->s->GetOutputNameAllocated(0, al).get();
			onGpu = m->onGpu = tryGpu;
			run();                                                       // first run is slow, get it out of the way
		} catch (const Ort::Exception &) { m.reset(); if (!tryGpu) throw; }
	}
	models[key] = m;
}
void Net::run() {
	auto mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
	auto x = Ort::Value::CreateTensor<float>(mem, in.data(), in.size(), shape.data(), 4);
	const char *a[] = {m->in.c_str()}, *b[] = {m->out.c_str()};
	std::unique_lock<std::mutex> l(m->mx, std::defer_lock); if (m->onGpu) l.lock();      // DirectML can't run one model from two threads at once
	auto y = m->s->Run(Ort::RunOptions{nullptr}, a, &x, 1, b, 1);
	if (l.owns_lock()) l.unlock();
	auto info = y[0].GetTensorTypeAndShapeInfo(); outShape = info.GetShape();
	if (outShape.size() == 4) oc = (int)outShape[1], oh = (int)outShape[2], ow = (int)outShape[3];
	const float *p = y[0].GetTensorData<float>(); out.assign(p, p + info.GetElementCount());
}
std::string Net::meta(const char *key) {
	Ort::AllocatorWithDefaultOptions al; auto v = m->s->GetModelMetadata().LookupCustomMetadataMapAllocated(key, al); return v ? v.get() : "";
}

// ---- Stats --------------------------------------------------------------------------------------------------------
int Tally::drainTotal() const { int n = 0; for (auto &d : drains) n += d.second; return n; }
void Tally::add(const Tally &o, int s) { flipsL += s * o.flipsL; flipsR += s * o.flipsR; saves += s * o.saves; nudges += s * o.nudges; points += s * o.points; play += s * o.play; for (auto &d : o.drains) drains[d.first] += s * d.second; }
void Stats::each(const std::function<void(Tally &)> &f) { f(ballT); f(players[player]); f(game); f(all); }
static std::string commas(long long v) { auto s = std::to_string(v); for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, ","); return s; }
std::string Stats::json(int show) const {
	auto it = players.find(player); static const Tally none; const Tally &mine = it == players.end() ? none : it->second;
	const Tally &t = show == 0 ? ballT : show == 1 ? mine : show == 2 ? game : all;
	auto cnt = [&](const char *k) { auto i = t.drains.find(k); return i == t.drains.end() ? 0 : i->second; };
	int l = cnt("left outlane"), c = cnt("center"), r = cnt("right outlane"), n = t.drainTotal(), f = t.flipsL + t.flipsR; auto pct = [&](int v) { return n ? (int)std::lround(100. * v / n) : 0; };
	auto ppm = [](const Tally &t) { return t.play > 5 ? (long long)(t.points / t.play * 60) : 0; };
	const char *names[] = {"This ball", "This player", "This game", "Everything"};
	std::ostringstream o;
	o << "{\"ready\":" << (ready ? "true" : "false") << ",\"flippers\":" << flippers << ",\"showing\":\"" << names[show & 3] << "\",\"score_found\":" << (score >= 0 ? "true" : "false")
	  << ",\"score\":\"" << (score >= 0 ? commas(score) : "") << "\",\"player\":" << player << ",\"ball\":" << ball
	  << ",\"points\":\"" << commas(t.points) << "\",\"points_per_minute\":\"" << commas(ppm(t)) << "\",\"points_per_minute_this_ball\":\"" << commas(ppm(ballT)) << "\",\"points_per_flip\":\"" << commas(f ? t.points / f : 0) << "\",\"play_seconds\":" << (int)t.play
	  << ",\"flips_left\":" << t.flipsL << ",\"flips_right\":" << t.flipsR << ",\"flips\":" << f << ",\"flips_this_ball\":" << ballT.flipsL + ballT.flipsR << ",\"flips_last_ball\":" << lastBallFlips
	  << ",\"last_drain\":\"" << lastDrain << "\",\"nudges\":" << t.nudges << ",\"nudges_this_ball\":" << ballT.nudges << ",\"ball_saves\":" << t.saves << ",\"drains\":" << n << ",\"drains_left\":" << l << ",\"drains_center\":" << c << ",\"drains_right\":" << r << ",\"drains_other\":" << n - l - c - r
	  << ",\"drain_left_pct\":" << pct(l) << ",\"drain_center_pct\":" << pct(c) << ",\"drain_right_pct\":" << pct(r);
	auto quoted = [](const std::string &s) { std::string q = "\""; for (char c : s) if ((unsigned char)c >= 32) { if (c == '"' || c == '\\') q += '\\'; q += c; } return q + "\""; };
	auto name = [&](int p) { auto i = this->names.find(p); return i == this->names.end() ? std::string() : i->second; };
	o << ",\"name\":" << quoted(name(player)) << ",\"players\":["; bool first = true;
	for (int p = 1; p <= 4; p++) {
		auto a = players.find(p); auto b = scores.find(p); if (a == players.end() && b == scores.end()) continue; const Tally &w = a == players.end() ? none : a->second;
		o << (first ? "" : ",") << "{\"player\":" << p << ",\"name\":" << quoted(name(p)) << ",\"score\":\"" << (b == scores.end() ? "" : commas(b->second)) << "\",\"points_per_minute\":\"" << commas(ppm(w)) << "\",\"flips\":" << w.flipsL + w.flipsR << ",\"drains\":" << w.drainTotal() << ",\"play_seconds\":" << (int)w.play << "}"; first = false;
	}
	o << "],\"drains_all\":" << all.drainTotal() << ",\"ball_seconds\":" << (int)ballT.play << "}";      // drains_all goes up with each drain, whatever "show" is
	return o.str();
}

// ---- Reading each flipper's position on every frame ---------------------------------------------------------------
// The flipper model only runs a few times a second. It labels frames as "rest" or "raised", and from those we learn what
// each flipper looks like in both positions, then compare every frame with the two.
struct Engine::Watch {
	Arm a; int side = 0, id = 0, x0 = 0, y0 = 0, w = 0, h = 0, nRest = 0, nUp = 0;
	std::vector<float> rest, up;
	std::deque<std::pair<double, std::vector<float>>> hist;                    // kept until both looks are known, then replayed
	bool ready = false, isUp = false; int run = 0;
	std::vector<float> cut(const std::vector<float> &g, int W, int H) const {
		std::vector<float> p; p.reserve((size_t)w * h / 4 + 1);
		for (int y = y0; y < y0 + h; y += 2) for (int x = x0; x < x0 + w; x += 2) p.push_back(g[(size_t)std::clamp(y, 0, H - 1) * W + std::clamp(x, 0, W - 1)]);
		double m = 0, v = 0; for (float q : p) m += q; m /= p.size(); for (float q : p) v += (q - m) * (q - m);
		float k = (float)(1 / std::sqrt(v / p.size() + 1e-5)); for (float &q : p) q = (q - (float)m) * k;
		return p;
	}
	// 1 = just went up, 0 = nothing new
	int step(const std::vector<float> &p) {
		double num = 0, den = 1e-9, cr = 0, cu = 0; size_t n = p.size();
		for (size_t i = 0; i < n; i++) { double d = up[i] - rest[i]; num += (p[i] - (up[i] + rest[i]) / 2) * d; den += d * d; cr += p[i] * rest[i]; cu += p[i] * up[i]; }
		if (std::max(cr, cu) / n < .45) { run = 0; return 0; }                   // looks like neither: scene cut or something in the way
		double s = num / den + .5; bool want = isUp ? s > .35 : s > .65;
		if (want == isUp) { run = 0; return 0; }
		if (++run < 2) return 0;
		isUp = want; run = 0; return want;
	}
};

// ---- Engine -------------------------------------------------------------------------------------------------------
Engine::Engine(const std::wstring &d, bool g) : dir(d), gpu(g) {
	st.player = 1;
	wide = std::make_unique<Net>(dir + L"\\flippers.onnx", 3, 544, 960, gpu);
	trails = std::make_unique<Trail>(); heat = std::make_unique<Heat>(dir, gpu); heat->trails = trails.get();
	device = wide->onGpu ? "GPU" : "CPU";
	nudge.onNudge = [this](double at, double inches) {
		if (!playing(at)) return;                                              // people also shove a game between balls
		{ std::lock_guard<std::mutex> l(mx); nudgeTimes.push_back(at); if (nudgeTimes.size() > 100) nudgeTimes.pop_front(); st.each([](Tally &a) { a.nudges++; }); }
		char b[16]; snprintf(b, 16, "%.2f", inches); emit("nudge", b, at);
	};
	state.onChange = [this](GameState::Phase p, double t) { if (p == GameState::Over) { unsave(t); emit("over", "", t); } else if (p == GameState::Playing) emit("goes on", "", t); };
}
Engine::~Engine() = default;
Box Engine::box() const { std::lock_guard<std::mutex> l(mx); return bx; }
std::vector<Spot> Engine::path(double a, double b) const { return heat->path(a, b); }
std::vector<std::vector<Spot>> Engine::trail() const { return trails->lines(); }
double Engine::flipperLength() const { std::lock_guard<std::mutex> l(mx); return std::max(left.L, right.L); }
Box Engine::wholeBox() const { return heatOn ? heat->whole() : Box(); }
Box Engine::fieldBox() const { return heatOn ? heat->box() : Box(); }
void Engine::feedField(const uint8_t *px, int stride, double t, int gen) { heat->feed(px, stride, t, gen); }
double Engine::msField() const { return heat->ms; }
Stats Engine::stats() const { std::lock_guard<std::mutex> l(mx); return st; }
std::vector<Arm> Engine::arms() const { std::lock_guard<std::mutex> l(mx); return cur; }
void Engine::reset() { std::lock_guard<std::mutex> l(mx); Stats n; n.ready = st.ready; n.flippers = st.flippers; n.score = st.score; n.player = st.player; n.ball = st.ball; n.names = st.names; n.scores = st.scores; st = n; lit.t = -1e9; }
Box Engine::upCard() const { std::lock_guard<std::mutex> l(mx); auto i = cardAt.find(st.player); return playerKnown && screens > 1 && cardAt.size() > 1 && i != cardAt.end() ? i->second : Box(); }
void Engine::emit(const std::string &type, const std::string &side, double t, int player) { if (onEvent) onEvent({type, side, t, player}); }

void Engine::feedWide(const uint8_t *px, int stride, double t) {
	double t0 = nowMs(); size_t P = 544 * 960;
	std::fill(wide->in.begin(), wide->in.end(), 0.f);
	for (int y = 0; y < 540; y++) { const uint8_t *r = px + (size_t)y * stride; float *o = &wide->in[(size_t)y * 960]; for (int x = 0; x < 960; x++, r += 4) { o[x] = r[2] / 255.f; o[x + P] = r[1] / 255.f; o[x + 2 * P] = r[0] / 255.f; } }
	wide->run();
	std::vector<Hit> h; int W = wide->ow, H = wide->oh; const float *o = wide->out.data(); size_t N = (size_t)W * H;
	for (size_t i = 0; i < N; i++) if (o[i] > .08f) {
		double x = (i % W) * 4 + 2., y = (i / W) * 4 + 2.;
		h.push_back({o[i], {x * 2, y * 2}, {(x + o[i + N] * 40) * 2, (y + o[i + 2 * N] * 40) * 2}, wideN, t});
	}
	std::sort(h.begin(), h.end(), [](const Hit &a, const Hit &b) { return a.s > b.s; });
	if (h.size() > 20) h.resize(20);
	for (auto &q : h) hits.push_back(q);
	wideTimes.push_back({wideN, t});
	while (!hits.empty() && hits.front().t < t - 90) hits.pop_front();
	while (!wideTimes.empty() && wideTimes.front().second < t - 90) wideTimes.pop_front();
	if (have) teachFlippers(h, t);
	if (++wideN % 4 == 0) regroup(t);
	msWide += (nowMs() - t0 - msWide) * .1;
}

static std::vector<Arm> group(std::vector<Hit> A, double sure = .5) {
	std::sort(A.begin(), A.end(), [](const Hit &a, const Hit &b) { return a.s > b.s; });
	std::vector<char> used(A.size()); std::vector<Arm> out;
	struct Ex { double tight; int few; double swing; }; std::vector<Ex> ex;
	for (size_t j = 0; j < A.size(); j++) {
		if (used[j]) continue;
		std::vector<Hit> q; for (size_t i = j; i < A.size(); i++) if (!used[i] && dist(A[i].p, A[j].p) < 18) { used[i] = 1; q.push_back(A[i]); }
		if (q.size() < 8) continue;
		std::vector<double> X, Y, vx, vy, l, a; std::set<int> fr; double sc = 0;
		for (auto &z : q) { X.push_back(z.p.x); Y.push_back(z.p.y); vx.push_back(z.tip.x - z.p.x); vy.push_back(z.tip.y - z.p.y); l.push_back(std::hypot(vx.back(), vy.back())); fr.insert(z.f); sc += z.s; }
		double b = std::atan2(median(vy), median(vx));
		for (size_t i = 0; i < q.size(); i++) a.push_back(b + wrap(std::atan2(vy[i], vx[i]) - b));
		double a0 = median(a); for (double &z : a) z = a0 + wrap(z - a0);
		auto s = a; std::sort(s.begin(), s.end()); double c0 = s[2], c1 = s[s.size() - 3];     // a flip can be a handful of frames, so start from the extremes
		std::vector<double> A0, A1;
		for (int k = 0; k < 8; k++) { A0.clear(); A1.clear(); for (double z : a) (std::abs(z - c0) < std::abs(z - c1) ? A0 : A1).push_back(z); if (!A0.empty()) c0 = median(A0); if (!A1.empty()) c1 = median(A1); }
		int tight = 0; for (double z : a) tight += std::min(std::abs(z - c0), std::abs(z - c1)) < .22;
		Arm r; r.p = {median(X), median(Y)}; r.L = median(l); r.n = (int)fr.size(); r.score = sc / q.size();
		auto end = [&](double g) { return V2{r.p.x + r.L * std::cos(g), r.p.y + r.L * std::sin(g)}; };
		bool z = end(c0).y > end(c1).y; r.rest = z ? c0 : c1; r.up = z ? c1 : c0; r.low = end(r.rest); r.high = end(r.up);
		r.moves = std::abs(c1 - c0) > .3 && std::abs(c1 - c0) < 1.7 && std::min(A0.size(), A1.size()) >= 3 && (double)tight / q.size() > .7;
		out.push_back(r);
	}
	int top = 1; for (auto &r : out) top = std::max(top, r.n);
	std::vector<Arm> k;
	for (auto &r : out) if ((r.moves || (r.score > sure && r.n > .5 * top)) && r.n > .15 * top && r.n >= 15 && r.score > .15) k.push_back(r);
	// The same flipper can show up twice if the camera got nudged. Keep the one seen more often.
	std::sort(k.begin(), k.end(), [](const Arm &a, const Arm &b) { return a.n > b.n; }); std::vector<Arm> u;
	for (auto &r : k) { bool dup = false; for (auto &q : u) dup |= dist(r.p, q.p) < .45 * std::max(r.L, q.L) && std::cos(r.rest - q.rest) > .5; if (!dup) u.push_back(r); }
	return u;
}
static bool facing(const std::vector<Arm> &A, Arm &l, Arm &r) {
	bool ok = false; double best = 0;
	for (auto &p : A) for (auto &q : A)
		if (p.p.x < q.p.x && p.low.x > p.p.x && q.low.x < q.p.x && std::abs(p.p.y - q.p.y) < 1.2 * std::max(p.L, q.L) && p.low.x < q.low.x + .3 * q.L)
			if (!ok || p.p.y + q.p.y > best) { ok = true; best = p.p.y + q.p.y; l = p; r = q; }
	return ok;
}

// Before anyone has flipped, one flipper can be clear and the other just short of that. Take both if they mirror each other.
static std::vector<Arm> stillPair(const std::vector<Hit> &h) {
	auto A = group(h, .33); Arm l, r; if (!facing(A, l, r)) return {};
	double L = std::max(l.L, r.L), S = std::min(l.L, r.L), gap = r.p.x - l.p.x;
	bool ok = std::max(l.score, r.score) > .5 && S > .75 * L && std::abs(l.p.y - r.p.y) < .3 * L && gap > 2 * L && gap < 5 * L
		&& std::abs(wrap(l.rest - (3.14159265 - r.rest))) < .3 && l.low.y > l.p.y && r.low.y > r.p.y;
	if (!ok) return {};
	A.erase(std::remove_if(A.begin(), A.end(), [&](const Arm &a) { return !a.moves && a.score <= .5 && dist(a.p, l.p) > 1 && dist(a.p, r.p) > 1; }), A.end());
	return A;
}

void Engine::regroup(double t) {
	auto seenNear = [&](V2 p, double since) { std::set<int> f; for (auto &h : hits) if (h.t > since && dist(h.p, p) < 18 && h.s > .2) f.insert(h.f); return (int)f.size(); };
	if (have && std::min(seenNear(left.p, t - 2.1), seenNear(right.p, t - 2.1)) >= 4) flippersAt = lastSeen = t;
	std::vector<Hit> use(hits.begin(), hits.end());
	bool moved = have && t - lastSeen > 6;
	if (moved) { use.clear(); for (auto &h : hits) if (h.t > lastSeen + 1) use.push_back(h); }   // camera or game changed: only trust what came after
	auto A = group(use); Arm l, r;
	if (!facing(A, l, r)) { if (have && !moved) return; A = stillPair(use); if (!facing(A, l, r)) return; }
	double L = std::max(l.L, r.L);
	// A second camera can show the same flippers next to the playfield. Nothing on the playfield is this far outside the main pair.
	A.erase(std::remove_if(A.begin(), A.end(), [&](const Arm &a) { return a.p.x < l.p.x - 3 * L || a.p.x > r.p.x + 3 * L; }), A.end());
	if (have && !moved && (dist(l.p, left.p) > 24 || dist(r.p, right.p) > 24)) {
		// A different pair scores better although the old one is still in view, e.g. it was an upper pair. Need real evidence for that.
		if (std::min(l.n, r.n) < 24) return;
	}
	double x0 = 1e9, x1 = -1e9; for (auto &a : A) if (std::abs(a.p.y - l.p.y) < 2 * L) { x0 = std::min(x0, a.p.x); x1 = std::max(x1, a.p.x); }
	Box b; b.x = (int)std::max(0., x0 - 1.9 * L); b.y = (int)std::max(0., std::min(l.p.y, r.p.y) - 5 * L);
	b.w = (int)std::min(1920., x1 + 1.9 * L) - b.x; b.h = (int)std::min(1080., std::max(l.low.y, r.low.y) + 1.8 * L) - b.y;
	double s = 58 / L; b.outW = std::max(2, (int)std::lround(b.w * s / 32)) * 32; b.outH = std::max(2, (int)std::lround(b.h * s / 32)) * 32;
	bool same = have && !moved && dist(l.p, left.p) <= 24 && dist(r.p, right.p) <= 24 && std::abs(b.x - bx.x) < .5 * L && std::abs(b.x + b.w - bx.x - bx.w) < .5 * L;
	if (same) b = bx;
	else {
		if (moved) for (size_t i = 0; i < hits.size();) if (hits[i].t <= lastSeen + 1) hits.erase(hits.begin() + i); else i++;
		b.gen = bx.gen + 1;
		if (!ball || ball->w != b.outW || ball->h != b.outH) ball = std::make_unique<Net>(dir + L"\\ball.onnx", 5, b.outH, b.outW, gpu);
		tracks.clear(); live.clear(); grays.clear(); watch.clear(); if (moved) pending.clear();
		flippersAt = lastSeen = t; heat->aim(l, r, A, (int)(b.y + .5 * L), have && (dist(l.p, left.p) > 24 || dist(r.p, right.p) > 24));
	}
	{
		std::lock_guard<std::mutex> g(mx);
		left = l; right = r; cur = A; bx = b; st.ready = true; st.flippers = (int)A.size(); have = true;
	}
	double sx = (double)b.outW / b.w, sy = (double)b.outH / b.h;
	for (size_t i = 0; i < A.size(); i++) {
		auto &a = A[i]; if (!a.moves) continue;
		bool known = false; for (auto &w : watch) known |= dist(w->a.p, a.p) < 24 && std::abs(wrap(w->a.up - a.up)) < .25 && std::abs(wrap(w->a.rest - a.rest)) < .25;
		if (known) continue;
		watch.erase(std::remove_if(watch.begin(), watch.end(), [&](auto &w) { return dist(w->a.p, a.p) < 24; }), watch.end());
		auto w = std::make_unique<Watch>(); w->a = a; w->side = a.low.x < a.p.x; static int ids = 0; w->id = ++ids;
		double m = .12 * a.L, ax = std::min({a.p.x, a.low.x, a.high.x}) - m, bx_ = std::max({a.p.x, a.low.x, a.high.x}) + m, ay = std::min({a.p.y, a.low.y, a.high.y}) - m, by = std::max({a.p.y, a.low.y, a.high.y}) + m;
		w->x0 = (int)((ax - b.x) * sx); w->y0 = (int)((ay - b.y) * sy); w->w = (int)((bx_ - ax) * sx); w->h = (int)((by - ay) * sy);
		if (w->x0 + w->w < 4 || w->y0 + w->h < 4 || w->y0 > b.outH - 4 || w->x0 > b.outW - 4 || w->y0 < -4) continue;      // outside the region we read
		watch.push_back(std::move(w));
	}
	if (!same) emit("ready", std::to_string(A.size()), t);
}

void Engine::teachFlippers(const std::vector<Hit> &h, double t) {
	if (grays.empty() || std::abs(grays.back().t - t) > .02) return;
	for (auto &w : watch) {
		const Hit *z = nullptr; for (auto &q : h) if (q.s > .25 && dist(q.p, w->a.p) < 18) { z = &q; break; }
		if (!z) continue;
		double a = std::atan2(z->tip.y - z->p.y, z->tip.x - z->p.x); bool u = std::abs(wrap(a - w->a.up)) < .2, d = std::abs(wrap(a - w->a.rest)) < .2;
		if (u == d) continue;
		auto p = w->cut(grays.back().g, bx.outW, bx.outH); auto &ref = u ? w->up : w->rest; int &n = u ? w->nUp : w->nRest;
		if (ref.empty()) ref = p; float k = 1.f / std::min(++n, u ? 12 : 40);
		for (size_t i = 0; i < p.size(); i++) ref[i] += (p[i] - ref[i]) * k;
		if (!w->ready && w->nUp >= 3 && w->nRest >= 3) {
			w->ready = true;
			for (auto &q : w->hist) if (w->step(q.second)) flip(w->side, q.first);
			w->hist.clear();
		}
	}
}
void Engine::readFlippers(const std::vector<float> &g, double t) {
	for (auto &w : watch) {
		auto p = w->cut(g, bx.outW, bx.outH);
		if (!w->ready) { w->hist.push_back({t, std::move(p)}); if (w->hist.size() > 3600) w->hist.pop_front(); continue; }
		if (w->step(p)) flip(w->side, t);
	}
}
void Engine::flip(int side, double t) {
	std::unique_lock<std::mutex> lk(mx); auto &r = recent[side];                                                      // replayed flips arrive out of order, so compare with all of them
	for (double q : r) if (std::abs(t - q) < .1) return;                         // two flippers on one button count once
	r.push_back(t); while (r.size() > 400) r.pop_front();
	{ st.each([&](Tally &a) { (side ? a.flipsR : a.flipsL)++; }); }
	lk.unlock(); state.flip(t); nudge.flip(t);
	emit("flip", side ? "right" : "left", t);
}

void Engine::feedCrop(const uint8_t *px, int stride, double t, int gen) {
	if (!have || gen != bx.gen) return;
	double t0 = nowMs(); int W = bx.outW, H = bx.outH; size_t P = (size_t)W * H; auto &in = ball->in;
	Gray g{t, std::vector<float>(P)};
	for (int y = 0; y < H; y++) { const uint8_t *r = px + (size_t)y * stride; size_t i = (size_t)y * W; for (int x = 0; x < W; x++, r += 4, i++) { float R = r[2] / 255.f, G = r[1] / 255.f, B = r[0] / 255.f; in[i] = R; in[i + P] = G; in[i + 2 * P] = B; g.g[i] = .299f * R + .587f * G + .114f * B; } }
	grays.push_back(std::move(g)); while (grays.size() > 2 && grays[1].t < t - .09) grays.pop_front();
	auto pick = [&](double w) { size_t b = 0; for (size_t i = 0; i < grays.size(); i++) if (std::abs(grays[i].t - w) < std::abs(grays[b].t - w)) b = i; return grays[b].g.data(); };
	std::copy_n(pick(t - 2 / 60.), P, &in[3 * P]); std::copy_n(pick(t - 4 / 60.), P, &in[4 * P]);
	ball->run();
	std::vector<Pt> d; double sx = (double)bx.w / W, sy = (double)bx.h / H, f = t * 60; const float *o = ball->out.data();
	std::vector<Pt> weak;
	for (int i = 0; i < ball->ow * ball->oh; i++) if (o[i] > .15f) (o[i] > .3f ? d : weak).push_back({f, ((i % ball->ow) * 4 + 2.) * sx + bx.x, ((i / ball->ow) * 4 + 2.) * sy + bx.y, o[i], cropN});
	readFlippers(grays.back().g, t);
	{ if (gen != lightGen) nudge.reset(); double n0 = nowMs(); nudge.feed(grays.back().g.data(), W, H, std::max(left.L, right.L) / sx, t); msNudge += (nowMs() - n0 - msNudge) * .05; }
	{
		if (gen != lightGen) { light.reset(); tint.reset(); lightGen = gen; }
		double cx = ((left.p.x + right.p.x) / 2 - bx.x) / sx, cy = ((left.p.y + right.p.y) / 2 - bx.y) / sy, l = std::max(left.L, right.L) / sx;
		light.feed([&](int x, int y) { size_t i = (size_t)y * W + x; return std::max({in[i], in[i + P], in[i + 2 * P]}); }, W, H, cx, cy, l, t);
		// In an overexposed picture the lamp is as bright off as on, only its color changes. Short color flickers are common, so wait a second
		tint.feed([&](int x, int y) { size_t i = (size_t)y * W + x; return std::max({in[i], in[i + P], in[i + 2 * P]}) - std::min({in[i], in[i + P], in[i + 2 * P]}); }, W, H, cx, cy, l, t);
		bool a = light.flashing(), b = tint.flashing() && tint.last - tint.since >= 1, was = lightOn; lightOn = a || b;
		if (lightOn) state.saveLight(std::max(a ? light.last : -1e9, b ? tint.last : -1e9));
		if (lightOn != was) emit("save light", was ? "off" : "on", t);
	}
	link(d, f); extend(weak, f); trails->note(live, f, std::max(left.L, right.L), false); cropN++; if (inPlay(f)) { ballSeen = t; state.ball(t); } if (!live.empty() && live[0]->q.size() > 5) ballMaybe = t;
	if (cropN % 6 == 0) { judge(f, false); state.tick(t); }
	if (cropN % 12 == 0 && heatOn) {                                           // a returned ball shows up here before it's back at the flippers
		double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9; int n = 0;
		for (auto &s : path(t - .5, t)) if (!s.low) { n++; x0 = std::min(x0, s.x); x1 = std::max(x1, s.x); y0 = std::min(y0, s.y); y1 = std::max(y1, s.y); }
		if (n > 2 && std::hypot(x1 - x0, y1 - y0) > std::max(left.L, right.L)) state.ball(t);
	}
	msCrop += (nowMs() - t0 - msCrop) * .05;
}

void Engine::link(std::vector<Pt> &d, double f) {
	linkHits(live, tracks, d, f, std::max(left.L, right.L), .4, 3);
	tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [&](auto &t) { return t->q.back().f < f - 1200; }), tracks.end());
}
// The ball often dims for a few frames, e.g. right as it leaves under the apron. Weak hits can continue a path, but never start one.
void Engine::extend(const std::vector<Pt> &weak, double f) {
	double L = std::max(left.L, right.L);
	for (auto &t : live) {
		auto &q = t->q; if (q.size() < 5 || q.back().f >= f) continue;
		int run = 0; for (size_t i = q.size(); i-- && q[i].s <= .3;) run++;
		if (run >= 4) continue;
		const Pt &a = q.back(), &b = q[q.size() - 3]; double gp = f - a.f, dt = std::max(1., a.f - b.f), vx = (a.x - b.x) / dt, vy = (a.y - b.y) / dt, lim = .25 * L; const Pt *k = nullptr;
		for (auto &w : weak) { double r = std::hypot(w.x - a.x - vx * gp, w.y - a.y - vy * gp); if (r < lim) { lim = r; k = &w; } }
		if (k) q.push_back(*k);
	}
}
void linkHits(std::vector<std::shared_ptr<Track>> &live, std::vector<std::shared_ptr<Track>> &tracks, const std::vector<Pt> &d, double f, double L, double reach, size_t back) {
	std::vector<char> used(d.size());
	live.erase(std::remove_if(live.begin(), live.end(), [&](auto &t) { return f - t->q.back().f > 10.5; }), live.end());
	std::stable_sort(live.begin(), live.end(), [](auto &a, auto &b) { return a->q.size() > b->q.size(); });
	for (auto &t : live) {
		auto &q = t->q; const Pt &a = q.back(), &b = q.size() >= back ? q[q.size() - back] : q[0]; double gp = f - a.f, dt = std::max(1., a.f - b.f), vx = (a.x - b.x) / dt, vy = (a.y - b.y) / dt, lim = reach * L + .5 * std::hypot(vx, vy) * gp; int k = -1;
		for (size_t u = 0; u < d.size(); u++) { double r = std::hypot(d[u].x - a.x - vx * gp, d[u].y - a.y - vy * gp); if (!used[u] && r < lim) { lim = r; k = (int)u; } }
		if (k >= 0) { used[k] = 1; q.push_back(d[k]); }
	}
	for (size_t u = 0; u < d.size(); u++) if (!used[u]) { auto t = std::make_shared<Track>(); t->q.push_back(d[u]); live.push_back(t); tracks.push_back(t); }
}
static bool solid(const Track &t, double L) {
	if (t.q.size() < 5) return false; double a = 1e9, b = -1e9, c = 1e9, d = -1e9;
	for (auto &q : t.q) { a = std::min(a, q.x); b = std::max(b, q.x); c = std::min(c, q.y); d = std::max(d, q.y); }
	return std::hypot(b - a, d - c) > .8 * L;
}

// Is there a ball in view right now? Lamps and reflections get hits too, but they never move. A ball held on a flipper doesn't
// either, so a still track counts if a moving one ended there in the 2 seconds before.
bool Engine::inPlay(double f) {
	double L = std::max(left.L, right.L); bool any = false;
	for (auto &t : live) {
		auto &q = t->q; if (q.size() < 6) continue;
		if (!t->ball) t->ball = solid(*t, L);
		if (!t->ball && f - q[0].f >= 12 && f - q[0].f < 30) for (auto &o : tracks) {          // 12 frames in, a ball that only rolled past has moved on
			const Pt &e = o->q.back(); if (o->ball && o != t && e.f <= q[0].f + 10 && e.f >= q[0].f - 120 && std::hypot(e.x - q[0].x, e.y - q[0].y) < .5 * L) { t->ball = true; break; }
		}
		any |= t->ball;
	}
	return any;
}

// The lower flippers as a left-to-right barrier. Another flipper joins in if its tip is next to the outermost pivot so far.
void Engine::chain(std::vector<Arm> &l, std::vector<Arm> &r) const {
	double L = std::max(left.L, right.L); l = {left}; r = {right};
	for (auto &a : cur) {
		if (a.low.x > a.p.x && a.p.x < l[0].p.x - .3 * L && dist(a.low, l[0].p) < 1.1 * L) l.insert(l.begin(), a);
		if (a.low.x < a.p.x && a.p.x > r.back().p.x + .3 * L && dist(a.low, r.back().p) < 1.1 * L) r.push_back(a);
	}
}
// Did this track end in a drain, going by its path alone? Decides by how the ball got past the flippers, not where it ended up.
bool Engine::passes(const Track &t, std::string &side) const {
	std::vector<Arm> lf, rf; chain(lf, rf); double L = std::max(left.L, right.L), m = .2 * L, tipy = std::max(lf.back().low.y, rf[0].low.y); auto &q = t.q; const Pt &e = q.back(); V2 o0 = lf[0].p, o1 = rf.back().p;
	double top = 1e9; for (auto &z : q) top = std::min(top, z.y);
	if (!(o0.x - 1.6 * L < e.x && e.x < o1.x + 1.6 * L) || e.y < top + .5 * L) return false;
	size_t k0 = q.size(); double sc = 0; while (k0 && q[k0 - 1].f > e.f - 40) sc += q[--k0].s;
	double n = (double)(q.size() - k0); if (sc / n * n / (e.idx - q[k0].idx + 1) < .28) return false;             // weak or patchy: lamps and reflections
	std::vector<V2> v; for (auto &a : lf) { v.push_back(a.p); v.push_back(a.low); } for (auto &a : rf) { v.push_back(a.low); v.push_back(a.p); }
	std::stable_sort(v.begin(), v.end(), [](V2 a, V2 b) { return a.x < b.x; });
	auto depth = [&](const Pt &z) { if (z.x <= v[0].x) return z.y - v[0].y; if (z.x >= v.back().x) return z.y - v.back().y; size_t i = 1; while (v[i].x < z.x) i++; double w = v[i].x - v[i - 1].x; return z.y - (w > 1e-9 ? v[i - 1].y + (v[i].y - v[i - 1].y) * (z.x - v[i - 1].x) / w : v[i].y); };
	side.clear();
	for (size_t i = q.size() - 1; i > 0 && side.empty(); i--) {
		double a = depth(q[i - 1]), b = depth(q[i]); if (!(a <= 0 && b > 0)) continue;
		double x = q[i - 1].x + (q[i].x - q[i - 1].x) * -a / (b - a + 1e-9); side = "unknown";
		if (x < o0.x + m * .5) side = "left outlane"; else if (x > o1.x - m * .5) side = "right outlane"; else if (lf.back().low.x - 1.5 * m < x && x < rf[0].low.x + 1.5 * m) side = "center";
		else {
			for (size_t j = 0; j + 1 < lf.size(); j++) if (std::min(lf[j].low.x, lf[j + 1].p.x) - 2 * m < x && x < std::max(lf[j].low.x, lf[j + 1].p.x) + 2 * m) side = "between left flippers";
			for (size_t j = 0; j + 1 < rf.size(); j++) if (std::min(rf[j].p.x, rf[j + 1].low.x) - 2 * m < x && x < std::max(rf[j].p.x, rf[j + 1].low.x) + 2 * m) side = "between right flippers";
		}
	}
	if (!side.empty() && side.find("outlane") == std::string::npos) return e.y >= tipy + .08 * L;                 // has to come out below the tips, a held ball doesn't
	if (depth(e) < .1 * L) return false;                                                                         // an inlane ball stops on the flipper, an outlane ball ends up under it
	int i = 0, j = 0; for (auto &z : q) { i += z.x < o0.x - .1 * L && z.y > o0.y - 1.2 * L; j += z.x > o1.x + .1 * L && z.y > o1.y - 1.2 * L; }
	if (e.y <= (e.x < (o0.x + o1.x) / 2 ? o0.y : o1.y) - .15 * L || (!i && !j)) return false;
	side = i > j ? "left outlane" : "right outlane"; return true;
}
bool Engine::visible(double t) const {
	int n = 0; for (auto &w : wideTimes) n += w.second > t - 1 && w.second < t + .5;
	if (!n) return false;
	for (const Arm *a : {&left, &right}) {
		std::vector<double> b; for (auto &h : hits) if (dist(h.p, a->p) < 24) b.push_back(h.s);
		double m = .4 * median(b); std::set<int> f; for (auto &h : hits) if (h.t > t - 1 && h.t < t + .5 && h.s > m && dist(h.p, a->p) < 24) f.insert(h.f);
		if (f.size() < .6 * n) return false;
	}
	return true;
}
void Engine::judge(double f, bool end) {
	const double Q = 240; double L = std::max(left.L, right.L); std::vector<Arm> lf, rf; chain(lf, rf); double tipy = std::max(lf.back().low.y, rf[0].low.y);
	std::vector<std::shared_ptr<Track>> done; for (auto &t : tracks) if (!t->judged && f - t->q.back().f >= Q) done.push_back(t);
	std::sort(done.begin(), done.end(), [](auto &a, auto &b) { return a->q.back().f < b->q.back().f; });
	for (auto &t : done) {
		t->judged = true; heat->add(*t, 1); std::string side; double e = t->q.back().f;
		if (!solid(*t, L) || !passes(*t, side)) continue;
		bool again = false;                                                                                  // a ball still in play above the flippers means it isn't over
		for (auto &o : tracks) if (solid(*o, L)) for (auto &z : o->q) again |= z.f > e + 6 && z.f < e + Q && z.y < tipy - .3 * L;
		if (again || !visible(e / 60)) continue;
		if (!pending.empty() && e - pending.back().f < Q) pending.pop_back();
		pending.push_back({e, side});
	}
	// Report once nothing newer can replace it
	while (!pending.empty()) {
		auto c = pending.front(); std::string s; bool wait = false;
		if (!end) for (auto &t : tracks) wait |= !t->judged && t->q.back().f > c.f && t->q.back().f < c.f + Q && solid(*t, L) && passes(*t, s);
		if (wait) break;
		pending.pop_front();
		bool saved = false; { std::lock_guard<std::mutex> l(mx); for (double q : saves) saved |= q > c.f / 60 - 3 && q < c.f / 60 + 6; }              // the game's own screen says it gave the ball back
		bool back = !saved && state.saves(c.f / 60, f / 60);
		{
			std::lock_guard<std::mutex> l(mx); if (back) { lit.t = c.f / 60; lit.side = c.side; lit.player = st.player; }
			if (saved || back) st.each([](Tally &a) { a.saves++; });
			else { st.each([&](Tally &a) { a.drains[c.side]++; }); st.lastDrain = c.side; drainTimes.push_back(c.f / 60); if (drainTimes.size() > 50) drainTimes.pop_front(); }
		}
		emit(saved || back ? "saved" : "drain", c.side, c.f / 60, stats().player);
		if (saved) state.saved(c.f / 60); else state.drain(c.f / 60, f / 60, false);
		if (back) ended = true;                                                  // the score reader still has to look for a new player, in case the light was wrong
		else if (!saved) { int p, b; { std::lock_guard<std::mutex> l(mx); p = st.player; b = st.ball; } heat->drain(c.f / 60, c.side, p, b); ended = true; if (!screenKnown) { endAt = c.f / 60; newBall(c.f / 60); } }
	}
}
// The light was on when this ball drained, but the display says the ball is over after all. So it was a drain.
void Engine::unsave(double t) {
	std::string side; int p, b;
	{
		std::lock_guard<std::mutex> l(mx); if (lit.t != t) return; lit.t = -1e9; side = lit.side; p = lit.player; b = st.ball;
		auto fix = [&](Tally &a) { if (a.saves > 0) a.saves--; a.drains[side]++; };
		fix(st.players[p]); fix(st.game); fix(st.all); if (endAt < t) fix(st.ballT);
		st.lastDrain = side; drainTimes.push_back(t); if (drainTimes.size() > 50) drainTimes.pop_front();
	}
	emit("drain", side, t, p); heat->drain(t, side, p, b); if (!screenKnown && endAt < t) { endAt = t; newBall(t); }
}
// The next ball starts: flips after `since` already belong to it
void Engine::newBall(double since) {
	std::lock_guard<std::mutex> l(mx); heat->ballEnd(since, st.player, st.ball); int f[2] = {0, 0}; for (int i = 0; i < 2; i++) for (double q : recent[i]) f[i] += q > since + .5;
	int was = st.ballT.flipsL + st.ballT.flipsR; f[0] = std::min(f[0], st.ballT.flipsL); f[1] = std::min(f[1], st.ballT.flipsR);
	if (was - f[0] - f[1] > 0) st.lastBallFlips = was - f[0] - f[1];
	int k = 0; for (double q : nudgeTimes) k += q > since + .5; k = std::min(k, st.ballT.nudges);
	st.ballT = Tally(); st.ballT.flipsL = f[0]; st.ballT.flipsR = f[1]; st.ballT.nudges = k;
}

// Whole screen, 1920x1080, about twice a second. Safe to call from another thread than the other feeds.
void Engine::feedScreen(const uint8_t *px, int stride, double t) {
	if (!reader) { reader = std::make_unique<TextReader>(dir, gpu); board = std::make_unique<Board>(); cards = std::make_unique<Cards>(); }
	Box pf = box(); auto x = reader->read(px, stride, pf.w ? pf.x : 0, pf.w ? pf.x + pf.w : 0); msText = reader->ms; std::lock_guard<std::recursive_mutex> g(smx);
	board->onPoints = [&](long long p, double) { std::lock_guard<std::mutex> l(mx); st.score = board->score; if (t - ballMaybe >= 5) return;
		ballSeen = std::max((double)ballSeen, t); st.each([&](Tally &a) { a.points += p; }); };      // the score went up, so there's a ball in play even if we can't see it
	board->onEvent = [&](const std::string &w, double at) {
		if (w == "savetext") { state.saveText(at); return; }
		// Reading the player or ball number for the first time isn't a change, it only means we couldn't read it before
		bool sign = w == "bonus" || w == "next" || w == "newgame";
		if (w == "player") sign = shownPlayer && board->player != shownPlayer;
		if (w == "ball") sign = shownBall && board->ball != shownBall;
		if (board->player) shownPlayer = board->player;
		if (board->ball) shownBall = board->ball;
		if (sign) { state.display(at); bool wait; { std::lock_guard<std::mutex> l(mx); wait = lit.t > at - 12; } if (wait) state.tick(at); }      // settle that ball before its stats could go to the next player
		if (w == "saved") { std::lock_guard<std::mutex> l(mx); saves.push_back(at); if (saves.size() > 20) saves.pop_front(); return; }
		if (w == "bonus") { screenKnown = true; board->ball = 0; bonusAt = at; endAt = at; newBall(at); std::lock_guard<std::mutex> l(mx); auto i = ballOf.find(st.player); if (i != ballOf.end() && i->second < 5) st.ball = ++i->second; }
		else if (w == "ball") {
			bool changed; { std::lock_guard<std::mutex> l(mx); changed = st.ball != board->ball; st.ball = ballOf[st.player] = board->ball; }
			screenKnown = true; if (changed && at - endAt > 15) { endAt = at; newBall(at - 2); }
		} else if (w == "player" || w == "next") {
			bool next = w == "next"; if (next && at - endAt > 15) { endAt = at; newBall(at); }
			if (board->turned && at - endAt > 60) { endAt = at; newBall(at - 2); }                     // we missed the end of the last ball
			std::lock_guard<std::mutex> l(mx); int was = st.player, now = board->player;
			if (was != now) {
				if ((board->turned || next) && playerKnown) { st.players[was].add(st.ballT, -1); st.players[now].add(st.ballT); }       // a turn shows a few scores late, so this ball's stats went to the last player
				else { Tally q = st.players[was]; st.players.erase(was); st.players[now].add(q); auto i = ballOf.find(was); if (i != ballOf.end()) { ballOf[now] = i->second; ballOf.erase(was); } }
			}
			playerKnown = true; st.player = now; board->ball = 0;                                         // read the ball number again
			auto i = ballOf.find(now); if (i == ballOf.end() && freshGame) i = ballOf.insert({now, 1}).first; st.ball = i == ballOf.end() ? 0 : i->second;
		} else if (w == "newgame") {
			if (at - endAt > 60) { endAt = at; newBall(at - 5); }
			std::lock_guard<std::mutex> l(mx); st.game = st.ballT; st.players.clear(); st.scores.clear(); st.players[st.player] = st.ballT; ballOf.clear(); ballOf[st.player] = 1; st.ball = 1; freshGame = true; board->ball = 0;
		}
		if (w == "lower" || w == "next") { if (w == "next") emit("player", std::to_string(board->player), at); return; }
		emit(w, w == "ball" ? std::to_string(board->ball) : w == "player" ? std::to_string(board->player) : "", at);
	};
	Box b = box(); double L = b.w ? std::max(left.L, right.L) : 0; board->feed(x, t, b.x, b.x + b.w, b.w ? b.y - 20 * L : 1e9, ended.exchange(false));
	cards->feed(x, px, stride, t, b.w ? b.x : 1e9, b.x + b.w);
	{ std::lock_guard<std::mutex> l(mx); screens = board->count; cardAt.clear(); st.names.clear(); for (auto &i : cards->players) { auto &c = i.second; Box q; q.x = (int)c.x; q.y = (int)c.y; q.w = (int)c.w; q.h = (int)c.h; cardAt[i.first] = q; if (!c.name.empty() && screens > 1) st.names[i.first] = c.name; } if (playerKnown && board->score >= 0) st.scores[st.player] = board->score; }
	{ std::lock_guard<std::mutex> l(mx); st.score = board->score; if (lastScreen > 0 && t > lastScreen && t - lastScreen < 3 && playing(t)) st.each([&](Tally &a) { a.play += t - lastScreen; }); }
	if (readyAt < 0 && box().w) readyAt = t;                                 // a drain from before we could see the flippers isn't ours to count
	lastScreen = t;
	// A bonus screen with no drain just before it means we missed the drain. Count it, but don't guess which way it went.
	if (bonusAt > 0 && t - bonusAt > 8) {
		bool seen = false; { std::lock_guard<std::mutex> l(mx); for (double q : drainTimes) seen |= q > bonusAt - 14 && q < bonusAt + 3; seen |= readyAt < 0 || bonusAt < readyAt + 15; if (!seen) { auto me = st.ballT; st.each([](Tally &a) { a.drains["unknown"]++; }); st.ballT = me; st.lastDrain = "unknown"; } }
		if (!seen) { auto s = stats(); heat->drain(bonusAt, "unknown", s.player, s.ball); emit("drain", "unknown", bonusAt, s.player); state.drain(bonusAt, t, true); } bonusAt = -1;
	}
	if (!heatOn) return;
	if (t - flippersAt < 2) heat->screen(px, stride, t);
	auto j = heat->take(t); if (!j.empty() && onHeat) onHeat(j);
}
bool Engine::playing(double t) const { return t - ballSeen < 5; }
void Engine::finish() { if (have && !grays.empty()) judge(grays.back().t * 60, true); if (heatOn) { auto j = heat->take(grays.empty() ? 0 : grays.back().t); if (!j.empty() && onHeat) onHeat(j); } }
}

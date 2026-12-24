#define NOMINMAX
#include <windows.h>
#include <obs-module.h>
#include "playback.h"
#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <map>
#include <thread>
namespace pv {
static const double SLOW = .5, SLOWER = .3, OUTRO = 1.7, WIPE = .35;
static double ease(double x) { x = std::clamp(x, 0., 1.); return x * x * (3 - 2 * x); }

// ---- What plays now, the same for every replay source ----
static std::mutex now_; static std::shared_ptr<Replay> cur; static uint64_t began = 0;
static double slowFrom(const Replay &r) { return std::max(r.from, r.end - .45); }
static double action(const Replay &r) { double m = slowFrom(r); return (m - r.from) / SLOW + (r.stop - m) / SLOWER; }
static double length(const Replay &r) { return WIPE + action(r) + OUTRO + WIPE; }
static std::shared_ptr<Replay> playing(double &t) { std::lock_guard<std::mutex> l(now_); if (!cur) return nullptr; if (!began) began = obs_get_video_frame_time(); t = (obs_get_video_frame_time() - began) / 1e9; if (t < 0) t = 0; if (t > length(*cur)) cur.reset(); return cur; }
void playReplay(std::shared_ptr<Replay> r) { std::lock_guard<std::mutex> l(now_); cur = std::move(r); began = cur ? obs_get_video_frame_time() : 0; }
static Look nextLook; void setReplayLook(const Look &l) { std::lock_guard<std::mutex> g(now_); nextLook = l; }
bool replayPlaying() { double t; return !!playing(t); }

struct Source {
	std::thread th; std::mutex mx; std::condition_variable cv; bool stop = false; std::shared_ptr<Replay> r; int want = 0; std::map<int, std::vector<uint8_t>> ready;   // pictures unpacked a little ahead
	gs_texture_t *tex = nullptr; int tw = 0, th_ = 0, shown = -1; gs_texrender_t *pane = nullptr, *all = nullptr; obs_source_t *text[4] = {}; std::shared_ptr<Replay> texts; Look look;      // the look stays the same during a replay
};
static void unpacker(Source *s) {
	SetThreadDescription(GetCurrentThread(), L"pinball-vision replay"); Jpeg c; std::unique_lock<std::mutex> l(s->mx);
	for (;;) {
		int i = -1; if (s->r) for (int k = s->want; k < std::min(s->want + 5, (int)s->r->frames.size()); k++) if (!s->ready.count(k)) { i = k; break; }
		if (s->stop) return; if (i < 0) { s->cv.wait(l); continue; }
		auto r = s->r; l.unlock(); std::vector<uint8_t> b; if (!c.unpack(r->frames[i].jpg, r->w, r->h, b)) b.clear(); l.lock(); if (s->r == r) s->ready[i] = std::move(b);
	}
}
static void setText(obs_source_t *&t, const std::string &s, int size, uint32_t color, const std::string &font) {
	obs_data_t *d = obs_data_create(), *f = obs_data_create(); obs_data_set_string(f, "face", font.empty() ? "Bahnschrift" : font.c_str()); obs_data_set_int(f, "size", size); obs_data_set_string(f, "style", "Regular"); obs_data_set_int(f, "flags", OBS_FONT_BOLD);
	obs_data_set_obj(d, "font", f); obs_data_set_string(d, "text", s.c_str()); obs_data_set_int(d, "color", color); if (t) obs_source_update(t, d); else t = obs_source_create_private(obs_get_latest_input_type_id("text_gdiplus"), "pinball replay text", d); obs_data_release(f); obs_data_release(d);
}
static void rect(float x, float y, float w, float h, uint32_t rgba) {
	gs_effect_t *e = obs_get_base_effect(OBS_EFFECT_SOLID); vec4 c; vec4_from_rgba(&c, rgba); gs_effect_set_vec4(gs_effect_get_param_by_name(e, "color"), &c);
	gs_matrix_push(); gs_matrix_translate3f(x, y, 0); while (gs_effect_loop(e, "Solid")) gs_draw_sprite(nullptr, 0, (uint32_t)w, (uint32_t)h); gs_matrix_pop();
}
static uint32_t mix(uint32_t a, uint32_t b, double k) { uint32_t o = 0xff000000; for (int i = 0; i < 24; i += 8) o |= (uint32_t)std::lround((a >> i & 255) * k + (b >> i & 255) * (1 - k)) << i; return o; }
static uint32_t rgba(double r, double g, double b, double a) { auto q = [](double v) { return (uint32_t)std::lround(std::clamp(v, 0., 1.) * 255); }; return q(a) << 24 | q(b) << 16 | q(g) << 8 | q(r); }
// A line with soft edges. col gives the color at each point, the edges fade to nothing
struct Bead { V2 p; double half; double r, g, b, a; };
static void ribbon(const std::vector<Bead> &v) {
	if (v.size() < 2) return; gs_effect_t *e = obs_get_base_effect(OBS_EFFECT_SOLID); vec4 one; vec4_set(&one, 1, 1, 1, 1); gs_effect_set_vec4(gs_effect_get_param_by_name(e, "color"), &one);
	while (gs_effect_loop(e, "SolidColored")) for (int side = -1; side < 2; side += 2) {
		gs_render_start(true); V2 n{0, 1};
		for (size_t i = 0; i < v.size(); i++) { V2 a = v[i > 1 ? i - 2 : 0].p, b = v[std::min(i + 2, v.size() - 1)].p; double d = std::hypot(b.x - a.x, b.y - a.y); if (d > .01) n = {-(b.y - a.y) / d, (b.x - a.x) / d};
			auto &q = v[i]; gs_color(rgba(q.r, q.g, q.b, q.a)); gs_vertex2f((float)q.p.x, (float)q.p.y); gs_color(rgba(q.r, q.g, q.b, 0)); gs_vertex2f((float)(q.p.x + n.x * q.half * side), (float)(q.p.y + n.y * q.half * side)); }
		gs_render_stop(GS_TRISTRIP);
	}
}
// ---- The live trail ----
// A ball that was lost for a moment comes back as a new line. Puts those together
static std::vector<std::vector<Spot>> joined(std::vector<std::vector<Spot>> in, double L) {
	std::vector<std::vector<Spot>> o; in.erase(std::remove_if(in.begin(), in.end(), [](auto &s) { return s.size() < 2; }), in.end());
	std::sort(in.begin(), in.end(), [](auto &a, auto &b) { return a[0].t < b[0].t; });
	for (auto &s : in) {
		bool done = false;
		for (auto &p : o) { double gap = s[0].t - p.back().t, d = std::hypot(s[0].x - p.back().x, s[0].y - p.back().y); if (gap > 0 && gap <= .25 && d < L * (.4 + 55 * gap)) { p.insert(p.end(), s.begin(), s.end()); done = true; break; } }
		if (!done) o.push_back(std::move(s));
	}
	return o;
}
double drawTrail(const std::vector<std::vector<Spot>> &lines, double now, double L, double k, uint32_t accent) {
	if (lines.empty() || L <= 0 || k <= 0) return -1;
	const double TAIL = .55; double gr = 1, gg = .31, gb = .04, newest = -1; if (accent != Look().accent) { gr = (accent & 255) / 255.; gg = (accent >> 8 & 255) / 255.; gb = (accent >> 16 & 255) / 255.; }
	bool linear = gs_framebuffer_srgb_enabled(); auto c = [&](double v) { return linear ? (double)gs_srgb_nonlinear_to_linear((float)v) : v; }; const double z = L / 52 / k;
	gs_blend_state_push(); gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	for (auto &s : joined(lines, L)) {
		auto &a = s.back(), &b = s[s.size() > 2 ? s.size() - 3 : 0]; double age = now - a.t, d = a.t - b.t; if (age > TAIL) continue; if (newest < 0 || age < newest) newest = age;
		// The last look is a few frames old by now, so carry on to where a fast ball should be
		if (age > 0 && age < .12 && d > .01 && std::hypot(a.x - b.x, a.y - b.y) / d > 3 * L) { Spot n = a; double g = std::min(.1, age) / d; n.t = now; n.x += (a.x - b.x) * g; n.y += (a.y - b.y) * g; s.push_back(n); }
		std::vector<Bead> glow, core; V2 was{-1e9, 0}; int n = (int)s.size();
		for (int i = 0; i + 1 < n; i++) {      // a smooth curve through all the points
			auto &p0 = s[std::max(0, i - 1)], &p1 = s[i], &p2 = s[i + 1], &p3 = s[std::min(n - 1, i + 2)]; int m = std::max(2, (int)(std::hypot(p2.x - p1.x, p2.y - p1.y) / 5) + 1); bool last = i + 2 == n;
			for (int j = 0; j < m + last; j++) {
				double u = (double)j / m, v = 1 - (now - (p1.t + (p2.t - p1.t) * u)) / TAIL; if (v <= 0) continue; v = std::min(v, 1.);
				auto at = [&](double a, double b, double c, double d) { return .5 * (2 * b + (c - a) * u + (2 * a - 5 * b + 4 * c - d) * u * u + (3 * b - a - 3 * c + d) * u * u * u) / k; };
				V2 q{at(p0.x, p1.x, p2.x, p3.x), at(p0.y, p1.y, p2.y, p3.y)}; if (std::hypot(q.x - was.x, q.y - was.y) < 3 / k) continue; was = q;
				glow.push_back({q, (9 + 15 * v) * z, c(gr), c(gg), c(gb), .85 * v}); core.push_back({q, (1.5 + 3.5 * v) * z, 1, c(.9), c(.65), v});
			}
		}
		ribbon(glow); ribbon(core);
	}
	gs_blend_state_pop(); return newest;
}

static const int W = 1920, H = 1080, PW = 762, PH = 1016, PX = 860, PY = 32;
// The camera picture with the trail, for one moment. zoom 0 = whole width, 1 = close to the ball
static void drawPane(Source *s, const Replay &r, double t, double zoom, bool whole) {
	double wide = std::min((double)r.w, r.h * (double)PW / PH), vw = wide * (1 - .353 * zoom), vh = vw * PH / PW, k = PW / vw; V2 m = r.look(t); double x = std::clamp(m.x - vw / 2, 0., r.w - vw), y = std::clamp(m.y - vh / 2, 0., std::max(0., r.h - vh));
	if (s->tex) {
		gs_effect_t *e = obs_get_base_effect(OBS_EFFECT_DEFAULT); gs_effect_set_texture(gs_effect_get_param_by_name(e, "image"), s->tex); float u0 = (float)(x / r.w), u1 = (float)((x + vw) / r.w), v0 = (float)(y / r.h), v1 = (float)((y + vh) / r.h);
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		while (gs_effect_loop(e, "Draw")) { gs_render_start(true); gs_texcoord(u0, v0, 0); gs_vertex2f(0, 0); gs_texcoord(u1, v0, 0); gs_vertex2f(PW, 0); gs_texcoord(u0, v1, 0); gs_vertex2f(0, PH); gs_texcoord(u1, v1, 0); gs_vertex2f(PW, PH); gs_render_stop(GS_TRISTRIP); }
	}
	gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA); rect(0, 0, PW, PH, 0x2e000000);
	double e = std::min(t, r.end), b = whole ? r.start : std::max(r.start, e - .55); std::vector<Bead> glow, core;
	V2 was{-1e9, 0}; double gr = 1, gg = .35, gb = .08; if (uint32_t c = s->look.accent; c != Look().accent) { gr = (c & 255) / 255.; gg = (c >> 8 & 255) / 255.; gb = (c >> 16 & 255) / 255.; }
	for (double u = b; u < e; u += 1 / 240.) { double v = whole ? .85 : (u - b) / std::max(.01, e - b), o = v * (r.seen(u) ? 1 : .35); V2 q = r.ball(u); q = {(q.x - x) * k, (q.y - y) * k}; if (std::hypot(q.x - was.x, q.y - was.y) < 5) continue; was = q; double z = r.L / 52 * k; glow.push_back({q, (9 + 15 * v) * z, gr, gg, gb, .85 * o}); core.push_back({q, (1.5 + 3.5 * v) * z, 1, .9, .65, o}); }
	gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_ONE); ribbon(glow); gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA); ribbon(core);
	if (!whole && t >= r.start && t <= r.end + .05 && r.seen(t)) { V2 q = r.ball(t); std::vector<Bead> ring; for (int i = 0; i <= 48; i++) { double a = i * 6.2831853 / 48, rad = .36 * r.L * k; ring.push_back({{(q.x - x) * k + rad * std::cos(a), (q.y - y) * k + rad * std::sin(a)}, 3.2, 1, 1, 1, 1}); } ribbon(ring); }
	if (!whole) { rect(22, 22, 108, 44, s->look.accent); if (s->text[3]) { gs_matrix_push(); gs_matrix_translate3f(22 + (108 - (float)obs_source_get_width(s->text[3])) / 2, 22 + (44 - (float)obs_source_get_height(s->text[3])) / 2, 0); obs_source_video_render(s->text[3]); gs_matrix_pop(); } }
}
static void renderReplay(void *d, gs_effect_t *) {
	auto s = (Source *)d; double t = 0; auto r = playing(t);
	if (!r) { std::map<int, std::vector<uint8_t>> old; std::lock_guard<std::mutex> l(s->mx); s->r.reset(); s->ready.swap(old); return; }
	double a = std::clamp(t - WIPE, 0., action(*r)), m = slowFrom(*r), first = (m - r->from) / SLOW, at = a < first ? r->from + a * SLOW : m + (a - first) * SLOWER, out = t - WIPE - action(*r); bool whole = out > 0;
	auto &f = r->frames; int i = (int)(std::upper_bound(f.begin(), f.end(), at + .002, [](double v, const Still &q) { return v < q.t; }) - f.begin()) - 1; i = std::clamp(i, 0, (int)f.size() - 1);
	if (s->texts != r) { s->texts = r; s->shown = -1; 
		{ std::lock_guard<std::mutex> l(now_); s->look = nextLook; } auto &k = s->look; Look std_; uint32_t dim = k.text == std_.text && k.back == std_.back ? 0xffb5ada9 : mix(k.text, k.back, .68);
		bool light = (k.accent & 255) * .3 + (k.accent >> 8 & 255) * .59 + (k.accent >> 16 & 255) * .11 > 165;      // white on yellow is hard to read
		setText(s->text[0], k.title.empty() ? r->title : k.title, 88, k.text, k.font); setText(s->text[1], r->line1, 42, dim, k.font); setText(s->text[2], r->line2, 42, k.text, k.font); setText(s->text[3], "SLOW", 27, light ? 0xff1c1714 : 0xffffffff, k.font); }
	std::vector<uint8_t> px; int got = -1;
	{ std::lock_guard<std::mutex> l(s->mx); if (s->r != r) { s->r = r; s->ready.clear(); } s->want = i; auto q = s->ready.upper_bound(i); if (q != s->ready.begin()) { --q; if (q->first != s->shown) { got = q->first; px = q->second; } s->ready.erase(s->ready.begin(), q); } } s->cv.notify_one();
	if (got >= 0 && px.size() == (size_t)r->w * r->h * 4) { if (!s->tex || s->tw != r->w || s->th_ != r->h) { gs_texture_destroy(s->tex); s->tex = gs_texture_create(r->w, r->h, GS_BGRA, 1, nullptr, GS_DYNAMIC); s->tw = r->w; s->th_ = r->h; } if (s->tex) gs_texture_set_image(s->tex, px.data(), r->w * 4, false); s->shown = got; }
	if (s->shown < 0) return;                                                // the first picture isn't unpacked yet
	if (!s->pane) { s->pane = gs_texrender_create(GS_BGRA, GS_ZS_NONE); s->all = gs_texrender_create(GS_BGRA, GS_ZS_NONE); }
	bool srgb = gs_set_linear_srgb(false); vec4 none; vec4_zero(&none); gs_blend_state_push();
	gs_texrender_reset(s->pane); if (gs_texrender_begin(s->pane, PW, PH)) { gs_clear(GS_CLEAR_COLOR, &none, 0, 0); gs_ortho(0, PW, 0, PH, -100, 100); drawPane(s, *r, whole ? r->stop : at, whole ? 1 - ease(out / .75) : ease((at - r->from) / .7), whole); gs_texrender_end(s->pane); }
	gs_texrender_reset(s->all); if (gs_texrender_begin(s->all, W, H)) {
		gs_clear(GS_CLEAR_COLOR, &none, 0, 0); gs_ortho(0, W, 0, H, -100, 100); gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO); rect(0, 0, W, H, s->look.back); rect(190, 372, 605, 7, s->look.accent);
		gs_effect_t *e = obs_get_base_effect(OBS_EFFECT_OPAQUE); gs_texture_t *p = gs_texrender_get_texture(s->pane); gs_effect_set_texture(gs_effect_get_param_by_name(e, "image"), p); gs_matrix_push(); gs_matrix_translate3f(PX, PY, 0); while (gs_effect_loop(e, "Draw")) gs_draw_sprite(p, 0, PW, PH); gs_matrix_pop();
		gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA); const float ty[3] = {400, 545, r->line1.empty() ? 545.f : 600.f};
		for (int n = 0; n < 3; n++) if (s->text[n]) { gs_matrix_push(); gs_matrix_translate3f(184, ty[n], 0); if (uint32_t w = obs_source_get_width(s->text[n]); w > 650) gs_matrix_scale3f(650.f / w, 650.f / w, 1); obs_source_video_render(s->text[n]); gs_matrix_pop(); }
		gs_texrender_end(s->all);
	}
	gs_blend_state_pop();
	// Comes in and goes away behind an orange bar
	double z = length(*r) - t, in = ease(t / WIPE), off = z < WIPE ? 1 - ease(z / WIPE) : 0; int x0 = (int)(off * W), x1 = (int)(in * W); gs_texture_t *p = gs_texrender_get_texture(s->all);
	if (p && x1 > x0) { gs_effect_t *e = obs_get_base_effect(OBS_EFFECT_OPAQUE); gs_effect_set_texture(gs_effect_get_param_by_name(e, "image"), p); gs_matrix_push(); gs_matrix_translate3f((float)x0, 0, 0); while (gs_effect_loop(e, "Draw")) gs_draw_sprite_subregion(p, 0, x0, 0, x1 - x0, H); gs_matrix_pop(); }
	if (in < 1 || off > 0) { int b = in < 1 ? x1 : x0; rect((float)std::max(0, b - 14), 0, 28, H, s->look.accent); }
	gs_set_linear_srgb(srgb);
}
Source *newReplayView() { auto s = new Source; s->th = std::thread(unpacker, s); return s; }
void freeReplayView(Source *s) {
	if (!s) return; { std::lock_guard<std::mutex> l(s->mx); s->stop = true; } s->cv.notify_all(); s->th.join(); for (auto *t : s->text) obs_source_release(t);
	obs_enter_graphics(); gs_texture_destroy(s->tex); gs_texrender_destroy(s->pane); gs_texrender_destroy(s->all); obs_leave_graphics(); delete s;
}
void drawReplayView(Source *s, double w, double h) {
	double k = std::min(w / W, h / H); bool fb = gs_framebuffer_srgb_enabled(); gs_enable_framebuffer_srgb(false);      // the picture is ready to show, no conversion
	gs_blend_state_push(); gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA); gs_matrix_push(); gs_matrix_translate3f((float)((w - W * k) / 2), (float)((h - H * k) / 2), 0); gs_matrix_scale3f((float)k, (float)k, 1);
	renderReplay(s, nullptr); gs_matrix_pop(); gs_blend_state_pop(); gs_enable_framebuffer_srgb(fb);
}
void registerReplaySource() {
	static obs_source_info i = {}; i.id = "pinball_vision_replay"; i.type = OBS_SOURCE_TYPE_INPUT; i.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW; i.icon_type = OBS_ICON_TYPE_MEDIA;
	i.get_name = [](void *) { return "Pinball drain replay"; }; i.get_width = [](void *) { return (uint32_t)W; }; i.get_height = [](void *) { return (uint32_t)H; };
	i.create = [](obs_data_t *, obs_source_t *) -> void * { return newReplayView(); };
	i.destroy = [](void *d) { freeReplayView((Source *)d); };
	i.video_render = renderReplay; obs_register_source(&i);
}
}

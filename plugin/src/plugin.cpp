// OBS side of Pinball Vision: a video filter that hands frames to the engine and passes the stats on to overlays.
#define NOMINMAX
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/platform.h>
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <thread>
#include "engine.h"
#include "update.h"
#ifndef PV_VERSION
#define PV_VERSION "0.0.0"
#endif

OBS_DECLARE_MODULE()
MODULE_EXPORT const char *obs_module_name(void) { return "Pinball Vision"; }
MODULE_EXPORT const char *obs_module_description(void) { return "Live score, flip and drain stats from a pinball video source"; }

static std::wstring wide(const char *s) { wchar_t b[1024]; b[0] = 0; os_utf8_to_wcs(s, 0, b, 1024); return b; }
// OBS can hand back a relative path, and LoadLibraryEx needs a full one
static std::wstring dataDir() {
	char *p = obs_module_file("flippers.onnx"); std::wstring w = p ? wide(p) : L"flippers.onnx"; bfree(p);
	wchar_t b[MAX_PATH]; if (GetFullPathNameW(w.c_str(), MAX_PATH, b, nullptr)) w = b;
	return w.substr(0, w.find_last_of(L"/\\"));
}

struct Frame { std::vector<uint8_t> px; int stride = 0, gen = 0; bool wide = false, screen = false; double t = 0; };
struct Shot { gs_stagesurf_t *s = nullptr; int w = 0, h = 0, gen = 0; bool wide = false, screen = false, full = false; double t = 0; };

struct Filter {
	obs_source_t *self;
	gs_texrender_t *tr = nullptr;
	Shot shots[6]; int next = 0;                                               // read back a few frames late so the GPU never has to wait
	bool fresh = false; double lastWide = -1, lastScreen = -1; uint64_t t0 = 0;
	std::thread screenTh; std::mutex scMx; std::condition_variable scCv; Frame scFrame; bool scFull = false;   // reading text takes far longer than a frame, so it gets its own thread
	std::atomic<int> show{2};
	std::thread th; std::mutex mx; std::condition_variable cv; std::deque<Frame> q; bool stop = false;
	std::atomic<bool> wantReset{false}, ok{false};
	std::atomic<uint64_t> dropped{0}, seen{0};
	std::mutex boxMx; pv::Box box; std::string status = "Loading the models...";
};

// ---- Sending stats to overlays ----
static void publish(const std::string &json, const pv::Stats &s) {
	struct Ctx { const std::string *json; const pv::Stats *s; } c{&json, &s};
	obs_enum_sources([](void *p, obs_source_t *src) {
		auto c = (Ctx *)p; const char *id = obs_source_get_unversioned_id(src), *name = obs_source_get_name(src);
		if (!id || !name) return true;
		if (!strcmp(id, "browser_source")) {
			calldata_t cd; calldata_init(&cd); calldata_set_string(&cd, "eventName", "pinballStats"); calldata_set_string(&cd, "jsonString", c->json->c_str());
			proc_handler_call(obs_source_get_proc_handler(src), "javascript_event", &cd); calldata_free(&cd);
		} else if (!strncmp(name, "pinball.", 8) && !strncmp(id, "text_", 5)) {      // a text source named e.g. "pinball.flips_left" shows that number
			obs_data_t *d = obs_data_create_from_json(c->json->c_str()); obs_data_item_t *i = obs_data_item_byname(d, name + 8);
			if (i) {
				std::string v = obs_data_item_gettype(i) == OBS_DATA_NUMBER ? std::to_string(obs_data_item_get_int(i)) : obs_data_item_gettype(i) == OBS_DATA_STRING ? obs_data_item_get_string(i) : "";
				if (strstr(name, "_pct")) v += "%";
				obs_data_t *set = obs_source_get_settings(src); if (v != obs_data_get_string(set, "text")) { obs_data_set_string(set, "text", v.c_str()); obs_source_update(src, set); } obs_data_release(set);
				obs_data_item_release(&i);
			}
			obs_data_release(d);
		}
		return true;
	}, &c);
}

static void readScreen(Filter *f, pv::Engine *e) {
	SetThreadDescription(GetCurrentThread(), L"pinball-vision text"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
	for (;;) {
		Frame fr; { std::unique_lock<std::mutex> l(f->scMx); f->scCv.wait(l, [&] { return f->stop || f->scFull; }); if (f->stop) return; fr = std::move(f->scFrame); f->scFull = false; }
		try { e->feedScreen(fr.px.data(), fr.stride, fr.t); }
		catch (const std::exception &x) { blog(LOG_ERROR, "[pinball-vision] can't read the score: %s", x.what()); return; }        // flips and drains still work
	}
}

static void work(Filter *f) {
	SetThreadDescription(GetCurrentThread(), L"pinball-vision"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
	std::unique_ptr<pv::Engine> e; std::string err;
	try {
		if (pv::Engine::loadRuntime(dataDir(), err)) e = std::make_unique<pv::Engine>(dataDir(), true);
	} catch (const std::exception &x) { err = x.what(); }
	if (!e) { blog(LOG_ERROR, "[pinball-vision] %s", err.c_str()); std::lock_guard<std::mutex> l(f->boxMx); f->status = "Couldn't start: " + err; return; }
	blog(LOG_INFO, "[pinball-vision] models loaded, running on the %s", e->device.c_str());
	e->onEvent = [](const pv::Event &x) { if (x.type != "flip") blog(LOG_INFO, "[pinball-vision] %.2f %s %s", x.t, x.type.c_str(), x.side.c_str()); };
	{ std::lock_guard<std::mutex> l(f->boxMx); f->status = "Looking for the flippers..."; }
#ifdef PV_UPDATE_API      // test builds press the update buttons themselves
	pv::updateCheck(f->self); for (int i = 0; i < 100 && pv::updateState().step == pv::UpdateStep::Checking; i++) Sleep(50);
	Sleep(200); if (pv::updateState().step == pv::UpdateStep::Available) pv::updateDownload(f->self);
#endif
	f->screenTh = std::thread(readScreen, f, e.get());
	struct Join { Filter *f; ~Join() { { std::lock_guard<std::mutex> l(f->scMx); f->stop = true; } f->scCv.notify_all(); f->screenTh.join(); } } join{f};
	f->ok = true; std::string last; double lastSend = -10, lastLog = 0;
	for (;;) {
		Frame fr;
		{ std::unique_lock<std::mutex> l(f->mx); f->cv.wait(l, [&] { return f->stop || !f->q.empty(); }); if (f->stop) break; fr = std::move(f->q.front()); f->q.pop_front(); }
		if (f->wantReset.exchange(false)) e->reset();
		try { if (fr.wide) e->feedWide(fr.px.data(), fr.stride, fr.t); else e->feedCrop(fr.px.data(), fr.stride, fr.t, fr.gen); }
		catch (const std::exception &x) { blog(LOG_ERROR, "[pinball-vision] stopped: %s", x.what()); f->ok = false; std::lock_guard<std::mutex> l(f->boxMx); f->status = std::string("Stopped: ") + x.what(); return; }
		auto s = e->stats(); auto j = s.json(f->show);
		{ std::lock_guard<std::mutex> l(f->boxMx); f->box = e->box(); if (s.ready) f->status = "Watching " + std::to_string(s.flippers) + " flippers on the " + e->device; }
		if ((j != last && fr.t - lastSend > .1) || fr.t - lastSend > 2) { publish(j, s); last = j; lastSend = fr.t; }   // resend now and then for overlays that just loaded
		if (fr.t - lastLog > 60) { lastLog = fr.t; blog(LOG_INFO, "[pinball-vision] ball %.1f ms, flippers %.1f ms, text %.0f ms, frames %llu, dropped %llu, %s", e->msCrop, e->msWide, e->msText, (unsigned long long)f->seen, (unsigned long long)f->dropped, j.c_str()); }
	}
}

// ---- Grabbing frames ----
static void collect(Filter *f, Shot &s) {
	if (!s.full) return; s.full = false; uint8_t *p; uint32_t ls;
	if (!gs_stagesurface_map(s.s, &p, &ls)) return;
	Frame fr; fr.stride = s.w * 4; fr.wide = s.wide; fr.screen = s.screen; fr.t = s.t; fr.gen = s.gen; fr.px.resize((size_t)fr.stride * s.h);
	for (int y = 0; y < s.h; y++) memcpy(&fr.px[(size_t)y * fr.stride], p + (size_t)y * ls, fr.stride);
	gs_stagesurface_unmap(s.s); f->seen++;
	if (fr.screen) { { std::lock_guard<std::mutex> l(f->scMx); f->scFrame = std::move(fr); f->scFull = true; } f->scCv.notify_one(); return; }
	{ std::lock_guard<std::mutex> l(f->mx); if (f->q.size() < 12) f->q.push_back(std::move(fr)); else f->dropped++; }
	f->cv.notify_one();
}
static void grab(Filter *f, obs_source_t *target, float k, double x, double y, double w, double h, int ow, int oh, bool isWide, int gen, double t, bool screen = false) {
	Shot &s = f->shots[f->next]; f->next = (f->next + 1) % 6; collect(f, s);
	gs_texrender_reset(f->tr); if (!gs_texrender_begin(f->tr, ow, oh)) return;
	vec4 c; vec4_zero(&c); gs_clear(GS_CLEAR_COLOR, &c, 0, 0); gs_ortho((float)x / k, (float)(x + w) / k, (float)y / k, (float)(y + h) / k, -100, 100);
	gs_blend_state_push(); gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO); obs_source_video_render(target); gs_blend_state_pop(); gs_texrender_end(f->tr);
	if (s.w != ow || s.h != oh) { gs_stagesurface_destroy(s.s); s.s = gs_stagesurface_create(ow, oh, GS_BGRA); s.w = ow; s.h = oh; }
	if (!s.s) return;
	gs_stage_texture(s.s, gs_texrender_get_texture(f->tr)); s.wide = isWide; s.screen = screen; s.gen = gen; s.t = t; s.full = true;
}
static void render(void *d, gs_effect_t *) {
	auto f = (Filter *)d; obs_source_t *target = obs_filter_get_target(f->self);
	if (f->fresh && f->ok && target) {
		f->fresh = false; uint32_t w = obs_source_get_base_width(target), h = obs_source_get_base_height(target);
		if (w && h) {
			float k = std::min(1920.f / w, 1080.f / h); double t = (obs_get_video_frame_time() - f->t0) / 1e9; pv::Box b; { std::lock_guard<std::mutex> l(f->boxMx); b = f->box; }
			bool srgb = gs_set_linear_srgb(false);
			if (b.w) grab(f, target, k, b.x, b.y, b.w, b.h, b.outW, b.outH, false, b.gen, t);
			if (t - f->lastWide >= .24) { f->lastWide = t; grab(f, target, k, 0, 0, 1920, 1080, 960, 540, true, 0, t); }
			else if (t - f->lastScreen >= .48) { f->lastScreen = t; grab(f, target, k, 0, 0, 1920, 1080, 1920, 1080, false, 0, t, true); }
			gs_set_linear_srgb(srgb);
		}
	}
	obs_source_skip_video_filter(f->self);
}

// ---- Settings: nothing needs configuring ----
static bool addOverlay(obs_properties_t *, obs_property_t *, void *) {
	char *file = obs_module_file("overlay.html"); obs_source_t *cur = obs_frontend_get_current_scene(); obs_scene_t *scene = obs_scene_from_source(cur);
	if (file && scene) {
		char *full = os_get_abs_path_ptr(file); obs_data_t *s = obs_data_create(); obs_data_set_bool(s, "is_local_file", true); obs_data_set_string(s, "local_file", full ? full : file); obs_data_set_int(s, "width", 460); obs_data_set_int(s, "height", 500);
		obs_source_t *b = obs_source_create("browser_source", "Pinball stats", s, nullptr); if (b) { obs_scene_add(scene, b); obs_source_release(b); } obs_data_release(s); bfree(full);
	}
	obs_source_release(cur); bfree(file); return false;
}
static obs_properties_t *props(void *d) {
	auto f = (Filter *)d; auto p = obs_properties_create(); std::string s; { std::lock_guard<std::mutex> l(f->boxMx); s = f->status; }
	obs_properties_add_text(p, "status", s.c_str(), OBS_TEXT_INFO); obs_properties_add_button(p, "overlay", "Add the stats overlay to this scene", addOverlay);
	auto l = obs_properties_add_list(p, "show", "Show stats for", OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(l, "This ball", 0); obs_property_list_add_int(l, "This player", 1); obs_property_list_add_int(l, "This game", 2); obs_property_list_add_int(l, "Everything since the last reset", 3);
	obs_properties_add_button(p, "reset", "Reset the stats", [](obs_properties_t *, obs_property_t *, void *d) { ((Filter *)d)->wantReset = true; return false; });
	auto u = pv::updateState(); auto say = [&](const std::string &t) { obs_properties_add_text(p, "update_status", t.c_str(), OBS_TEXT_INFO); };
	auto check = [&] { obs_properties_add_button(p, "update", "Check for updates", [](obs_properties_t *, obs_property_t *, void *d) { pv::updateCheck(((Filter *)d)->self); obs_source_update_properties(((Filter *)d)->self); return false; }); };
	switch (u.step) {
	case pv::UpdateStep::Idle: say("Version " PV_VERSION); check(); break;
	case pv::UpdateStep::Checking: say("Checking for updates..."); break;
	case pv::UpdateStep::Newest: say("Version " PV_VERSION " is the newest version."); check(); break;
	case pv::UpdateStep::Available: say("Version " + u.version + " is available. You have " PV_VERSION ".");
		obs_properties_add_button(p, "update", ("Update to " + u.version + " when OBS closes").c_str(), [](obs_properties_t *, obs_property_t *, void *d) { pv::updateDownload(((Filter *)d)->self); obs_source_update_properties(((Filter *)d)->self); return false; }); break;
	case pv::UpdateStep::Downloading: say("Downloading version " + u.version + ", " + std::to_string(u.percent) + "%"); break;
	case pv::UpdateStep::Ready: say("Version " + u.version + " will install when you close OBS."); break;
	case pv::UpdateStep::Failed: say(u.error + " You can download the newest version from <a href=\"https://github.com/edgiardina/pinball-vision/releases/latest\">github.com/edgiardina/pinball-vision</a>."); check(); break;
	}
	return p;
}

static void *create(obs_data_t *set, obs_source_t *src) {
	auto f = new Filter; f->self = src; f->show = (int)obs_data_get_int(set, "show"); f->t0 = obs_get_video_frame_time();
	obs_enter_graphics(); f->tr = gs_texrender_create(GS_BGRA, GS_ZS_NONE); obs_leave_graphics();
	f->th = std::thread(work, f); return f;
}
static void destroy(void *d) {
	auto f = (Filter *)d; { std::lock_guard<std::mutex> l(f->mx); f->stop = true; } f->cv.notify_all(); f->th.join();
	obs_enter_graphics(); for (auto &s : f->shots) gs_stagesurface_destroy(s.s); gs_texrender_destroy(f->tr); obs_leave_graphics(); delete f;
}
bool obs_module_load(void) {
	pv::updateCleanup();
	static obs_source_info i = {};
	i.id = "pinball_vision_filter"; i.type = OBS_SOURCE_TYPE_FILTER; i.output_flags = OBS_SOURCE_VIDEO;
	i.get_name = [](void *) { return "Pinball Vision"; }; i.create = create; i.destroy = destroy; i.video_render = render; i.get_properties = props;
	i.get_defaults = [](obs_data_t *d) { obs_data_set_default_int(d, "show", 2); }; i.update = [](void *d, obs_data_t *s) { ((Filter *)d)->show = (int)obs_data_get_int(s, "show"); };
	i.video_tick = [](void *d, float) { ((Filter *)d)->fresh = true; };
	obs_register_source(&i); blog(LOG_INFO, "[pinball-vision] version %s loaded", PV_VERSION); return true;
}
void obs_module_unload(void) { pv::updateFinish(); }

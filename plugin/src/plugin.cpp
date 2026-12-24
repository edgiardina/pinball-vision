// OBS side of Pinball Vision: a video filter that hands frames to the engine and passes the stats on to overlays.
#define NOMINMAX
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/platform.h>
#include <windows.h>
#include <commdlg.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <set>
#include <thread>
#include "engine.h"
#include "playback.h"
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

struct Frame { std::vector<uint8_t> px; int stride = 0, gen = 0, x = 0, y = 0; bool wide = false, screen = false, field = false; double t = 0; };
struct Shot { gs_stagesurf_t *s = nullptr; int w = 0, h = 0, gen = 0, x = 0, y = 0; bool wide = false, screen = false, field = false, full = false; double t = 0; };

static std::atomic<bool> trailOn{false};                                     // the live trail. Always off when OBS starts
struct Filter {
	obs_source_t *self;
	gs_texrender_t *tr = nullptr;
	struct Ring { Shot s[6]; int next = 0; } main, fieldRing;                  // read back a few frames late so the GPU never has to wait
	bool fresh = false; double lastWide = -1, lastScreen = -1; uint64_t t0 = 0;
	std::thread screenTh; std::mutex scMx; std::condition_variable scCv; Frame scFrame; bool scFull = false;   // reading text takes far longer than a frame, so it gets its own thread
	std::thread fieldTh; std::mutex fdMx; std::condition_variable fdCv; std::deque<Frame> fdQ; double lastField = -1; pv::Box fieldBox;   // the heatmap has its own thread too, and only works if a page shows it
	std::thread tapeTh; std::mutex tpMx; std::condition_variable tpCv; std::deque<Frame> tpQ; pv::Box wholeBox; pv::Tape tape; Ring tapeRing; gs_texrender_t *tapeTr = nullptr;   // the replay, same idea
	std::unique_ptr<pv::Event> drained; std::atomic<bool> replayOn{false}, autoReplay{false}; std::atomic<int> after{0}; std::mutex autoMx; double drainAt = -1, overAt = -2, wentOn = -4, replayAt = -3, heatAt = -3; std::string autoHeat; std::atomic<uint64_t> tapeDropped{0}; std::atomic<double> msTape{0};   // after: 0 nothing, 1 replay, 2 heatmap
	std::atomic<int> show{2}; std::atomic<unsigned> parts{0}; std::atomic<bool> gold{false}; pv::Box card; double cardSince = 0;
	std::thread th; std::mutex mx; std::condition_variable cv; std::deque<Frame> q; bool stop = false;
	std::atomic<bool> wantReset{false}, ok{false}, heatInView{false};      // a heatmap or replay source inside the watched scene would hide the game from us
	std::atomic<bool> wantReplay{false}, wantHeat{false}, ownReplay{false}, ownHeat{false}; pv::Source *view = nullptr; obs_source_t *page = nullptr;   // own = this filter draws it. page with boxMx locked
	std::atomic<uint64_t> dropped{0}, seen{0};
	std::atomic<int> rank{0}; std::atomic<uint64_t> alive{0}; std::atomic<bool> leads{false}; uint64_t twins = 0, ahead = 0;                        // see lead()
	std::vector<std::vector<pv::Spot>> trail; double trailL = 0; std::atomic<double> trailAge{0};   // the live trail, with boxMx locked
	std::mutex boxMx; pv::Box box; std::string status = "Loading the models...", look = "{}"; pv::Look replayLook;
};

// What the stats overlay can show. The first ones are on unless someone turns them off
struct Part { const char *key, *label; bool on; int height; };
static const Part PARTS[] = {{"score", "Score", true, 0}, {"ppm", "Points per minute", true, 0}, {"flips", "Flips", true, 0}, {"drains", "Drains", true, 0}, {"last", "Last drain", true, 0},
	{"ppf", "Points per flip", false, 28}, {"time", "Time on this ball", false, 28}, {"saves", "Ball saves", false, 28}, {"nudges", "Nudges", false, 28}, {"players", "All players", false, 190}};
// The Appearance settings, for the pages as JSON and for the replay as they are. Pages only get what was changed
static void readLook(Filter *f, obs_data_t *s) {
	pv::Look k, d; obs_data_t *o = obs_data_create();
	auto color = [&](const char *name, const char *key, uint32_t &c, uint32_t was) { c = (uint32_t)obs_data_get_int(s, name) | 0xff000000; char b[8]; snprintf(b, 8, "#%02x%02x%02x", c & 255, c >> 8 & 255, c >> 16 & 255); if (c != was) obs_data_set_string(o, key, b); };
	auto text = [&](const char *name, const char *key, std::string &t) { t = obs_data_get_string(s, name); if (!t.empty()) obs_data_set_string(o, key, t.c_str()); };
	color("look_accent", "accent", k.accent, d.accent); color("look_background", "background", k.back, d.back); color("look_text", "text", k.text, d.text);
	int a = (int)obs_data_get_int(s, "look_opacity"); if (a != 91) obs_data_set_int(o, "opacity", a);
	text("look_font", "font", k.font); text("look_left", "left", k.left); text("look_center", "center", k.center); text("look_right", "right", k.right); text("look_title", "replay_title", k.title);
	{ std::lock_guard<std::mutex> l(f->boxMx); f->look = obs_data_get_json(o); f->replayLook = k; } obs_data_release(o);
}
static void readShows(Filter *f, obs_data_t *s) {      // something that plays by itself after a drain is on, box or no box
	int a = (int)obs_data_get_int(s, "after"); f->after = a; f->wantReplay = obs_data_get_bool(s, "own_replay") || a == 1; f->wantHeat = obs_data_get_bool(s, "own_heatmap") || a == 2;
}
static unsigned readParts(obs_data_t *s) { unsigned m = 0, bit = 1; for (auto &p : PARTS) { if (obs_data_get_bool(s, (std::string("part_") + p.key).c_str())) m |= bit; bit <<= 1; } return m; }

// What the hotkeys show: the last drain's replay and heatmap, and the filter they came from
static std::mutex lastMx; static std::shared_ptr<pv::Replay> lastReplay; static std::string lastHeat; static obs_weak_source_t *lastFrom = nullptr;
static void remember(Filter *f) { obs_weak_source_t *w = obs_source_get_weak_source(f->self); std::swap(w, lastFrom); obs_weak_source_release(w); }      // with lastMx locked

// ---- More than one filter ----
// Every filter could write to every overlay, so only one of them does: the one that sees the most. It keeps the job until it stops getting video,
// or until another has seen more for 3 seconds. Two filters on the same game find things moments apart, and each switch would lose the replay's pictures.
static std::mutex allMx; static std::vector<Filter *> all;
static bool active(Filter *f) { uint64_t a = f->alive; return a && os_gettime_ns() - a < 3000000000ull; }
static std::string sourceName(Filter *f) { auto p = obs_filter_get_parent(f->self); auto n = p ? obs_source_get_name(p) : nullptr; return n ? n : "?"; }
static bool lead(Filter *f, int rank) {
	bool now, changed; uint64_t others = 0; std::string name;
	{
		std::lock_guard<std::mutex> l(allMx); f->rank = rank; f->alive = os_gettime_ns(); Filter *top = nullptr;
		for (auto x : all) if (x->leads && active(x)) top = x;
		Filter *best = top; for (auto x : all) { if (active(x) && (!best || x->rank > best->rank)) best = x; if (x != f && active(x)) others = others * 31 + (uint64_t)(uintptr_t)x; }
		for (auto x : all) if (x != best || best == top) x->ahead = 0;
		if (best != top) { if (!best->ahead) best->ahead = os_gettime_ns(); if (!top || os_gettime_ns() - best->ahead > 3000000000ull) { top = best; best->ahead = 0; } }
		for (auto x : all) if (x != f && x != top) x->leads = false;
		now = top == f; changed = f->leads.exchange(now) != now; name = sourceName(f);
	}
	if (changed && now) blog(LOG_INFO, "[pinball-vision] the overlay shows the stats from \"%s\"", name.c_str());
	static std::mutex noteMx; static uint64_t noteAt = 0; static std::string note; uint64_t ns = os_gettime_ns(); bool told = false;
	if (now) { std::lock_guard<std::mutex> l(noteMx); if (ns - noteAt > 1000000000ull) { noteAt = ns; auto n = pv::updateNote(); if (n != note) { note = n; told = true; if (!n.empty()) blog(LOG_INFO, "[pinball-vision] update: %s", n.c_str()); } } }
	if (told) obs_source_update_properties(f->self);
	if (f->twins != others) { f->twins = others; obs_source_update_properties(f->self); }      // the warning in the settings
	return now;
}

// ---- Sending stats to overlays ----
// True if whatever the filter is on also draws src
static bool sees(Filter *f, obs_source_t *src) {
	struct Ctx { obs_source_t *src; bool found; } c{src, false}; obs_source_t *parent = obs_filter_get_parent(f->self); if (!parent || parent == src) return parent != nullptr;
	obs_source_enum_full_tree(parent, [](obs_source_t *, obs_source_t *child, void *p) { auto c = (Ctx *)p; if (child == c->src) c->found = true; }, &c); return c.found;
}
static void tell(obs_source_t *browser, const char *event, const std::string &json) {
	calldata_t cd; calldata_init(&cd); calldata_set_string(&cd, "eventName", event); calldata_set_string(&cd, "jsonString", json.c_str());
	proc_handler_call(obs_source_get_proc_handler(browser), "javascript_event", &cd); calldata_free(&cd);
}
static obs_source_t *ownPage(Filter *f) { std::lock_guard<std::mutex> l(f->boxMx); return f->page ? obs_source_get_ref(f->page) : nullptr; }
// The heatmap page that the filter draws itself. It's a private browser source, so it isn't in anyone's source list
static void setPage(Filter *f, bool on) {
	if (on == !!f->page) return; obs_source_t *b = nullptr;
	if (on) {
		char *file = obs_module_file("heatmap.html"), *full = file ? os_get_abs_path_ptr(file) : nullptr; obs_data_t *s = obs_data_create(); obs_data_set_bool(s, "is_local_file", true); obs_data_set_string(s, "local_file", full ? full : file ? file : ""); obs_data_set_int(s, "width", 1920); obs_data_set_int(s, "height", 1080);
		b = obs_source_create_private("browser_source", "Pinball Vision heatmap", s); obs_data_release(s); bfree(full); bfree(file); if (!b) return; obs_source_inc_showing(b);
	}
	{ std::lock_guard<std::mutex> l(f->boxMx); std::swap(b, f->page); } if (b) { obs_source_dec_showing(b); obs_source_release(b); }
}
// Returns true if one of the browser sources is a heatmap page we can use, going by its file name
static bool publish(Filter *f, const std::string &json, const char *event = "pinballStats") {
	struct Ctx { Filter *f; const std::string *json; const char *event; bool heat, inView, replay, heatUp, replayUp, replayInView; } c{f, &json, event};      // up = on screen right now
	obs_enum_sources([](void *p, obs_source_t *src) {
		auto c = (Ctx *)p; const char *id = obs_source_get_unversioned_id(src), *name = obs_source_get_name(src);
		if (!id || !name) return true;
		if (!strcmp(id, "pinball_vision_replay")) { if (sees(c->f, src)) c->inView = c->replayInView = true; else { c->replay = true; c->replayUp |= obs_source_showing(src); } }
		else if (!strcmp(id, "browser_source")) {
			obs_data_t *set = obs_source_get_settings(src); std::string page = obs_data_get_string(set, obs_data_get_bool(set, "is_local_file") ? "local_file" : "url"); obs_data_release(set);
			if (!strcmp(c->event, "pinballStats") && page.find("overlay.html", page.find_last_of("/\\") + 1) != std::string::npos) {      // make room for the extra lines
				int need = 500, k = 0; for (auto &p : PARTS) need += c->f->parts >> k++ & 1 ? p.height : 0;
				obs_data_t *now = obs_source_get_settings(src); if (obs_data_get_int(now, "height") < need) { obs_data_set_int(now, "height", need); obs_source_update(src, now); } obs_data_release(now);
			}
			bool heat = page.find("heatmap", page.find_last_of("/\\") + 1) != std::string::npos;      // not the folder, npos + 1 is 0
			if (heat && sees(c->f, src)) { c->inView = true; return true; }
			c->heat |= heat; c->heatUp |= heat && obs_source_showing(src); tell(src, c->event, *c->json);
		} else if (!strcmp(c->event, "pinballStats") && !strncmp(name, "pinball.", 8) && !strncmp(id, "text_", 5)) {      // a text source named e.g. "pinball.flips_left" shows that number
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
	if (f->heatInView.exchange(c.inView) != c.inView) obs_source_update_properties(f->self);
	// A source that's already on screen shows it, so don't draw a second one
	f->ownReplay = f->wantReplay && !c.replayUp && !c.replayInView; f->ownHeat = f->wantHeat && !c.heatUp;
	if (auto p = ownPage(f)) { if (f->ownHeat || strcmp(event, "pinballHeatmap")) tell(p, event, json); obs_source_release(p); }
	f->replayOn = c.replay || f->ownReplay; return c.heat || f->wantHeat;
}

// ---- The replay ----
// Shows the replay or the heatmap by itself, once it's ready and we're sure the ball is over. Either can be first.
static void showAuto(Filter *f) {
	std::string heat; bool replay = false;
	{
		std::lock_guard<std::mutex> l(f->autoMx);
		if (f->after == 1 && f->replayAt == f->overAt) { replay = true; f->replayAt = -3; }
		if (f->after == 2 && f->heatAt == f->overAt) { heat = std::move(f->autoHeat); f->heatAt = -3; }
	}
	if (replay) { std::shared_ptr<pv::Replay> r; { std::lock_guard<std::mutex> l(lastMx); r = lastReplay; } if (r) { pv::playReplay(r); f->autoReplay = true; } }
	if (!heat.empty()) publish(f, heat, "pinballHeatmap");
}
static void runTape(Filter *f, pv::Engine *e) {
	SetThreadDescription(GetCurrentThread(), L"pinball-vision tape"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST); pv::Jpeg c;
	for (;;) {
		Frame fr; std::unique_ptr<pv::Event> d;
		{ std::unique_lock<std::mutex> l(f->tpMx); f->tpCv.wait(l, [&] { return f->stop || !f->tpQ.empty() || f->drained; }); if (f->stop) return; d = std::move(f->drained); if (!f->tpQ.empty()) { fr = std::move(f->tpQ.front()); f->tpQ.pop_front(); } }
		if (!f->replayOn) { f->tape.clear(); fr.px.clear(); }
		if (!fr.px.empty()) {
			uint64_t a = os_gettime_ns(); pv::Still s; s.t = fr.t; s.x = fr.x; s.y = fr.y; s.w = fr.stride / 4; s.h = (int)(fr.px.size() / fr.stride);
			if (c.pack(fr.px.data(), fr.stride, s.w, s.h, s.jpg)) f->tape.add(std::move(s)); f->msTape = f->msTape + ((os_gettime_ns() - a) / 1e6 - f->msTape) * .02;
		}
		if (!d) continue;
		std::string side = d->side == "unknown" ? "" : !d->side.compare(0, 7, "between") ? "Drained " + d->side : d->side + " drain"; if (!side.empty()) side[0] = (char)toupper(side[0]);
		{ std::lock_guard<std::mutex> l(f->boxMx); auto &k = f->replayLook; auto &own = d->side == "left outlane" ? k.left : d->side == "right outlane" ? k.right : k.center; if ((d->side == "center" || d->side.find(" outlane") != std::string::npos) && !own.empty()) side = own; }
		std::string why; auto r = f->replayOn ? pv::Replay::make(f->tape, e->path(d->t - 4, d->t + .1), d->t, e->flipperLength(), e->stats().score >= 0 ? "Player " + std::to_string(d->player) : "", side, why) : nullptr;
		{ std::lock_guard<std::mutex> l(lastMx); lastReplay = r; remember(f); }      // null too, an older drain would be the wrong one
		if (f->replayOn) blog(LOG_INFO, "[pinball-vision] %s%s", r ? "replay ready" : "no replay, ", why.c_str());
		if (r) { { std::lock_guard<std::mutex> l(f->autoMx); f->replayAt = d->t; } showAuto(f); }
	}
}
static void replayKey(void *, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
	if (!pressed) return; if (pv::replayPlaying()) { pv::playReplay(nullptr); return; }
	std::shared_ptr<pv::Replay> r; obs_source_t *s; { std::lock_guard<std::mutex> l(lastMx); r = lastReplay; s = obs_weak_source_get_source(lastFrom); }
	if (r && s) { publish((Filter *)obs_obj_get_data(s), "{\"hide\":true}", "pinballHeatmap"); pv::playReplay(r); } else blog(LOG_INFO, "[pinball-vision] there is no replay to play yet");
	obs_source_release(s);
}
static void heatKey(void *, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
	if (!pressed) return; std::string j; obs_source_t *s; { std::lock_guard<std::mutex> l(lastMx); j = lastHeat; s = obs_weak_source_get_source(lastFrom); }
	if (!j.empty() && s) { pv::playReplay(nullptr); publish((Filter *)obs_obj_get_data(s), "{\"manual\":true," + j.substr(1), "pinballHeatmap"); } else blog(LOG_INFO, "[pinball-vision] there is no heatmap to show yet");      // the page hides it if it's already up
	obs_source_release(s);
}
static void trailKey(void *, obs_hotkey_id, obs_hotkey_t *, bool pressed) { if (pressed) { trailOn = !trailOn; blog(LOG_INFO, "[pinball-vision] live ball trail %s", trailOn ? "on" : "off"); } }
static const int KEYS = 3; static obs_hotkey_id keys[KEYS]; static const char *keyNames[KEYS] = {"pinball_vision.replay", "pinball_vision.heatmap", "pinball_vision.trail"};
static void saveKeys(obs_data_t *d, bool saving, void *) {
	for (int i = 0; i < KEYS; i++) { obs_data_array_t *a = saving ? obs_hotkey_save(keys[i]) : obs_data_get_array(d, keyNames[i]); if (saving) obs_data_set_array(d, keyNames[i], a); else obs_hotkey_load(keys[i], a); obs_data_array_release(a); }
}

static void readScreen(Filter *f, pv::Engine *e) {
	SetThreadDescription(GetCurrentThread(), L"pinball-vision text"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
	for (;;) {
		Frame fr; { std::unique_lock<std::mutex> l(f->scMx); f->scCv.wait(l, [&] { return f->stop || f->scFull; }); if (f->stop) return; fr = std::move(f->scFrame); f->scFull = false; }
		try { e->feedScreen(fr.px.data(), fr.stride, fr.t); }
		catch (const std::exception &x) { blog(LOG_ERROR, "[pinball-vision] can't read the score: %s", x.what()); return; }        // flips and drains still work
	}
}

static void readField(Filter *f, pv::Engine *e) {
	SetThreadDescription(GetCurrentThread(), L"pinball-vision heatmap"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
	for (;;) {
		Frame fr; { std::unique_lock<std::mutex> l(f->fdMx); f->fdCv.wait(l, [&] { return f->stop || !f->fdQ.empty(); }); if (f->stop) return; fr = std::move(f->fdQ.front()); f->fdQ.pop_front(); }
		try { e->feedField(fr.px.data(), fr.stride, fr.t, fr.gen); }
		catch (const std::exception &x) { blog(LOG_ERROR, "[pinball-vision] can't follow the ball for the heatmap: %s", x.what()); return; }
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
	e->onEvent = [f](const pv::Event &x) { if (x.type == "drain") { std::lock_guard<std::mutex> l(f->autoMx); f->drainAt = x.t; f->replayAt = f->heatAt = -3; }
		if (x.type == "goes on") { std::lock_guard<std::mutex> l(f->autoMx); f->wentOn = x.t; }
		if (x.type == "over") { { std::lock_guard<std::mutex> l(f->autoMx); if (x.t != f->wentOn) f->overAt = x.t; } showAuto(f); }      // not after the ball seemed to come back, better no replay than one over live play
		if (x.type == "drain" && f->leads) { std::lock_guard<std::mutex> l(lastMx); lastHeat.clear(); }
		if (x.type == "drain" && f->replayOn) { { std::lock_guard<std::mutex> l(f->tpMx); f->drained = std::make_unique<pv::Event>(x); } f->tpCv.notify_one(); }
		 if (x.type != "flip") blog(LOG_INFO, "[pinball-vision] %.2f %s %s", x.t, x.type.c_str(), x.side.c_str()); };
	{ std::lock_guard<std::mutex> l(f->boxMx); f->status = "Looking for the flippers..."; }
#ifdef PV_UPDATE_API      // test builds press the update buttons themselves
	pv::updateCheck(f->self); for (int i = 0; i < 100 && pv::updateState().step == pv::UpdateStep::Checking; i++) Sleep(50);
	Sleep(200); if (pv::updateState().step == pv::UpdateStep::Available) pv::updateDownload(f->self);
#endif
	e->onHeat = [f](const std::string &j) { if (!f->leads) return; { std::lock_guard<std::mutex> l(lastMx); lastHeat = j; remember(f); } { std::lock_guard<std::mutex> l(f->autoMx); f->autoHeat = j; f->heatAt = f->drainAt; } showAuto(f); };
	f->screenTh = std::thread(readScreen, f, e.get()); f->fieldTh = std::thread(readField, f, e.get()); f->tapeTh = std::thread(runTape, f, e.get());
	struct Join { Filter *f; ~Join() { { std::lock_guard<std::mutex> l(f->scMx); std::lock_guard<std::mutex> l2(f->fdMx); std::lock_guard<std::mutex> l3(f->tpMx); f->stop = true; } f->scCv.notify_all(); f->tpCv.notify_all(); f->tapeTh.join(); f->fdCv.notify_all(); f->screenTh.join(); f->fieldTh.join(); } } join{f};
	f->ok = true; std::string last; double lastSend = -10, lastLog = 0, play = 0, rose = 0, limit = 1e18; bool tail = false, heatWanted = false; double shown = -1;      // shown = the drain whose replay has been played
	for (;;) {
		Frame fr;
		{ std::unique_lock<std::mutex> l(f->mx); f->cv.wait(l, [&] { return f->stop || !f->q.empty(); }); if (f->stop) break; fr = std::move(f->q.front()); f->q.pop_front(); }
		if (f->wantReset.exchange(false)) e->reset();
		try { if (fr.wide) e->feedWide(fr.px.data(), fr.stride, fr.t); else e->feedCrop(fr.px.data(), fr.stride, fr.t, fr.gen); }
		catch (const std::exception &x) { blog(LOG_ERROR, "[pinball-vision] stopped: %s", x.what()); f->ok = false; std::lock_guard<std::mutex> l(f->boxMx); f->status = std::string("Stopped: ") + x.what(); return; }
		auto s = e->stats(); auto j = s.json(f->show); { std::string p; int k = 0; for (auto &q : PARTS) if (f->parts >> k++ & 1) p += (p.empty() ? "" : " ") + std::string(q.key); j.insert(j.size() - 1, ",\"parts\":\"" + p + "\""); std::lock_guard<std::mutex> l(f->boxMx); j.insert(j.size() - 1, ",\"look\":" + f->look); }
		// For the overlay's "Replay available". Not when the replay plays by itself anyway
		{ std::lock_guard<std::mutex> l(f->autoMx); if (pv::replayPlaying()) shown = f->drainAt; bool can = f->after != 1 && f->replayOn && f->drainAt >= 0 && f->replayAt == f->drainAt && shown != f->drainAt && fr.t - f->drainAt < 30; j.insert(j.size() - 1, can ? ",\"replay_ready\":true" : ",\"replay_ready\":false"); }
		{ std::lock_guard<std::mutex> l(f->boxMx); f->box = e->box(); { pv::Box c = f->gold ? e->upCard() : pv::Box(); if (std::abs(c.x - f->card.x) > 8 || std::abs(c.y - f->card.y) > 8 || !c.w != !f->card.w) f->cardSince = fr.t; else if (c.w) c = std::abs(c.w - f->card.w) + std::abs(c.h - f->card.h) < 12 ? f->card : c; f->card = c; } f->fieldBox = e->fieldBox(); f->wholeBox = f->replayOn ? e->wholeBox() : pv::Box(); if (s.ready) f->status = "Watching " + std::to_string(s.flippers) + " flippers on the " + e->device; }
		if ((j != last && fr.t - lastSend > .1) || fr.t - lastSend > 2) {
			if (lead(f, (s.ready ? 2 : 0) + (s.score >= 0 ? 1 : 0))) {
				{ std::lock_guard<std::mutex> l(f->boxMx); pv::setReplayLook(f->replayLook); } bool heat = publish(f, j); heatWanted = heat || f->replayOn; setPage(f, f->ownHeat); } else { heatWanted = f->replayOn = f->ownReplay = f->ownHeat = false; setPage(f, false); }
			last = j; lastSend = fr.t;
		}   // resend now and then for overlays that just loaded
		bool trail = trailOn && f->leads; e->heatOn = heatWanted || trail;          // the trail needs the upper playfield too
		{ auto l = trail ? e->trail() : std::vector<std::vector<pv::Spot>>(); double L = e->flipperLength(); std::lock_guard<std::mutex> g(f->boxMx); f->trail.swap(l); f->trailL = L; }
		// A replay that started by itself makes way for the next ball. Play time runs on for a few seconds after a drain, so it has to stop first, then go up again
		if (f->autoReplay.exchange(false)) { limit = play + 2; tail = true; }
		if (s.all.play > play) { tail = tail && fr.t - rose < 1.6; rose = fr.t; if (tail) limit = s.all.play + 2; } play = s.all.play; if (play >= limit) { limit = 1e18; pv::playReplay(nullptr); }
		if (fr.t - lastLog > 30) { lastLog = fr.t; blog(LOG_INFO, "[pinball-vision] on \"%s\"%s, ball %.1f ms, flippers %.1f ms, text %.0f ms, heatmap %.1f ms, replay %.1f ms and %.0f MB, trail %.0f ms behind, frames %llu, dropped %llu+%llu, OBS lagged %u of %u, %s", sourceName(f).c_str(), f->leads ? "" : " (not on the overlay)", e->msCrop, e->msWide, e->msText, e->msField(), (double)f->msTape, f->tape.bytes() / 1048576., f->trailAge * 1000, (unsigned long long)f->seen, (unsigned long long)f->dropped, (unsigned long long)f->tapeDropped, obs_get_lagged_frames(), obs_get_total_frames(), j.c_str()); }
	}
}

// ---- Grabbing frames ----
static void collect(Filter *f, Shot &s) {
	if (!s.full) return; s.full = false; uint8_t *p; uint32_t ls;
	if (!gs_stagesurface_map(s.s, &p, &ls)) return;
	Frame fr; fr.stride = s.w * 4; fr.wide = s.wide; fr.screen = s.screen; fr.field = s.field; fr.t = s.t; fr.gen = s.gen; fr.x = s.x; fr.y = s.y; fr.px.resize((size_t)fr.stride * s.h);
	for (int y = 0; y < s.h; y++) memcpy(&fr.px[(size_t)y * fr.stride], p + (size_t)y * ls, fr.stride);
	gs_stagesurface_unmap(s.s); f->seen++;
	if (fr.screen) { { std::lock_guard<std::mutex> l(f->scMx); f->scFrame = std::move(fr); f->scFull = true; } f->scCv.notify_one(); return; }
	if (fr.field) { { std::lock_guard<std::mutex> l(f->fdMx); if (f->fdQ.size() < 6) f->fdQ.push_back(std::move(fr)); } f->fdCv.notify_one(); return; }
	if (&s >= f->tapeRing.s && &s < f->tapeRing.s + 6) { { std::lock_guard<std::mutex> l(f->tpMx); if (f->tpQ.size() < 8) f->tpQ.push_back(std::move(fr)); else f->tapeDropped++; } f->tpCv.notify_one(); return; }
	{ std::lock_guard<std::mutex> l(f->mx); if (f->q.size() < 12) f->q.push_back(std::move(fr)); else f->dropped++; }
	f->cv.notify_one();
}
static void grab(Filter *f, Filter::Ring &r, obs_source_t *target, float k, double x, double y, double w, double h, int ow, int oh, bool isWide, int gen, double t, bool screen = false) {
	if (trailOn) for (int i = 0; i < 6; i++) if (Shot &o = r.s[(r.next + i) % 6]; o.full && t - o.t > .03) collect(f, o);      // the trail has to keep up with the ball, so don't wait for all 6
	Shot &s = r.s[r.next]; r.next = (r.next + 1) % 6; collect(f, s);
	gs_texrender_t *tr = &r == &f->tapeRing ? f->tapeTr : f->tr;                // its own, or both get remade at every change of size
	gs_texrender_reset(tr); if (!gs_texrender_begin(tr, ow, oh)) return;
	vec4 c; vec4_zero(&c); gs_clear(GS_CLEAR_COLOR, &c, 0, 0); gs_ortho((float)x / k, (float)(x + w) / k, (float)y / k, (float)(y + h) / k, -100, 100);
	gs_blend_state_push(); gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO); obs_source_video_render(target); gs_blend_state_pop(); gs_texrender_end(tr);
	if (s.w != ow || s.h != oh) { gs_stagesurface_destroy(s.s); s.s = gs_stagesurface_create(ow, oh, GS_BGRA); s.w = ow; s.h = oh; }
	if (!s.s) return;
	gs_stage_texture(s.s, gs_texrender_get_texture(tr)); s.x = (int)x; s.y = (int)y; s.wide = isWide; s.screen = screen; s.field = &r == &f->fieldRing; s.gen = gen; s.t = t; s.full = true;
}
// Gold border around the card of the player who's up. Drawn on top of what the filter passes on, so the plugin never reads its own border
static void drawCard(Filter *f, obs_source_t *target) {
	pv::Box c; double since; { std::lock_guard<std::mutex> l(f->boxMx); c = f->card; since = f->cardSince; } uint32_t w = obs_source_get_base_width(target), h = obs_source_get_base_height(target); if (!c.w || !w || !h) return;
	float k = std::min(1920.f / w, 1080.f / h), a = (float)std::clamp(((obs_get_video_frame_time() - f->t0) / 1e9 - since) / .4, 0., 1.), b = 7 / k, o = 4 / k, x0 = std::max(0.f, c.x / k - o), y0 = std::max(0.f, c.y / k - o), x1 = std::min((float)w, (c.x + c.w) / k + o), y1 = std::min((float)h, (c.y + c.h) / k + o);
	gs_effect_t *e = obs_get_base_effect(OBS_EFFECT_SOLID); vec4 col; vec4_set(&col, 1, .82f, .25f, a); if (gs_framebuffer_srgb_enabled()) gs_float3_srgb_nonlinear_to_linear(col.ptr); gs_effect_set_vec4(gs_effect_get_param_by_name(e, "color"), &col);
	gs_blend_state_push(); gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);
	const float r[4][4] = {{x0, y0, x1, y0 + b}, {x0, y1 - b, x1, y1}, {x0, y0 + b, x0 + b, y1 - b}, {x1 - b, y0 + b, x1, y1 - b}};
	while (gs_effect_loop(e, "Solid")) for (auto &q : r) { gs_render_start(true); gs_vertex2f(q[0], q[1]); gs_vertex2f(q[2], q[1]); gs_vertex2f(q[0], q[3]); gs_vertex2f(q[2], q[3]); gs_render_stop(GS_TRISTRIP); }
	gs_blend_state_pop();
}
// Drawn the same way as the border, so the plugin never sees its own trail
static void drawLive(Filter *f, obs_source_t *target) {
	std::vector<std::vector<pv::Spot>> l; double L; uint32_t c; { std::lock_guard<std::mutex> g(f->boxMx); if (f->trail.empty()) return; l = f->trail; L = f->trailL; c = f->replayLook.accent; }
	uint32_t w = obs_source_get_base_width(target), h = obs_source_get_base_height(target); if (!w || !h) return;
	double age = pv::drawTrail(l, (obs_get_video_frame_time() - f->t0) / 1e9, L, std::min(1920. / w, 1080. / h), c); if (age >= 0 && age < .12) f->trailAge = f->trailAge + (age - f->trailAge) * .02;
}
// The replay and the heatmap, over everything else
static void drawShows(Filter *f, obs_source_t *target) {
	uint32_t w = obs_source_get_base_width(target), h = obs_source_get_base_height(target); if (!w || !h) return;
	if (f->ownHeat) if (auto p = ownPage(f)) {
		float k = std::min(w / 1920.f, h / 1080.f); gs_matrix_push(); gs_matrix_translate3f((w - 1920 * k) / 2, (h - 1080 * k) / 2, 0); gs_matrix_scale3f(k, k, 1); obs_source_video_render(p); gs_matrix_pop(); obs_source_release(p);
	}
	if (f->ownReplay && pv::replayPlaying()) pv::drawReplayView(f->view, w, h);
}
static void render(void *d, gs_effect_t *) {
	auto f = (Filter *)d; obs_source_t *target = obs_filter_get_target(f->self);
	if (f->fresh && f->ok && target) {
		f->fresh = false; uint32_t w = obs_source_get_base_width(target), h = obs_source_get_base_height(target);
		if (w && h) {
			float k = std::min(1920.f / w, 1080.f / h); double t = (obs_get_video_frame_time() - f->t0) / 1e9; pv::Box b, h, a; { std::lock_guard<std::mutex> l(f->boxMx); b = f->box; h = f->fieldBox; a = f->wholeBox; }
			bool srgb = gs_set_linear_srgb(false);
			if (b.w) grab(f, f->main, target, k, b.x, b.y, b.w, b.h, b.outW, b.outH, false, b.gen, t);
			if (t - f->lastWide >= .24) { f->lastWide = t; grab(f, f->main, target, k, 0, 0, 1920, 1080, 960, 540, true, 0, t); }
			else if (t - f->lastScreen >= .48) { f->lastScreen = t; grab(f, f->main, target, k, 0, 0, 1920, 1080, 1920, 1080, false, 0, t, true); }
			if (h.w && t - f->lastField >= 1.6 / 60) { f->lastField = t; grab(f, f->fieldRing, target, k, h.x, h.y, h.w, h.h, h.outW, h.outH, false, h.gen, t); }
			if (a.w) grab(f, f->tapeRing, target, k, a.x, a.y, a.w, a.h, a.w, a.h, false, a.gen, t);
			gs_set_linear_srgb(srgb);
		}
	}
	obs_source_skip_video_filter(f->self); if (trailOn && f->leads && target) drawLive(f, target); if (f->gold && target) drawCard(f, target); if (target) drawShows(f, target);
}

// ---- Settings: nothing needs configuring ----
static bool addPage(const char *page, const char *title, int w, int h, const char *own = nullptr) {
	char *file = own ? bstrdup(own) : obs_module_file(page); obs_source_t *cur = obs_frontend_get_current_scene(); obs_scene_t *scene = obs_scene_from_source(cur);
	if (file && scene) {
		char *full = os_get_abs_path_ptr(file); obs_data_t *s = obs_data_create(); obs_data_set_bool(s, "is_local_file", true); obs_data_set_string(s, "local_file", full ? full : file); obs_data_set_int(s, "width", w); obs_data_set_int(s, "height", h);
		obs_source_t *b = obs_source_create("browser_source", title, s, nullptr); if (b) { obs_scene_add(scene, b); obs_source_release(b); } obs_data_release(s); bfree(full);
	}
	obs_source_release(cur); bfree(file); return false;
}
static bool addOverlay(obs_properties_t *, obs_property_t *, void *) { return addPage("overlay.html", "Pinball stats", 460, 500); }
// Saves the stats page where the user wants it and switches the overlay to that copy, so an update can't undo their changes
static bool copyOverlay(obs_properties_t *, obs_property_t *, void *) {
	wchar_t to[1024] = L"my-overlay.html"; OPENFILENAMEW o = {sizeof(o)}; o.hwndOwner = (HWND)obs_frontend_get_main_window_handle(); o.lpstrFilter = L"Web page (*.html)\0*.html\0"; o.lpstrFile = to; o.nMaxFile = 1024;
	o.lpstrDefExt = L"html"; o.lpstrTitle = L"Save a copy of the stats overlay"; o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST; if (!GetSaveFileNameW(&o)) return false;
	std::wstring from = dataDir() + L"\\overlay.html"; char path[4096]; os_wcs_to_utf8(to, 0, path, sizeof(path)); for (char *c = path; *c; c++) if (*c == '\\') *c = '/';
	if (_wcsicmp(from.c_str(), to) == 0) return false;
	if (!CopyFileW(from.c_str(), to, FALSE)) { blog(LOG_WARNING, "[pinball-vision] couldn't save the overlay copy to %s, error %lu", path, GetLastError()); MessageBoxW(o.hwndOwner, L"Couldn't save the copy there. Try a different folder.", L"Pinball Vision", MB_ICONWARNING); return false; }
	struct Ctx { const char *path; std::wstring from; int n; } c{path, from, 0};
	obs_enum_sources([](void *p, obs_source_t *src) {
		auto c = (Ctx *)p; const char *id = obs_source_get_unversioned_id(src); if (!id || strcmp(id, "browser_source")) return true;
		obs_data_t *set = obs_source_get_settings(src); wchar_t b[MAX_PATH];
		if (obs_data_get_bool(set, "is_local_file") && GetFullPathNameW(wide(obs_data_get_string(set, "local_file")).c_str(), MAX_PATH, b, nullptr) && !_wcsicmp(b, c->from.c_str())) { obs_data_set_string(set, "local_file", c->path); obs_source_update(src, set); c->n++; }
		obs_data_release(set); return true;
	}, &c);
	if (!c.n) addPage("overlay.html", "Pinball stats", 460, 500, path);
	blog(LOG_INFO, "[pinball-vision] the overlay now uses %s", path); return false;
}
static int CALLBACK addFont(const LOGFONTW *f, const TEXTMETRICW *, DWORD, LPARAM p) { if (f->lfFaceName[0] != L'@') ((std::set<std::wstring> *)p)->insert(f->lfFaceName); return 1; }
static void lookProps(obs_properties_t *p) {
	auto g = obs_properties_create(); obs_properties_add_color(g, "look_accent", "Accent color"); obs_properties_add_color(g, "look_background", "Background color"); obs_properties_add_color(g, "look_text", "Text color");
	auto o = obs_properties_add_int_slider(g, "look_opacity", "Stats background opacity", 0, 100, 1); obs_property_int_set_suffix(o, "%");
	auto l = obs_properties_add_list(g, "look_font", "Font", OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING); obs_property_list_add_string(l, "Standard", "");
	std::set<std::wstring> fonts; LOGFONTW q = {}; q.lfCharSet = DEFAULT_CHARSET; HDC dc = GetDC(nullptr); EnumFontFamiliesExW(dc, &q, addFont, (LPARAM)&fonts, 0); ReleaseDC(nullptr, dc);
	for (auto &w : fonts) { char b[256]; os_wcs_to_utf8(w.c_str(), 0, b, 256); obs_property_list_add_string(l, b, b); }
	for (auto t : {std::pair("look_left", "Words for \"Left outlane\""), {"look_center", "Words for \"Center\""}, {"look_right", "Words for \"Right outlane\""}, {"look_title", "Words for \"Drain replay\""}}) obs_properties_add_text(g, t.first, t.second, OBS_TEXT_DEFAULT);
	obs_properties_add_button(g, "look_copy", "Save a copy of the stats overlay to customize", copyOverlay);
	obs_properties_add_group(p, "look", "Appearance", OBS_GROUP_NORMAL, g);
}
static obs_properties_t *props(void *d) {
	auto f = (Filter *)d; auto p = obs_properties_create(); std::string s; { std::lock_guard<std::mutex> l(f->boxMx); s = f->status; }
	obs_properties_add_text(p, "status", s.c_str(), OBS_TEXT_INFO); obs_properties_add_button(p, "overlay", "Add the stats overlay to this scene", addOverlay);
	std::string twins; { std::lock_guard<std::mutex> l(allMx); for (auto x : all) if (x != f && active(x)) twins += (twins.empty() ? "" : ", ") + sourceName(x); }
	if (!twins.empty()) {
		auto w = obs_properties_add_text(p, "twin_warning", ("Pinball Vision is also on: " + twins + ". Keep it only on the scene that shows the playfield and the score, and remove the others. Each one uses the graphics card, and the overlay can show only one of them.").c_str(), OBS_TEXT_INFO);
		obs_property_text_set_info_type(w, OBS_TEXT_INFO_WARNING);
	}
	if (f->heatInView) {
		auto w = obs_properties_add_text(p, "heat_warning", "A replay or heatmap source is in the scene that this filter watches, where it hides the game from the plugin. Remove that source. Then turn on the replay or the heatmap below, and the plugin shows it without a source.", OBS_TEXT_INFO);
		obs_property_text_set_info_type(w, OBS_TEXT_INFO_WARNING);
	}
	obs_properties_add_bool(p, "own_replay", "Drain replay"); obs_properties_add_bool(p, "own_heatmap", "Ball heatmap");
	auto a = obs_properties_add_list(p, "after", "After a drain", OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(a, "Wait for my hotkey", 0); obs_property_list_add_int(a, "Play the replay", 1); obs_property_list_add_int(a, "Show the heatmap", 2);
	obs_property_set_modified_callback(a, [](obs_properties_t *p, obs_property_t *, obs_data_t *s) {      // what plays by itself has to be on, so tick its box and lock it
		int n = 1; for (auto k : {"own_replay", "own_heatmap"}) { bool on = obs_data_get_int(s, "after") == n++; if (on) obs_data_set_bool(s, k, true); obs_property_set_enabled(obs_properties_get(p, k), !on); } return true; });
	obs_properties_add_text(p, "keys", "Set the hotkeys in Settings > Hotkeys. Search for Pinball Vision.", OBS_TEXT_INFO);
	auto l = obs_properties_add_list(p, "show", "Show stats for", OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(l, "This ball", 0); obs_property_list_add_int(l, "This player", 1); obs_property_list_add_int(l, "This game", 2); obs_property_list_add_int(l, "Everything since the last reset", 3);
	auto g = obs_properties_create(); for (auto &q : PARTS) obs_properties_add_bool(g, (std::string("part_") + q.key).c_str(), q.label);
	obs_properties_add_group(p, "parts", "Show on the stats overlay", OBS_GROUP_NORMAL, g); lookProps(p);
	auto c = obs_properties_add_bool(p, "gold", "Gold border around the card of the player who is up"); obs_property_set_long_description(c, "Works with Matchplay cards and other cards that show \"Player #1\". The cards must be in the scene or video that this filter is on.");
	obs_properties_add_button(p, "reset", "Reset the stats", [](obs_properties_t *, obs_property_t *, void *d) { ((Filter *)d)->wantReset = true; return false; });
	auto u = pv::updateState(); auto say = [&](const std::string &t) { obs_properties_add_text(p, "update_status", t.c_str(), OBS_TEXT_INFO); };
	auto check = [&] { obs_properties_add_button(p, "update", "Check for updates", [](obs_properties_t *, obs_property_t *, void *d) { pv::updateCheck(((Filter *)d)->self); obs_source_update_properties(((Filter *)d)->self); return false; }); };
	switch (u.step) {
	case pv::UpdateStep::Idle: { auto n = pv::updateNote(); say(n.empty() ? "Version " PV_VERSION : n + " You have " PV_VERSION "."); check(); break; }
	case pv::UpdateStep::Checking: say("Checking for updates..."); break;
	case pv::UpdateStep::Newest: say("Version " PV_VERSION " is the newest version."); check(); break;
	case pv::UpdateStep::Available: say("Version " + u.version + " is available. You have " PV_VERSION ".");
		obs_properties_add_button(p, "update", ("Update to " + u.version + " when OBS closes").c_str(), [](obs_properties_t *, obs_property_t *, void *d) { pv::updateDownload(((Filter *)d)->self); obs_source_update_properties(((Filter *)d)->self); return false; }); break;
	case pv::UpdateStep::Downloading: say("Downloading version " + u.version + ", " + std::to_string(u.percent) + "%"); break;
	case pv::UpdateStep::Ready: say("Version " + u.version + " will install when you close OBS. If you open OBS again right away, it can take one more restart."); break;
	case pv::UpdateStep::Failed: say(u.error + " You can download the newest version from <a href=\"https://github.com/edgiardina/pinball-vision/releases/latest\">github.com/edgiardina/pinball-vision</a>."); check(); break;
	}
	return p;
}

static void *create(obs_data_t *set, obs_source_t *src) {
	auto f = new Filter; f->self = src; f->show = (int)obs_data_get_int(set, "show"); readShows(f, set); f->view = pv::newReplayView(); f->parts = readParts(set); f->gold = obs_data_get_bool(set, "gold"); readLook(f, set); f->t0 = obs_get_video_frame_time();
	obs_enter_graphics(); f->tr = gs_texrender_create(GS_BGRA, GS_ZS_NONE); f->tapeTr = gs_texrender_create(GS_BGRA, GS_ZS_NONE); obs_leave_graphics();
	{ std::lock_guard<std::mutex> l(allMx); all.push_back(f); }
	f->th = std::thread(work, f); return f;
}
static void destroy(void *d) {
	auto f = (Filter *)d; { std::lock_guard<std::mutex> l(f->mx); f->stop = true; } f->cv.notify_all(); f->th.join();
	{ std::lock_guard<std::mutex> l(allMx); all.erase(std::remove(all.begin(), all.end(), f), all.end()); }
	setPage(f, false); pv::freeReplayView(f->view);
	obs_enter_graphics(); for (auto *r : {&f->main, &f->fieldRing, &f->tapeRing}) for (auto &s : r->s) gs_stagesurface_destroy(s.s); gs_texrender_destroy(f->tr); gs_texrender_destroy(f->tapeTr); obs_leave_graphics(); delete f;
}
bool obs_module_load(void) {
	pv::updateCleanup();
	static obs_source_info i = {};
	i.id = "pinball_vision_filter"; i.type = OBS_SOURCE_TYPE_FILTER; i.output_flags = OBS_SOURCE_VIDEO;
	i.get_name = [](void *) { return "Pinball Vision"; }; i.create = create; i.destroy = destroy; i.video_render = render; i.get_properties = props;
	i.get_defaults = [](obs_data_t *d) { obs_data_set_default_int(d, "show", 2); pv::Look k; obs_data_set_default_int(d, "look_accent", k.accent); obs_data_set_default_int(d, "look_background", k.back); obs_data_set_default_int(d, "look_text", k.text); obs_data_set_default_int(d, "look_opacity", 91); for (auto &p : PARTS) obs_data_set_default_bool(d, (std::string("part_") + p.key).c_str(), p.on); }; i.update = [](void *d, obs_data_t *s) { ((Filter *)d)->show = (int)obs_data_get_int(s, "show"); readShows((Filter *)d, s); ((Filter *)d)->parts = readParts(s); ((Filter *)d)->gold = obs_data_get_bool(s, "gold"); readLook((Filter *)d, s); };
	i.video_tick = [](void *d, float) { ((Filter *)d)->fresh = true; };
	obs_register_source(&i); pv::registerReplaySource();
	keys[0] = obs_hotkey_register_frontend(keyNames[0], "Pinball Vision: play or stop the drain replay", replayKey, nullptr);
	keys[1] = obs_hotkey_register_frontend(keyNames[1], "Pinball Vision: show or hide the ball heatmap", heatKey, nullptr);
	keys[2] = obs_hotkey_register_frontend(keyNames[2], "Pinball Vision: turn the live ball trail on or off", trailKey, nullptr);
	obs_frontend_add_save_callback(saveKeys, nullptr); blog(LOG_INFO, "[pinball-vision] version %s loaded", PV_VERSION); return true;
}
void obs_module_unload(void) { pv::playReplay(nullptr); { std::lock_guard<std::mutex> l(lastMx); lastReplay.reset(); obs_weak_source_release(lastFrom); lastFrom = nullptr; } pv::updateFinish(); }

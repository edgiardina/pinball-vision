// The ball's last half second, for drawing on live video. The heatmap and the replay wait until a track is finished before
// they trust it. There's no time for that here, so a track has to move like a ball before it's shown at all.
// Every function may be called from any thread.
#pragma once
#include <map>
#include <memory>
#include <mutex>
#include <vector>
#include "engine.h"

namespace pv {
class Trail {
public:
	static constexpr double KEEP = .8;                                       // seconds
	// The tracks that are still being followed. up = from the slower look at the upper playfield
	void note(const std::vector<std::shared_ptr<Track>> &live, double f, double L, bool up) {
		std::lock_guard<std::mutex> g(mx);
		for (auto &t : live) {
			if (t->q.back().f < f) continue;
			auto i = shown.find(t); if (i == shown.end()) { if (!moves(*t, f, L, up)) continue; i = shown.insert({t, {}}).first; }
			auto &o = i->second; o.clear(); for (auto &p : t->q) if (p.f > f - KEEP * 60) o.push_back({p.f / 60, p.x, p.y, !up});
		}
		for (auto i = shown.begin(); i != shown.end();) if (i->second.empty() || std::abs(f / 60 - i->second.back().t) > KEEP) i = shown.erase(i); else ++i;
	}
	std::vector<std::vector<Spot>> lines() const { std::lock_guard<std::mutex> g(mx); std::vector<std::vector<Spot>> o; for (auto &i : shown) o.push_back(i.second); return o; }
	void clear() { std::lock_guard<std::mutex> g(mx); shown.clear(); }
private:
	// Lamps that flash one after the other can link up too, but they jump around. A ball goes somewhere
	static bool moves(const Track &t, double f, double L, bool up) {
		std::vector<const Pt *> q; for (auto &p : t.q) if (p.f > f - 30) q.push_back(&p);
		if (q.size() < (up ? 3u : 4u)) return false;
		double way = 0, sure = 0; for (size_t i = 1; i < q.size(); i++) way += std::hypot(q[i]->x - q[i - 1]->x, q[i]->y - q[i - 1]->y); for (auto *p : q) sure += p->s;
		double gone = std::hypot(q.back()->x - q[0]->x, q.back()->y - q[0]->y); return gone > (up ? 1. : .6) * L && way < 1.5 * gone && sure / q.size() > .45;
	}
	mutable std::mutex mx; std::map<std::shared_ptr<Track>, std::vector<Spot>> shown;
};
}

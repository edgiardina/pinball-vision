// Where the ball spent its time: follows it above the flipper region too, and turns one ball into a still picture plus a heat grid.
// Every public function may be called from any thread.
#pragma once
#include <functional>
#include <unordered_map>
#include "engine.h"
#include "trail.h"
namespace pv {
class Heat {
public:
	Heat(const std::wstring &dir, bool gpu);
	~Heat();
	void aim(const Arm &l, const Arm &r, const std::vector<Arm> &all, int splitY, bool moved);   // the flippers were found, or found again somewhere else
	Box box() const;                                                         // region above the one the engine already watches, w == 0 until known
	std::vector<Spot> path(double from, double to) const;                    // the moving ball, the last 20 seconds at most
	Box whole() const;                                                       // the whole playfield picture, for the replay
	void feed(const uint8_t *bgra, int stride, double t, int gen);           // that region, about 30 times a second
	void add(const Track &t, double step);                                   // a finished track, step = frames between looks
	void screen(const uint8_t *bgra, int stride, double t);                  // 1920x1080 with the flippers in view, for the picture
	void ballEnd(double t, int player, int ball);
	void drain(double t, const std::string &side, int player, int ball);
	std::string take(double now);                                            // JSON for the last drain, once. Empty if there's nothing new
	std::atomic<double> ms{0}; Trail *trails = nullptr;
private:
	struct Step { float t, x0, y0, x, y, w; bool moves; };
	struct End { double t; int player, ball; };
	struct Snap { double t; std::vector<uint8_t> px; };
	struct Want { double t, from; std::string side; int player, ball; };
	void findPanel();
	mutable std::mutex mx; std::mutex fmx;                                   // fmx guards what only feed() uses
	std::wstring dir; bool gpu;
	Arm l, r; double L = 0, xa = 0, xb = 0; int splitY = 0;
	Box bx; struct { int x = 0, y = 0, w = 0, h = 0; } panel;                // panel = the part of the video that shows the playfield camera
	std::vector<float> sum; int sums = 0; bool sure = false;
	std::deque<Spot> spots; std::vector<Step> steps; std::deque<End> ends; std::deque<Snap> snaps; std::unique_ptr<Want> want;
	std::unordered_map<int, double> idle; double watched = 0;                // seconds of hits per 16 px cell that never became a moving ball
	std::unique_ptr<Net> net; int netGen = -1; double lastRun = -1;
	struct Gray { double t; std::vector<float> g; }; std::deque<Gray> grays;
	std::vector<std::shared_ptr<Track>> tracks, live;
};
}

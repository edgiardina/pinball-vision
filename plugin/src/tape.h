// The last few seconds of the playfield, kept as JPEGs in memory for the replay. Has a hard size limit.
#pragma once
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "engine.h"
struct IWICImagingFactory;
namespace pv {
// Windows' own JPEG codec. Make one per thread, on that thread.
class Jpeg {
public:
	Jpeg(); ~Jpeg();
	bool pack(const uint8_t *bgra, int stride, int w, int h, std::vector<uint8_t> &out);
	bool unpack(const std::vector<uint8_t> &in, int w, int h, std::vector<uint8_t> &bgra);
private:
	IWICImagingFactory *wic = nullptr; bool com = false; std::vector<uint8_t> bgr;
};
struct Still { double t = 0; int x = 0, y = 0, w = 0, h = 0; std::vector<uint8_t> jpg; };
class Tape {
public:
	void add(Still &&s);                                                     // drops the oldest once it's over SECONDS or BYTES
	std::vector<Still> cut(double from, double to) const;
	size_t bytes() const; size_t count() const; void clear();
	static constexpr double SECONDS = 10; static constexpr size_t BYTES = 120u << 20;
private:
	mutable std::mutex mx; std::deque<Still> q; size_t n = 0;
};
// One drain, ready to play
struct Replay {
	std::vector<Still> frames; std::vector<Spot> path;                       // path is in pixels of the picture
	std::vector<V2> cam, line;                                              // where the camera looks and the smoothed path, at even steps
	 double from = 0, start = 0, end = 0, stop = 0, L = 50; int w = 0, h = 0; std::string title, line1, line2;
	V2 at(double t) const; bool seen(double t) const; V2 look(double t) const, ball(double t) const;
	static std::shared_ptr<Replay> make(const Tape &tape, std::vector<Spot> path, double end, double L, const std::string &player, const std::string &drain, std::string &why);   // null if the ball wasn't followed well enough
};
}

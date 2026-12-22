// Reads the text on screen and works out score, player up and ball number from it.
#pragma once
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "net.h"
namespace pv {
struct Text { double x0, x1, y, r, ry, h; std::string s; float conf; };        // r, ry: middle of the right edge
class TextReader {
public:
	TextReader(const std::wstring &dir, bool gpu);
	std::vector<Text> read(const uint8_t *bgra, int stride);                 // 1920x1080
	double ms = 0; int skipped = 0, reads = 0;
private:
	struct Quad { double cx, cy, ux, uy, hw, hh; };
	struct Old { Quad q; std::vector<uint8_t> thumb; Text t; };
	Net find; std::unique_ptr<Net> rd[2]; std::vector<std::string> chars; std::vector<Old> old;
};
// One spot on screen that shows a number
struct Place {
	double r, y, h; long long cur = -1, cand = -1, before = 0, was = 0; int n = 0, up = 0, down = 0, dips = 0, seen = 0; double last = -1e9, lastSeen = 0, first = 0; std::vector<long long> low;
	long long read(long long v, double t, bool ended);                                   // points gained, 0 if it restarted lower, -1 if nothing changed
	bool steady(double t) const { return t - lastSeen < 12 && seen > .7 * (t - first) && seen > 6; }   // on screen most of the time, not a pop-up
	bool isScore() const { return up >= 3 && up >= 3 * down && up >= 4 * dips && cur >= 100; }
};
class Board {
public:
	std::function<void(long long points, double t)> onPoints;
	std::function<void(const std::string &what, double t)> onEvent;          // "saved", "bonus", "ball", "player", "newgame", "lower"
	int ball = 0, player = 0; bool turned = false; long long score = -1;
	void feed(const std::vector<Text> &x, double t, double px0, double px1, double py0, bool ballEnded);
	bool tracking() const { return active >= 0; }
private:
	void number(double t);
	std::vector<Place> P; int active = -1, bc = 0, bn = 0, bonusN = 0; double bonusT = -1e9, savedT = -1e9, bonusSeen = -1e9; bool endedSince = false; double endT = -1e9; int numCand = 0, numN = 0;
};
}

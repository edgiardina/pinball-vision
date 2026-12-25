// Reads the text on screen and works out score, player up and ball number from it.
#pragma once
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "net.h"
namespace pv {
struct Text { double x0, x1, y, r, ry, h; std::string s; float conf; bool reel = false, moved = false; };        // r, ry: middle of the right edge
class TextReader {
public:
	TextReader(const std::wstring &dir, bool gpu);
	std::vector<Text> read(const uint8_t *bgra, int stride, double skip0 = 0, double skip1 = 0);      // 1920x1080. skip = left and right side of the playfield, no reels there
	double ms = 0; int skipped = 0, reads = 0;
private:
	struct Quad { double cx, cy, ux, uy, hw, hh; };
	// The score reels of an older game: single digits in a row with wide gaps. Too far apart for the text model to see one number, and often too small for it to see at all
	struct Reels { double x, y, dx, dy, h; int n, seen, last, more[2] = {}, looked[2] = {}, digits[2] = {}, tries = 0, good = 0, moved = 0, zeros = 0, tail = 0; bool fixed = false, shifted = false; int rough = 0, hold = 0; std::string was; };       // good = how many of the tries gave a clean number                   // middle of the first digit, step to the next one
	struct Dot { double x, y, h; int n, last; }; std::vector<Dot> dots;       // places where a single digit was seen
	std::vector<Reels> reels; int looks = 0, tile = 0, closeN = 0; size_t tested = 0;
	void findText(const uint8_t *px, int stride, double x0, double y0, double zoom, std::vector<Quad> &Q);
	std::string readBox(const uint8_t *px, int stride, const Quad &q, float &conf);
	void findReels(const std::vector<Text> &x, double skip0, double skip1);
	Text readReels(const uint8_t *px, int stride, const Reels &r);
	std::string runReader(Net &n, float &conf, bool digits = false);
	struct Old { Quad q; std::vector<uint8_t> thumb; Text t; };
	Net find; std::unique_ptr<Net> rd[2]; std::vector<std::string> chars; std::vector<Old> old;
};
// One spot on screen that shows a number
struct Place {
	double r, y, h; bool reel = false; int len = 0; long long cur = -1, cand = -1, before = 0, was = 0; int n = 0, up = 0, down = 0, dips = 0, seen = 0; double last = -1e9, lastSeen = 0, first = 0; std::vector<long long> low;
	long long full = 0, leap = 0; int rolled = 0, rolling = 0, hit = 0, miss = 0, zeros = 0; bool dark = false, reset = false;      // for score reels, see roll()
	long long roll(long long v, long long M, bool light);
	long long read(long long v, double t, bool ended);                                   // points gained, 0 if it restarted lower, -1 if nothing changed
	bool steady(double t, double part = .7) const { return t - lastSeen < 12 && seen > part * (t - first) && seen > 6; }   // on screen most of the time, not a pop-up
	bool isScore() const { return up >= 3 && up >= 3 * down && up >= 4 * dips && cur >= 100; }
};
class Board {
public:
	std::function<void(long long points, double t)> onPoints;
	std::function<void(const std::string &what, double t)> onEvent;          // "saved", "bonus", "ball", "player", "newgame", "lower"
	int ball = 0, player = 0; bool turned = false; long long score = -1, bigWas = -1; int count = 0;                // count = players with their own display, as far as we've seen
	void feed(const std::vector<Text> &x, double t, double px0, double px1, double py0, bool ballEnded);
	bool tracking() const { return active >= 0; }
private:
	void number(double t); std::vector<int> group(double t, bool loose) const, layout(double t) const; bool layout0(double t) const; void guessNext(double t), told(int player, double t, double within); int biggest(const std::vector<Text> &x, double px0, double px1, long long &value) const;
	std::vector<Place> P; int active = -1, bc = 0, bn = 0, bonusN = 0; double bonusT = -1e9, savedT = -1e9, saveT = -1e9, bonusSeen = -1e9; bool endedSince = false; double endT = -1e9; int numCand = 0, numN = 0, guess = -1, guessed = 0, top = 0, said = 0, saidN = 0, toldP = 0, most = 0; double saidT = -1e9, reelT = -1e9; int reelN = 0; double guessT = -1e9; bool drained = false;
	mutable std::vector<int> four;                                            // the last complete 2 x 2 or 1 x 4 set of displays
};
}

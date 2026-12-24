// Watches pinball video and reports flips and drains. Finds the flippers itself, nothing to configure.
// No OBS code in here, so the same engine runs in the plugin and in the command line test tool.
//
// Coordinates are "canvas" pixels: the video scaled to fit 1920x1080, anchored top left.
// Times are seconds, frame times inside the tracker are in 60ths of a second.
#pragma once
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "light.h"
#include "nudge.h"
#include "state.h"

namespace pv {
struct V2 { double x = 0, y = 0; };
struct Box { int x = 0, y = 0, w = 0, h = 0, outW = 0, outH = 0, gen = 0; };   // region the ball model wants, and the size to scale it to
struct Hit { double s; V2 p, tip; int f; double t; };
struct Arm { V2 p, low, high; double L = 0, rest = 0, up = 0, score = 0; int n = 0; bool moves = false; };
struct Pt { double f, x, y, s; int idx; };
struct Spot { double t, x, y; bool low; };                                    // where the ball was, low = seen by the every-frame tracker at the flippers
struct Track { std::vector<Pt> q; bool judged = false, ball = false; };     // ball = it moved like one, or is where one stopped
struct Event { std::string type, side; double t = 0; int player = 0; };                          // type: "flip", "drain", "ready", "lost", "over" or "goes on" for the drain at `t`, and "save light" with side "on" or "off", and "nudge" with the inches the game moved

struct Tally { int flipsL = 0, flipsR = 0, saves = 0, nudges = 0; std::map<std::string, int> drains; long long points = 0; double play = 0; int drainTotal() const; void add(const Tally &o, int sign = 1); };
struct Stats {
	Tally ballT, game, all; std::map<int, Tally> players;                     // everything is always counted, "show" only picks what the overlay gets
	int lastBallFlips = 0, flippers = 0, player = 1, ball = 0; long long score = -1;
	std::string lastDrain; bool ready = false;
	std::map<int, long long> scores; std::map<int, std::string> names;       // by player number, names come from a tournament overlay on the stream
	void each(const std::function<void(Tally &)> &f);
	std::string json(int show = 3) const;                                    // 0 this ball, 1 this player, 2 this game, 3 everything
};

class TextReader; class Board; class Cards;
class Net; class Heat; class Trail;
// Adds each hit to the track it continues, or starts a new one. `reach` is in flipper lengths, `back` is how many points to take the speed from.
void linkHits(std::vector<std::shared_ptr<Track>> &live, std::vector<std::shared_ptr<Track>> &tracks, const std::vector<Pt> &d, double f, double L, double reach, size_t back);
class Engine {
public:
	Engine(const std::wstring &dataDir, bool gpu);
	~Engine();
	static bool loadRuntime(const std::wstring &dllDir, std::string &err);

	Box box() const;                                                         // w == 0 until the flippers are found
	void feedCrop(const uint8_t *bgra, int stride, double t, int gen);       // every frame, call before feedWide for the same frame
	void feedWide(const uint8_t *bgra, int stride, double t);                // 960x540, about 4 times a second
	void feedScreen(const uint8_t *bgra, int stride, double t);              // 1920x1080, about twice a second
	std::vector<Spot> path(double from, double to) const;                    // only while heatOn
	std::vector<std::vector<Spot>> trail() const;                            // the last moments of each ball that moves right now, one line per track. Upper playfield only while heatOn
	double flipperLength() const;
	Box wholeBox() const;                                                    // the whole playfield, for the replay
	Box fieldBox() const;                                                    // the playfield above box(), for the heatmap. w == 0 until known
	void feedField(const uint8_t *bgra, int stride, double t, int gen);      // that region at 30 frames a second, only needed for the heatmap. Can have its own thread
	void finish();                                                           // end of file: settle what's still pending
	void reset();
	Stats stats() const;
	Box upCard() const;                                                      // the card of the player who's up, w == 0 if there's none or we aren't sure who it is
	std::vector<Arm> arms() const;
	std::function<void(const Event &)> onEvent;
	std::function<void(const std::string &)> onHeat;                         // picture and heat grid of a ball as JSON, soon after its drain. Called from feedScreen
	std::atomic<bool> heatOn{false};                                         // off = no work for the heatmap at all
	double msField() const;
	double msCrop = 0, msWide = 0, msText = 0, msNudge = 0;                                           // running averages
	std::string device;
	Nudge nudge; std::deque<double> nudgeTimes;
	GameState state; SaveLight light, tint; bool lightOn = false; int shownPlayer = 0, shownBall = 0, lightGen = -1;

private:
	struct Watch;                                                            // per-flipper up/down reader
	void regroup(double t);
	bool visible(double t) const;
	void link(std::vector<Pt> &d, double f); void extend(const std::vector<Pt> &weak, double f);
	bool inPlay(double f);
	void judge(double f, bool end);
	bool passes(const Track &t, std::string &side) const;
	void chain(std::vector<Arm> &l, std::vector<Arm> &r) const;
	void readFlippers(const std::vector<float> &gray, double t);
	void teachFlippers(const std::vector<Hit> &h, double t);
	void flip(int side, double t);
	void newBall(double since);
	void unsave(double t);
	bool playing(double t) const;
	void emit(const std::string &type, const std::string &side, double t, int player = 0);

	mutable std::mutex mx;
	Box bx;
	Stats st;
	std::vector<Arm> cur;
	Arm left, right;
	bool have = false;
	std::unique_ptr<Net> wide, ball;
	std::wstring dir;
	bool gpu;
	std::deque<Hit> hits;
	std::deque<std::pair<int, double>> wideTimes;
	int wideN = 0, cropN = 0;
	double lastSeen = -1e9;
	struct Gray { double t; std::vector<float> g; };
	std::deque<Gray> grays;
	std::vector<std::shared_ptr<Track>> tracks, live;
	struct Cand { double f; std::string side; };
	std::deque<Cand> pending;
	std::vector<std::unique_ptr<Watch>> watch;
	std::unique_ptr<Trail> trails; std::unique_ptr<Heat> heat; std::atomic<double> flippersAt{-1e9};        // last time both flippers were in view
	std::unique_ptr<TextReader> reader; std::unique_ptr<Board> board; std::unique_ptr<Cards> cards; std::map<int, Box> cardAt; int screens = 0; std::recursive_mutex smx;
	std::map<int, int> ballOf; bool freshGame = false;                       // ball number per player, counted from the start of the game if the screen doesn't say
	std::deque<double> saves, drainTimes; std::atomic<bool> ended{false}, screenKnown{false}; std::atomic<double> ballSeen{-1e9}, ballMaybe{-1e9};   // maybe = something ball-like, which can be a lamp
	 std::atomic<double> endAt{-1e9}; double bonusAt = -1, lastScreen = -1, readyAt = -1; bool playerKnown = false;
	struct { double t = -1e9; std::string side; int player = 0; } lit;        // the last ball we counted as saved because of the light
	std::deque<double> recent[2];                                            // recent flip times, left and right
};
}

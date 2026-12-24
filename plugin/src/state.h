// Where the game is, worked out from several clues: the ball, the flippers and the game's own display.
// None of them is reliable alone. A drained ball can come back, and most displays don't say so in a way we can read.
#pragma once
#include <deque>
#include <functional>
#include <mutex>

namespace pv {
class GameState {
public:
	enum Phase { Waiting, Playing, Drained, Saved, Over };                  // Drained = a ball went down, but we don't know yet if the turn is over
	std::function<void(Phase, double)> onChange;                            // with the time of the drain it's about
	Phase phase() const { std::lock_guard<std::mutex> l(mx); return p; }

	// `missed` = we never saw it go down, only the bonus screen, which can belong to a ball that ended a while ago
	void drain(double t, double now, bool missed) { set(Drained, t, missed); tick(now); }
	void saved(double t) { set(Saved, t, false); tell(Saved, t); }
	void display(double t) { note(signs, t); }                              // bonus, next ball, next player
	void saveText(double t) { note(backs, t); }                             // the display says something about a save
	void saveLight(double t) { note(lights, t); }                           // the ball save light blinks
	// The light says the ball that drained at `t` comes back, and the display doesn't say otherwise so far
	bool saves(double t, double now) const { std::lock_guard<std::mutex> l(mx); return any(lights, t - GRACE, t + .5) && !any(signs, t + .5, now); }
	void flip(double t) { note(flips, t); }
	void ball(double t) { note(balls, t); std::lock_guard<std::mutex> l(mx); if (p != Drained && !(p == Over && t < at + 1)) p = Playing; }
	void tick(double now) {
		Phase q; double t;
		{
			std::lock_guard<std::mutex> l(mx); q = p; t = at;
			if (p == Drained) {
				double end = missed ? now : at + QUIET;
				if (!missed && any(signs, at + .5, now)) q = Over;
				else if (any(lights, at - GRACE, at + .5)) q = Playing;                                                    // only before the drain, the next ball gets its own ball save
				else if (any(flips, at + 2.8, end) || any(balls, at + 1, end) || any(backs, at - 1, end)) q = Playing;     // players do flip right after a drain, but rarely 3 seconds later
				else if (now >= at + QUIET) q = Over;
				if (q != p) open = q == Playing;
			} else if (open && !missed && any(signs, at + .5, at + 10)) q = Over;                                         // it looked like the ball came back, but the display says it's over
			if (q == p && !(open && q == Over)) return;
			p = q; if (q == Over) open = false;
		}
		tell(q, t);
	}
private:
	static constexpr double QUIET = 6, GRACE = 3.5;                         // games still save a ball for a few seconds after the light goes out
	using List = std::deque<double>;
	static bool any(const List &l, double a, double b) { for (double t : l) if (t >= a && t <= b) return true; return false; }
	void note(List &l, double t) { std::lock_guard<std::mutex> g(mx); l.push_back(t); while (l.size() > 600) l.pop_front(); }
	void set(Phase q, double t, bool m) { std::lock_guard<std::mutex> l(mx); p = q; at = t; missed = m; open = false; }
	void tell(Phase q, double t) { if (onChange) onChange(q, t); }
	mutable std::mutex mx; Phase p = Waiting; double at = -1e9; bool missed = false, open = false;
	List signs, backs, lights, flips, balls;
};
}

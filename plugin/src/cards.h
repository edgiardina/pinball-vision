// Finds the players' cards in a tournament overlay on the stream (Matchplay and the like), so the player who's up can get a border.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "text.h"
namespace pv {
struct Card { double x = 0, y = 0, w = 0, h = 0; std::string name; double seen = -1e9; };
class Cards {
public:
	void feed(const std::vector<Text> &x, const uint8_t *bgra, int stride, double t, double px0, double px1);      // px0 to px1 = the playfield, nothing in there is a card
	std::map<int, Card> players;                                             // by player number, only cards seen lately
private:
	double last = -1e9;
};
}

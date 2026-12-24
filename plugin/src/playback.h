// The drain replay: an OBS source that plays the last seconds before a drain in slow motion, and follows the ball.
#pragma once
#include <memory>
#include "tape.h"
namespace pv {
// The Appearance settings. Colors are 0xAABBGGRR like OBS has them, and an empty text means the standard one
struct Look { uint32_t accent = 0xff2b47e8, back = 0xff1c1714, text = 0xffe6f1f5; std::string font, title, left, center, right; };
void setReplayLook(const Look &l);
void registerReplaySource();
// The same picture drawn by a filter on top of its own video, so nobody has to add the source
struct Source; Source *newReplayView(); void freeReplayView(Source *s);
void drawReplayView(Source *s, double w, double h);                          // inside the filter's render, fitted in w x h
void playReplay(std::shared_ptr<Replay> r);                                  // null stops it
bool replayPlaying();
// Draws the live trail over the video, inside a filter's render. now and the times in `lines` are seconds, k is 1920x1080 pixels per source pixel.
// Returns how old the newest look at a ball is, or -1 if there's nothing to draw
double drawTrail(const std::vector<std::vector<Spot>> &lines, double now, double L, double k, uint32_t accent);
}

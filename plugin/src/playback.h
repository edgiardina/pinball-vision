// The drain replay: an OBS source that plays the last seconds before a drain in slow motion, and follows the ball.
#pragma once
#include <memory>
#include "tape.h"
namespace pv {
// The Appearance settings. Colors are 0xAABBGGRR like OBS has them, and an empty text means the standard one
struct Look { uint32_t accent = 0xff2b47e8, back = 0xff1c1714, text = 0xffe6f1f5; std::string font, title, left, center, right; };
void setReplayLook(const Look &l);
void registerReplaySource();
void playReplay(std::shared_ptr<Replay> r);                                  // null stops it
bool replayPlaying();
}

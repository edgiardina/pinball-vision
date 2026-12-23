// The drain replay: an OBS source that plays the last seconds before a drain in slow motion, and follows the ball.
#pragma once
#include <memory>
#include "tape.h"
namespace pv {
void registerReplaySource();
void playReplay(std::shared_ptr<Replay> r);                                  // null stops it
bool replayPlaying();
}

// Checks GitHub for a newer release, only when the user asks, and installs it after OBS closes.
#pragma once
#include <string>
namespace pv {
enum class UpdateStep { Idle, Checking, Newest, Available, Downloading, Ready, Failed };
struct UpdateState { UpdateStep step = UpdateStep::Idle; std::string version, error; int percent = 0; };
UpdateState updateState();
void updateCheck(void *source);        // obs_source_t whose settings window should refresh
void updateDownload(void *source);
void updateCleanup();                  // call when OBS loads the plugin: deletes what's left over from earlier updates
std::string updateNote();              // what became of the last update, empty if there's nothing to say
void updateFinish();                   // call when OBS unloads the plugin: starts the installer if one is ready
}

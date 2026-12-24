// Test tool: prints the text the C++ reader sees, twice a second. Score reels get 10 added to their confidence. readdump DATA_DIR VIDEO START SECONDS
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <vector>
#include "engine.h"
#include "text.h"
int wmain(int, wchar_t **v) {
	wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH); std::wstring d = me; d = d.substr(0, d.find_last_of(L'\\')); std::string err;
	if (!pv::Engine::loadRuntime(d, err)) { printf("%s\n", err.c_str()); return 2; }
	pv::Engine e(v[1], true); pv::TextReader r(v[1], true);
	std::wstring cmd = L"ffmpeg -v quiet -threads 3 -ss " + std::wstring(v[3]) + L" -i \"" + v[2] + L"\" -t " + v[4] + L" -vf \"fps=2,scale=1920:1080:force_original_aspect_ratio=decrease,pad=1920:1080:0:0\" -f rawvideo -pix_fmt bgra -";
	FILE *p = _wpopen(cmd.c_str(), L"rb"); std::vector<uint8_t> f(1920 * 1080 * 4); double t = 0;
	for (; fread(f.data(), 1, f.size(), p) == f.size(); t += .5) for (auto &x : r.read(f.data(), 7680)) printf("%.1f %.1f %.1f %.1f %.1f %.1f %.1f %.3f %s\n", t, x.x0, x.x1, x.y, x.r, x.ry, x.h, x.conf + 10 * x.reel, x.s.c_str());
	_pclose(p); fprintf(stderr, "%.0f ms, %d read, %d unchanged\n", r.ms, r.reads, r.skipped);
}

#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <obs-module.h>
#include <atomic>
#include <cstdio>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>
#include "update.h"
#ifndef PV_VERSION
#define PV_VERSION "0.0.0"
#endif
#ifndef PV_UPDATE_API
#define PV_UPDATE_API "https://api.github.com/repos/edgiardina/pinball-vision/releases/latest"
#define PV_UPDATE_FILES "https://github.com/edgiardina/pinball-vision/releases/download/"
#endif
namespace pv {
static std::mutex mx; static UpdateState st; static std::string url, sha; static std::wstring file; static std::thread th; static std::atomic<bool> busy{false}, quit{false};
static const size_t MAX_SIZE = 600u << 20;

UpdateState updateState() { std::lock_guard<std::mutex> l(mx); return st; }
static void set(obs_weak_source_t *w, const std::function<void(UpdateState &)> &f) {
	{ std::lock_guard<std::mutex> l(mx); f(st); }
	if (obs_source_t *s = quit ? nullptr : obs_weak_source_get_source(w)) { obs_source_update_properties(s); obs_source_release(s); }
}
static std::wstring wide(const std::string &s) { std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], (int)w.size()); w.resize(w.size() - 1); return w; }

struct Http { HINTERNET h = nullptr; ~Http() { if (h) WinHttpCloseHandle(h); } };
static bool get(const std::string &from, const std::function<bool(const char *, size_t, size_t)> &sink) {
	std::wstring u = wide(from); URL_COMPONENTS c = {sizeof(c)}; wchar_t host[256], path[2048]; c.lpszHostName = host; c.dwHostNameLength = 256; c.lpszUrlPath = path; c.dwUrlPathLength = 2048;
	if (!WinHttpCrackUrl(u.c_str(), 0, 0, &c)) return false;
	Http s, k, r; s.h = WinHttpOpen(L"pinball-vision", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0); if (!s.h) return false;
	WinHttpSetTimeouts(s.h, 5000, 5000, 8000, 8000);
	k.h = WinHttpConnect(s.h, host, c.nPort, 0); if (!k.h) return false;
	r.h = WinHttpOpenRequest(k.h, L"GET", path, nullptr, nullptr, nullptr, c.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0); if (!r.h) return false;
	DWORD code = 0, len = sizeof(code), size = 0, l2 = sizeof(size);
	if (!WinHttpSendRequest(r.h, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(r.h, nullptr)) return false;
	WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &len, nullptr); if (code != 200) return false;
	WinHttpQueryHeaders(r.h, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &size, &l2, nullptr);
	std::vector<char> b(1 << 16);
	for (;;) { DWORD n = 0; if (quit || !WinHttpReadData(r.h, b.data(), (DWORD)b.size(), &n)) return false; if (!n) return true; if (!sink(b.data(), n, size)) return false; }
}
static std::string hashOf(const std::wstring &p) {
	FILE *f = _wfopen(p.c_str(), L"rb"); if (!f) return "";
	BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_HASH_HANDLE h = nullptr; UCHAR d[32] = {}; bool ok = !BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0) && !BCryptCreateHash(a, &h, nullptr, 0, nullptr, 0, 0);
	std::vector<UCHAR> b(1 << 16); size_t n; while (ok && (n = fread(b.data(), 1, b.size(), f)) > 0) ok = !BCryptHashData(h, b.data(), (ULONG)n, 0);
	ok = ok && !ferror(f) && !BCryptFinishHash(h, d, 32, 0); if (h) BCryptDestroyHash(h); if (a) BCryptCloseAlgorithmProvider(a, 0); fclose(f); if (!ok) return "";
	std::string s; char t[3]; for (UCHAR c : d) { sprintf_s(t, "%02x", c); s += t; } return s;
}
static bool newer(const std::string &a, const std::string &b) { int x[3] = {}, y[3] = {}; if (sscanf_s(a.c_str(), "%d.%d.%d", x, x + 1, x + 2) != 3) return false; sscanf_s(b.c_str(), "%d.%d.%d", y, y + 1, y + 2); for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] > y[i]; return false; }

static void start(void *source, UpdateStep step, const std::function<void(obs_weak_source_t *)> &job) {
	if (busy.exchange(true)) return; if (th.joinable()) th.join();
	{ std::lock_guard<std::mutex> l(mx); st.step = step; st.error.clear(); st.percent = 0; }
	obs_weak_source_t *w = obs_source_get_weak_source((obs_source_t *)source); th = std::thread([w, job] { job(w); obs_weak_source_release(w); busy = false; });
}
static void fail(obs_weak_source_t *w, const char *why) { blog(LOG_WARNING, "[pinball-vision] update: %s", why); set(w, [&](UpdateState &s) { s.step = UpdateStep::Failed; s.error = why; }); }

void updateCheck(void *source) {
	start(source, UpdateStep::Checking, [](obs_weak_source_t *w) {
		std::string body; if (!get(PV_UPDATE_API, [&](const char *p, size_t n, size_t) { body.append(p, n); return body.size() < (4u << 20); })) return fail(w, "Couldn't reach GitHub.");
		obs_data_t *d = obs_data_create_from_json(body.c_str()); if (!d) return fail(w, "GitHub sent an answer the plugin can't read.");
		std::string v = obs_data_get_string(d, "tag_name"), u, h; if (!v.empty() && v[0] == 'v') v.erase(0, 1);
		obs_data_array_t *a = obs_data_get_array(d, "assets"); for (size_t i = 0; i < obs_data_array_count(a); i++) { obs_data_t *x = obs_data_array_item(a, i); if (!strcmp(obs_data_get_string(x, "name"), "pinball-vision-setup.exe")) { u = obs_data_get_string(x, "browser_download_url"); h = obs_data_get_string(x, "digest"); } obs_data_release(x); }
		obs_data_array_release(a); obs_data_release(d);
		if (!newer(v, PV_VERSION)) { blog(LOG_INFO, "[pinball-vision] update: %s is the newest version", PV_VERSION); return set(w, [](UpdateState &s) { s.step = UpdateStep::Newest; }); }
		if (u.rfind(PV_UPDATE_FILES, 0) || h.rfind("sha256:", 0) || h.size() != 71) return fail(w, "The new version can't be installed from here.");
		blog(LOG_INFO, "[pinball-vision] update: version %s is available", v.c_str());
		set(w, [&](UpdateState &s) { url = u; sha = h.substr(7); s.version = v; s.step = UpdateStep::Available; });
	});
}
void updateDownload(void *source) {
	start(source, UpdateStep::Downloading, [](obs_weak_source_t *w) {
		std::string u, want; { std::lock_guard<std::mutex> l(mx); u = url; want = sha; }
		wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t); std::wstring p = std::wstring(t) + L"pinball-vision-setup-" + std::to_wstring(GetCurrentProcessId()) + L".exe"; FILE *f = _wfopen(p.c_str(), L"wb"); if (!f) return fail(w, "Couldn't save the download.");
		size_t got = 0; int shown = 0; bool ok = get(u, [&](const char *b, size_t n, size_t all) {
			got += n; int pc = all ? (int)(got * 100. / all) : 0; if (pc >= shown + 10) { shown = pc; set(w, [&](UpdateState &s) { s.percent = pc; }); }
			return got < MAX_SIZE && fwrite(b, 1, n, f) == n; });
		ok = !fclose(f) && ok;
		if (!ok) { DeleteFileW(p.c_str()); return fail(w, "The download didn't finish."); }
		if (hashOf(p) != want) { DeleteFileW(p.c_str()); return fail(w, "The download was damaged, so it was deleted."); }
		blog(LOG_INFO, "[pinball-vision] update: downloaded and checked, installs when OBS closes");
		set(w, [&](UpdateState &s) { file = p; s.step = UpdateStep::Ready; });
	});
}
// The folder OBS loaded the plugin from
static std::wstring home() {
	HMODULE me; wchar_t d[MAX_PATH], full[MAX_PATH]; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&home, &me); GetModuleFileNameW(me, d, MAX_PATH);
	GetFullPathNameW(d, MAX_PATH, full, nullptr); std::wstring dir = full; return dir.substr(0, dir.find_last_of(L"\\/"));
}
static bool each(const std::wstring &dir, const wchar_t *what, bool del) {
	WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((dir + what).c_str(), &d); if (h == INVALID_HANDLE_VALUE) return false;
	if (del) do DeleteFileW((dir + d.cFileName).c_str()); while (FindNextFileW(h, &d)); FindClose(h); return true;
}
// When OBS closes we write down which version is about to install, so the next start can tell if it did
static std::wstring noteFile() { wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t); return std::wstring(t) + L"pinball-vision-update.txt"; }
static std::string pending; static ULONGLONG loadedAt;
std::string updateNote() {
	if (pending.empty()) return "";
	if (each(home() + L"\\", L"pinball-vision.dll.old*", false)) return "Version " + pending + " is installed. Restart OBS to use it.";      // the installer renamed the file we're running from
	return GetTickCount64() - loadedAt < 60000 ? "Version " + pending + " is installing..." : "Version " + pending + " didn't install. Click Check for updates to try again.";
}
void updateCleanup() {
	loadedAt = GetTickCount64(); each(home() + L"\\", L"*.old*", true); each(home() + L"\\data\\", L"*.old*", true);
	if (FILE *f = _wfopen(noteFile().c_str(), L"rb")) { char b[32] = {}; fread(b, 1, 31, f); fclose(f); if (newer(b, PV_VERSION)) pending = b; else DeleteFileW(noteFile().c_str()); }
	if (!pending.empty()) blog(LOG_INFO, "[pinball-vision] update: version %s was going to install, this is still %s", pending.c_str(), PV_VERSION);
	wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t); WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((std::wstring(t) + L"pinball-vision-setup-*.exe").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return;
	FILETIME n; GetSystemTimeAsFileTime(&n); auto num = [](FILETIME f) { return (ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime; };
	do if (num(n) > num(d.ftLastWriteTime) + 36000000000ull) DeleteFileW((std::wstring(t) + d.cFileName).c_str());      // a newer one may be about to run, if OBS was opened again right away
	while (FindNextFileW(h, &d)); FindClose(h);
}
void updateFinish() {
	quit = true; if (th.joinable()) th.join(); if (updateState().step != UpdateStep::Ready) return;
	if (hashOf(file) != sha) { DeleteFileW(file.c_str()); return; }
	std::wstring dir = home(); if (FILE *f = _wfopen(noteFile().c_str(), L"wb")) { fputs(updateState().version.c_str(), f); fclose(f); }
	std::wstring c = L"\"" + file + L"\" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /WAITFOR=" + std::to_wstring(GetCurrentProcessId()) + L" /DIR=\"" + dir + L"\" /LOG=\"" + file + L".log\"";
	STARTUPINFOW si = {sizeof(si)}; PROCESS_INFORMATION pi; bool ok = CreateProcessW(file.c_str(), &c[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
	blog(ok ? LOG_INFO : LOG_WARNING, "[pinball-vision] update: installer %s", ok ? "started" : "couldn't start"); if (ok) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
}
}

#include "Updater.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>

#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "../core/Release.h"
#include "../core/Text.h"
#include "Settings.h"
#include "Version.h"

namespace kaz::updater {
namespace {

const wchar_t kLatestUrl[] = L"https://api.github.com/repos/howardat/kaz-autocomplete/releases/latest";
const wchar_t kUserAgent[] = L"KazType/" KAZTYPE_VERSION_W;
constexpr uint64_t kInterval = 24ull * 60 * 60 * 10000000;

std::mutex g_mutex;
Status g_status = Status::Idle;
std::wstring g_downloading;

std::wstring wide(const std::string& s) {
    auto u = toUtf16(fromUtf8(s));
    return std::wstring(u.begin(), u.end());
}

std::string narrow(const std::wstring& s) {
    return toUtf8(fromUtf16(std::u16string(s.begin(), s.end())));
}

uint64_t now() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    return (uint64_t(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

bool newer(const std::wstring& version) { return isNewerVersion(narrow(version), KAZTYPE_VERSION); }

std::wstring mockVersion(const std::wstring& path) {
    std::wstring name = std::filesystem::path(path).stem().wstring();
    const std::wstring prefix = L"KazType-Setup-";
    return name.rfind(prefix, 0) == 0 ? name.substr(prefix.size()) : name;
}

bool fetch(const std::wstring& url, const std::function<bool(const char*, DWORD)>& sink) {
    URL_COMPONENTS parts = {};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256], path[2048];
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts)) return false;

    bool ok = false;
    HINTERNET session = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET connect = session ? WinHttpConnect(session, host, parts.nPort, 0) : nullptr;
    HINTERNET request = connect ? WinHttpOpenRequest(connect, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                                     WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                     parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                                : nullptr;
    if (request && WinHttpSendRequest(request, L"Accept: application/vnd.github+json, application/octet-stream\r\n",
                                      DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {
        DWORD code = 0, size = sizeof(code);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &code, &size, WINHTTP_NO_HEADER_INDEX);
        ok = code == 200;
        std::vector<char> buf(64 * 1024);
        while (ok) {
            DWORD got = 0;
            if (!WinHttpReadData(request, buf.data(), DWORD(buf.size()), &got)) ok = false;
            if (!ok || got == 0) break;
            if (!sink(buf.data(), got)) ok = false;
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    if (session) WinHttpCloseHandle(session);
    return ok;
}

struct Job {
    void (*fn)(void*);
    void* arg;
    HMODULE module;
};

DWORD WINAPI jobThread(LPVOID p) {
    auto* job = static_cast<Job*>(p);
    HMODULE module = job->module;
    job->fn(job->arg);
    delete job;
    FreeLibraryAndExitThread(module, 0);
    return 0;
}

void runInBackground(void (*fn)(void*), void* arg) {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&runInBackground), &module);
    auto* job = new Job{fn, arg, module};
    HANDLE thread = CreateThread(nullptr, 0, jobThread, job, 0, nullptr);
    if (thread) {
        CloseHandle(thread);
    } else {
        job->fn(job->arg);
        delete job;
        if (module) FreeLibrary(module);
    }
}

void checkNow(void*) {
    std::string body;
    bool ok = fetch(kLatestUrl, [&](const char* data, DWORD n) {
        body.append(data, n);
        return body.size() < (4u << 20);
    });
    auto release = ok ? parseLatestRelease(body, "KazType-Setup-", ".exe") : std::nullopt;
    if (release) settings::setUpdateCache({now(), wide(release->version), wide(release->url)});
    std::lock_guard<std::mutex> lock(g_mutex);
    g_status = release ? Status::Idle : Status::Failed;
}

void open(const std::wstring& file) {
    HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    ShellExecuteW(nullptr, L"open", file.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (SUCCEEDED(co)) CoUninitialize();
}

void downloadNow(void* arg) {
    std::unique_ptr<std::wstring> url(static_cast<std::wstring*>(arg));
    std::filesystem::path dest;
    PWSTR downloads = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &downloads)))
        dest = std::filesystem::path(downloads) / url->substr(url->find_last_of(L'/') + 1);
    CoTaskMemFree(downloads);

    bool ok = false;
    if (!dest.empty()) {
        std::filesystem::path part = dest;
        part += L".part";
        {
            std::ofstream out(part, std::ios::binary | std::ios::trunc);
            ok = out && fetch(*url, [&](const char* data, DWORD n) { return bool(out.write(data, n)); });
        }
        std::error_code ec;
        if (ok) {
            std::filesystem::rename(part, dest, ec);
            ok = !ec;
        }
        if (!ok) std::filesystem::remove(part, ec);
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_status = Status::Idle;
        g_downloading.clear();
    }
    if (ok) {
        open(dest.wstring());
    } else {
        OutputDebugStringW(L"KazType: update download failed\n");
    }
}

void startCheck() {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_status == Status::Checking || g_status == Status::Downloading) return;
        g_status = Status::Checking;
    }
    runInBackground(checkNow, nullptr);
}

}

std::wstring currentVersion() { return KAZTYPE_VERSION_W; }

State state() {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_status == Status::Downloading) return {Status::Downloading, g_downloading};
        if (g_status == Status::Checking) return {Status::Checking, {}};
    }
    std::wstring mock = settings::mockUpdate();
    if (!mock.empty()) return {Status::Available, mockVersion(mock)};
    auto cache = settings::updateCache();
    if (!cache.version.empty() && newer(cache.version)) return {Status::Available, cache.version};
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_status == Status::Failed) return {Status::Failed, {}};
    if (cache.checkedAt) return {Status::UpToDate, {}};
    return {Status::Idle, {}};
}

void checkIfDue() {
    if (now() - settings::updateCache().checkedAt >= kInterval) startCheck();
}

void check() {
    if (!settings::mockUpdate().empty()) return;
    startCheck();
}

void install() {
    State s = state();
    if (s.status != Status::Available) return;
    std::wstring mock = settings::mockUpdate();
    if (!mock.empty()) {
        std::wstring* path = new std::wstring(mock);
        runInBackground([](void* p) {
            std::unique_ptr<std::wstring> file(static_cast<std::wstring*>(p));
            open(*file);
        }, path);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_status == Status::Checking || g_status == Status::Downloading) return;
        g_status = Status::Downloading;
        g_downloading = s.version;
    }
    runInBackground(downloadNow, new std::wstring(settings::updateCache().url));
}

}

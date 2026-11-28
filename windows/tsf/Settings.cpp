#include "Settings.h"

#include <vector>

namespace kaz::settings {
namespace {

const wchar_t kKey[] = L"Software\\KazType";

DWORD readDword(const wchar_t* name, DWORD fallback) {
    DWORD value = 0, size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS)
        return fallback;
    return value;
}

uint64_t readQword(const wchar_t* name) {
    uint64_t value = 0;
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_QWORD, nullptr, &value, &size) != ERROR_SUCCESS)
        return 0;
    return value;
}

std::wstring readString(const wchar_t* name) {
    DWORD size = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS ||
        size < sizeof(wchar_t))
        return {};
    std::vector<wchar_t> buf(size / sizeof(wchar_t) + 1);
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_SZ, nullptr, buf.data(), &size) != ERROR_SUCCESS)
        return {};
    return buf.data();
}

void write(const wchar_t* name, DWORD type, const void* data, DWORD size) {
    RegSetKeyValueW(HKEY_CURRENT_USER, kKey, name, type, data, size);
}

void writeString(const wchar_t* name, const std::wstring& value) {
    write(name, REG_SZ, value.c_str(), DWORD((value.size() + 1) * sizeof(wchar_t)));
}

}

bool correctTypos() { return readDword(L"CorrectTypos", 0) != 0; }

void setCorrectTypos(bool on) {
    DWORD value = on ? 1 : 0;
    write(L"CorrectTypos", REG_DWORD, &value, sizeof(value));
}

std::wstring mockUpdate() { return readString(L"MockUpdate"); }

UpdateCache updateCache() {
    return {readQword(L"UpdateCheckedAt"), readString(L"UpdateVersion"), readString(L"UpdateUrl")};
}

void setUpdateCache(const UpdateCache& cache) {
    write(L"UpdateCheckedAt", REG_QWORD, &cache.checkedAt, sizeof(cache.checkedAt));
    writeString(L"UpdateVersion", cache.version);
    writeString(L"UpdateUrl", cache.url);
}

}

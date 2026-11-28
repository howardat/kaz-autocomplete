#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

namespace kaz::settings {

bool correctTypos();
void setCorrectTypos(bool on);

std::wstring mockUpdate();

struct UpdateCache {
    uint64_t checkedAt = 0;
    std::wstring version;
    std::wstring url;
};
UpdateCache updateCache();
void setUpdateCache(const UpdateCache& cache);

}

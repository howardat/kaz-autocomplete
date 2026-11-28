#pragma once

#include <optional>
#include <string>

namespace kaz {

struct ReleaseInfo {
    std::string version;
    std::string url;
};

std::optional<ReleaseInfo> parseLatestRelease(const std::string& json, const std::string& assetPrefix,
                                              const std::string& assetSuffix);

bool isNewerVersion(const std::string& a, const std::string& b);

}

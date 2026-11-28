#include "Release.h"

#include <cstdlib>
#include <vector>

namespace kaz {
namespace {

std::optional<std::string> stringAfter(const std::string& json, size_t at) {
    size_t colon = json.find(':', at);
    if (colon == std::string::npos) return std::nullopt;
    size_t open = json.find_first_not_of(" \t\r\n", colon + 1);
    if (open == std::string::npos || json[open] != '"') return std::nullopt;
    std::string out;
    for (size_t i = open + 1; i < json.size(); i++) {
        char c = json[i];
        if (c == '"') return out;
        if (c == '\\' && i + 1 < json.size()) c = json[++i];
        out.push_back(c);
    }
    return std::nullopt;
}

bool hasAffixes(const std::string& name, const std::string& prefix, const std::string& suffix) {
    return name.size() >= prefix.size() + suffix.size() && name.compare(0, prefix.size(), prefix) == 0 &&
           name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::vector<long> parts(const std::string& v) {
    std::vector<long> out;
    size_t start = 0;
    while (start <= v.size()) {
        size_t dot = v.find('.', start);
        if (dot == std::string::npos) dot = v.size();
        out.push_back(std::strtol(v.substr(start, dot - start).c_str(), nullptr, 10));
        start = dot + 1;
    }
    return out;
}

}

std::optional<ReleaseInfo> parseLatestRelease(const std::string& json, const std::string& assetPrefix,
                                              const std::string& assetSuffix) {
    size_t tag = json.find("\"tag_name\"");
    if (tag == std::string::npos) return std::nullopt;
    auto version = stringAfter(json, tag + 10);
    if (!version || version->empty()) return std::nullopt;
    if ((*version)[0] == 'v') version->erase(0, 1);

    const std::string key = "\"browser_download_url\"";
    for (size_t at = json.find(key); at != std::string::npos; at = json.find(key, at + key.size())) {
        auto url = stringAfter(json, at + key.size());
        if (!url) continue;
        std::string name = url->substr(url->find_last_of('/') + 1);
        if (hasAffixes(name, assetPrefix, assetSuffix)) return ReleaseInfo{*version, *url};
    }
    return std::nullopt;
}

bool isNewerVersion(const std::string& a, const std::string& b) {
    auto x = parts(a), y = parts(b);
    for (size_t i = 0; i < x.size() || i < y.size(); i++) {
        long p = i < x.size() ? x[i] : 0, q = i < y.size() ? y[i] : 0;
        if (p != q) return p > q;
    }
    return false;
}

}

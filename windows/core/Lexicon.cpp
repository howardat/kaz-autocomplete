#include "Lexicon.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <tuple>

#include "Text.h"

namespace kaz {

Lexicon::Lexicon(const std::vector<std::pair<std::u32string, int>>& words, const Russianize& russianize) {
    for (const auto& [w, n] : words) counts_[w] += n;
    for (const auto& [w, n] : words) {
        auto code = encode(russianize(w));
        buckets_[code.size()].push_back({std::move(code), w, n});
    }
}

std::unique_ptr<Lexicon> Lexicon::load(const std::filesystem::path& file, const Russianize& russianize) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return nullptr;
    std::vector<std::pair<std::u32string, int>> words;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto tab = line.find('\t');
        if (tab == std::string::npos || line.find('\t', tab + 1) != std::string::npos) continue;
        char* end = nullptr;
        long n = std::strtol(line.c_str() + tab + 1, &end, 10);
        if (end == line.c_str() + tab + 1 || *end) continue;
        words.emplace_back(fromUtf8(line.substr(0, tab)), int(n));
    }
    return std::make_unique<Lexicon>(words, russianize);
}

bool Lexicon::contains(const std::u32string& word) const { return counts_.count(lower(word)) > 0; }

std::vector<uint8_t> Lexicon::encode(const std::u32string& s) {
    std::vector<uint8_t> out;
    out.reserve(s.size());
    for (char32_t c : s) {
        auto it = codes_.find(c);
        if (it == codes_.end()) it = codes_.emplace(c, uint8_t(codes_.size() + 1)).first;
        out.push_back(it->second);
    }
    return out;
}

std::vector<uint8_t> Lexicon::encodeQuery(const std::u32string& s) const {
    std::vector<uint8_t> out;
    out.reserve(s.size());
    for (char32_t c : s) {
        auto it = codes_.find(c);
        out.push_back(it == codes_.end() ? 0 : it->second);
    }
    return out;
}

static int distance(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int maxDist, std::vector<int>& rows) {
    constexpr int inf = 1 << 20;
    int m = int(a.size()), n = int(b.size());
    if (std::abs(m - n) > maxDist || m == 0 || n == 0) return -1;
    int* prev2 = rows.data();
    int* prev = prev2 + (n + 2);
    int* cur = prev + (n + 2);
    for (int j = 0; j <= std::min(n, maxDist); j++) prev[j] = j;
    if (maxDist + 1 <= n) prev[maxDist + 1] = inf;
    for (int i = 1; i <= m; i++) {
        int lo = std::max(1, i - maxDist), hi = std::min(n, i + maxDist);
        cur[lo - 1] = lo == 1 ? i : inf;
        int rowMin = lo == 1 ? i : inf;
        for (int j = lo; j <= hi; j++) {
            int cost = a[i - 1] == b[j - 1] ? 0 : 1;
            int v = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) v = std::min(v, prev2[j - 2] + 1);
            cur[j] = v;
            rowMin = std::min(rowMin, v);
        }
        if (hi < n) cur[hi + 1] = inf;
        if (rowMin > maxDist) return -1;
        int* t = prev2;
        prev2 = prev;
        prev = cur;
        cur = t;
    }
    return prev[n] <= maxDist ? prev[n] : -1;
}

std::vector<std::u32string> Lexicon::nearest(const std::u32string& russianized, size_t limit) const {
    auto query = encodeQuery(russianized);
    if (query.size() < 3) return {};
    int maxDist = query.size() <= 4 ? 1 : 2;
    std::vector<std::tuple<int, int, const std::u32string*>> found;
    std::vector<int> rows(3 * (query.size() + maxDist + 2));
    for (size_t len = query.size() - maxDist; len <= query.size() + maxDist; len++) {
        auto bucket = buckets_.find(len);
        if (bucket == buckets_.end()) continue;
        for (const auto& e : bucket->second) {
            int d = distance(query, e.code, maxDist, rows);
            if (d >= 0) found.emplace_back(d, -e.count, &e.word);
        }
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& x, const auto& y) {
        return std::tie(std::get<0>(x), std::get<1>(x)) < std::tie(std::get<0>(y), std::get<1>(y));
    });
    std::vector<std::u32string> out;
    for (size_t i = 0; i < found.size() && i < limit; i++) out.push_back(*std::get<2>(found[i]));
    return out;
}

}

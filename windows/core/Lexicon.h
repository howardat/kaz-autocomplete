#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace kaz {

class Lexicon {
public:
    using Russianize = std::function<std::u32string(const std::u32string&)>;

    Lexicon(const std::vector<std::pair<std::u32string, int>>& words, const Russianize& russianize);

    static std::unique_ptr<Lexicon> load(const std::filesystem::path& file, const Russianize& russianize);

    bool contains(const std::u32string& word) const;

    std::vector<std::u32string> nearest(const std::u32string& russianized, size_t limit = 3) const;

private:
    struct Entry {
        std::vector<uint8_t> code;
        std::u32string word;
        int count;
    };

    std::vector<uint8_t> encode(const std::u32string& s);
    std::vector<uint8_t> encodeQuery(const std::u32string& s) const;

    std::unordered_map<std::u32string, int> counts_;
    std::unordered_map<size_t, std::vector<Entry>> buckets_;
    std::unordered_map<char32_t, uint8_t> codes_;
};

}

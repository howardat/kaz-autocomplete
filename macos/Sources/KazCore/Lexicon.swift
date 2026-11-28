import Foundation

/// Known Kazakh words with their corpus counts, from words.txt written by
/// ml/wordlist.py. Finds the closest known words to a mistyped one.
public final class Lexicon {
    /// Lowercase Kazakh word -> count.
    private let counts: [String: Int]
    /// Russianized forms as letter codes, bucketed by length. Typos are measured
    /// on what the keyboard types, so a missing Kazakh letter is not a mistake.
    private var buckets: [Int: [(code: [UInt8], word: String, count: Int)]] = [:]
    private var codes: [Character: UInt8] = [:]

    public init(words: [(String, Int)], russianize: (String) -> String) {
        var counts: [String: Int] = [:]
        for (w, n) in words { counts[w, default: 0] += n }
        self.counts = counts
        for (w, n) in words {
            let code = encode(russianize(w))
            buckets[code.count, default: []].append((code, w, n))
        }
    }

    /// Loads "word<TAB>count" lines.
    public convenience init(url: URL, russianize: (String) -> String) throws {
        let text = try String(contentsOf: url, encoding: .utf8)
        var words: [(String, Int)] = []
        for line in text.split(separator: "\n") {
            let parts = line.split(separator: "\t")
            guard parts.count == 2, let n = Int(parts[1]) else { continue }
            words.append((String(parts[0]), n))
        }
        self.init(words: words, russianize: russianize)
    }

    public func contains(_ word: String) -> Bool { counts[word.lowercased()] != nil }

    /// Known words within a few typos of an already-russianized word, closest
    /// first, then most frequent. Short words allow one typo, longer ones two.
    public func nearest(_ russianized: String, limit: Int = 3) -> [String] {
        let query = encode(russianized)
        guard query.count >= 3 else { return [] }
        let maxDist = query.count <= 4 ? 1 : 2
        var found: [(dist: Int, count: Int, word: String)] = []
        let rows = UnsafeMutablePointer<Int>.allocate(capacity: 3 * (query.count + maxDist + 1))
        defer { rows.deallocate() }
        for len in (query.count - maxDist)...(query.count + maxDist) {
            for entry in buckets[len] ?? [] {
                if let d = distance(query, entry.code, max: maxDist, rows: rows) {
                    found.append((d, entry.count, entry.word))
                }
            }
        }
        found.sort { ($0.dist, -$0.count) < ($1.dist, -$1.count) }
        return found.prefix(limit).map(\.word)
    }

    private func encode(_ s: String) -> [UInt8] {
        s.map { c in
            if let code = codes[c] { return code }
            let code = UInt8(truncatingIfNeeded: codes.count + 1)
            codes[c] = code
            return code
        }
    }

    /// Edit distance with adjacent swaps, or nil when it exceeds maxDist.
    /// rows: scratch space of at least 3 * (b.count + 1), reused across calls.
    private func distance(_ a: [UInt8], _ b: [UInt8], max maxDist: Int, rows: UnsafeMutablePointer<Int>) -> Int? {
        if abs(a.count - b.count) > maxDist || a.isEmpty || b.isEmpty { return nil }
        let n = b.count
        var prev2 = rows, prev = rows + (n + 1), cur = rows + 2 * (n + 1)
        for j in 0...n { prev[j] = j }
        for i in 1...a.count {
            cur[0] = i
            var rowMin = i
            for j in 1...n {
                let cost = a[i - 1] == b[j - 1] ? 0 : 1
                var v = min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost)
                if i > 1, j > 1, a[i - 1] == b[j - 2], a[i - 2] == b[j - 1] {
                    v = min(v, prev2[j - 2] + 1)
                }
                cur[j] = v
                rowMin = min(rowMin, v)
            }
            if rowMin > maxDist { return nil }
            (prev2, prev, cur) = (prev, cur, prev2)
        }
        return prev[n] <= maxDist ? prev[n] : nil
    }
}

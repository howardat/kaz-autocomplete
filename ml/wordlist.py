"""Count Kazakh words in the HF dataset and write the list used to correct typos.

    uv run python -m ml.wordlist

Writes macos/Resources/words.txt: one "word<TAB>count" per line, most frequent
first. Only lowercase Cyrillic words; Kazakh is agglutinative, so the list is
large to cover common inflected forms.
"""

import argparse
import re
from collections import Counter

from datasets import load_dataset

from ml.data import clean
from ml.export import RESOURCES

WORD = re.compile(r"[а-яёәғқңөұүһі]+(?:-[а-яёәғқңөұүһі]+)*")


def main(chars: int, size: int, min_count: int) -> None:
    # One 389 MB file of news sentences: the other files are several GB each.
    ds = load_dataset(
        "kz-transformers/multidomain-kazakh-dataset", data_files="leipzig.csv", split="train", streaming=True
    )
    counts: Counter[str] = Counter()
    seen = 0
    for i, row in enumerate(ds):
        if row["predicted_language"] != "kaz" or str(row["contains_kaz_symbols"]) != "1" or not row["text"]:
            continue
        doc = clean(row["text"])
        counts.update(WORD.findall(doc))
        seen += len(doc)
        if i % 20_000 == 0:
            print(f"rows {i:>9,}  chars {seen:>12,}  words {len(counts):>10,}")
        if seen >= chars:
            break

    words = [(w, n) for w, n in counts.most_common(size) if n >= min_count and len(w) > 1]
    out = RESOURCES / "words.txt"
    out.write_text("".join(f"{w}\t{n}\n" for w, n in words), encoding="utf-8")
    print(f"wrote {len(words):,} words to {out}")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--chars", type=int, default=100_000_000)
    ap.add_argument("--size", type=int, default=150_000)
    ap.add_argument("--min-count", type=int, default=5)
    a = ap.parse_args()
    main(a.chars, a.size, a.min_count)

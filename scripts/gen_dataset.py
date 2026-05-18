#!/usr/bin/env python3
"""Generate a synthetic ads dataset for benchmarking the search service.

Layout per line (JSONL):
    {"id": "<uuid>", "title": "...", "description": "...",
     "category": "...", "price": <float>, "created_at": <unix_seconds_int>}

Vocabulary: ~5000 unique words, frequencies follow a Zipf distribution so
posting lists have a realistic long tail (popular tokens hit many docs,
rare tokens only a handful).

Reproducibility: pass --seed (defaults to 42).
"""
from __future__ import annotations

import argparse
import json
import random
import string
import sys
import time
import uuid
from pathlib import Path


CATEGORIES = [
    "electronics", "fashion", "home", "garden", "auto",
    "sports", "books", "music", "toys", "beauty",
    "health", "groceries", "office", "pets", "baby",
    "tools", "jewelry", "art", "tickets", "services",
]


def make_vocabulary(size: int, rng: random.Random) -> list[str]:
    """Generate ``size`` pseudo-words of length 3..9 (lower-case ascii)."""
    words: set[str] = set()
    while len(words) < size:
        n = rng.randint(3, 9)
        words.add("".join(rng.choices(string.ascii_lowercase, k=n)))
    out = list(words)
    rng.shuffle(out)
    return out


def zipf_weights(n: int, s: float = 1.07) -> list[float]:
    """Zipf weights for rank 1..n. s≈1 → classic Zipfian long tail."""
    return [1.0 / ((rank + 1) ** s) for rank in range(n)]


def sample_phrase(vocab: list[str], weights: list[float],
                  rng: random.Random, min_w: int, max_w: int) -> str:
    n = rng.randint(min_w, max_w)
    words = rng.choices(vocab, weights=weights, k=n)
    return " ".join(words)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="data/ads.jsonl", type=Path,
                    help="output JSONL file")
    ap.add_argument("--count", type=int, default=100_000)
    ap.add_argument("--vocab-size", type=int, default=5_000)
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--zipf-s", type=float, default=1.07)
    args = ap.parse_args()

    rng = random.Random(args.seed)
    # Stable UUIDs across runs with the same seed.
    uuid_rng = random.Random(args.seed ^ 0xA11CE)

    vocab = make_vocabulary(args.vocab_size, rng)
    weights = zipf_weights(len(vocab), args.zipf_s)

    base_ts = 1_700_000_000  # 2023-11-14, arbitrary fixed epoch
    args.out.parent.mkdir(parents=True, exist_ok=True)

    started = time.time()
    with args.out.open("w", encoding="utf-8") as f:
        for i in range(args.count):
            doc = {
                "id": str(uuid.UUID(int=uuid_rng.getrandbits(128), version=4)),
                "title": sample_phrase(vocab, weights, rng, 3, 7),
                "description": sample_phrase(vocab, weights, rng, 20, 50),
                "category": rng.choice(CATEGORIES),
                "price": round(rng.uniform(10, 100_000), 2),
                "created_at": base_ts + rng.randint(0, 365 * 24 * 3600),
            }
            f.write(json.dumps(doc, ensure_ascii=False))
            f.write("\n")
    elapsed = time.time() - started
    size_mb = args.out.stat().st_size / (1024 * 1024)
    print(f"wrote {args.count} docs -> {args.out} "
          f"({size_mb:.1f} MB, {elapsed:.1f}s, vocab={args.vocab_size})")

    # Sidecar: popular / mid / rare token sets for deterministic benchmarks
    # and load tests. Popular = top by Zipf weight; mid = ranks in p50..p80
    # of the distribution (non-trivial posting lists, give honest intersection
    # workload); rare = tail.
    sidecar = args.out.parent / "tokens.json"
    n = len(vocab)
    n_pop  = min(100, n)
    n_rare = min(100, n)
    # Mid-frequency band: ranks 5%..25% of the vocab. Far enough from the
    # head to avoid trivialising single-word search, but still produces
    # posting lists of a few hundred docs — non-trivial intersection work.
    mid_lo = int(n * 0.05)
    mid_hi = int(n * 0.25)
    payload = {
        "categories": CATEGORIES,
        "popular": vocab[:n_pop],
        "mid":     vocab[mid_lo:mid_hi][:200],
        "rare":    vocab[-n_rare:],
    }
    sidecar.write_text(json.dumps(payload, ensure_ascii=False, indent=2))
    print(f"wrote token sidecar -> {sidecar}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

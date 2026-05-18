#!/usr/bin/env python3
"""HTTP load test for the ITMO search service.

Scenario: 80% GET /v1/search (1-3 word queries drawn from data/tokens.json,
20% POST /v1/ads (synthetic docs). Reports RPS and p50/p95/p99 latency.

    python3 scripts/load_test.py --url http://localhost:8080 \
        --duration 60s --concurrency 50
"""
from __future__ import annotations

import argparse
import asyncio
import json
import random
import re
import string
import sys
import time
import uuid
from pathlib import Path
from typing import Tuple

try:
    import aiohttp
except ImportError:
    print("aiohttp is required: pip install aiohttp", file=sys.stderr)
    sys.exit(1)


def parse_duration(s: str) -> float:
    m = re.fullmatch(r"(\d+(?:\.\d+)?)(s|m|h)?", s.strip())
    if not m:
        raise argparse.ArgumentTypeError(f"bad duration: {s}")
    v = float(m.group(1))
    return v * {"s": 1, "m": 60, "h": 3600, None: 1}[m.group(2)]


def percentile(values: list[float], p: float) -> float:
    if not values:
        return 0.0
    s = sorted(values)
    k = (len(s) - 1) * (p / 100.0)
    f = int(k)
    c = min(f + 1, len(s) - 1)
    if f == c:
        return s[f]
    return s[f] + (s[c] - s[f]) * (k - f)


class Stats:
    def __init__(self) -> None:
        self.latencies_search: list[float] = []
        self.latencies_add:    list[float] = []
        self.errors: int = 0

    def report(self, duration: float) -> str:
        def block(name: str, lats: list[float]) -> str:
            if not lats:
                return f"  {name:8s}: no samples"
            rps = len(lats) / duration
            return (f"  {name:8s}: n={len(lats):>7d}  rps={rps:>8.1f}  "
                    f"p50={percentile(lats,50)*1000:>7.2f}ms  "
                    f"p95={percentile(lats,95)*1000:>7.2f}ms  "
                    f"p99={percentile(lats,99)*1000:>7.2f}ms  "
                    f"max={max(lats)*1000:>7.2f}ms")

        total = len(self.latencies_search) + len(self.latencies_add)
        return "\n".join([
            "=" * 72,
            f"Load test report  (duration={duration:.1f}s, "
            f"total={total}, errors={self.errors}, rps={total/duration:.1f})",
            "-" * 72,
            block("search", self.latencies_search),
            block("add",    self.latencies_add),
            "=" * 72,
        ])


async def worker(session: aiohttp.ClientSession, url: str,
                 deadline: float, vocab: list[str], categories: list[str],
                 search_ratio: float, stats: Stats, rng: random.Random) -> None:
    while time.monotonic() < deadline:
        if rng.random() < search_ratio:
            n = rng.randint(1, 3)
            q = " ".join(rng.choice(vocab) for _ in range(n))
            params = {"q": q, "page": 0, "page_size": 10}
            if rng.random() < 0.2:
                params["category"] = rng.choice(categories)
            t0 = time.perf_counter()
            try:
                async with session.get(f"{url}/v1/search", params=params) as r:
                    await r.read()
                    if r.status >= 400:
                        stats.errors += 1
                    else:
                        stats.latencies_search.append(time.perf_counter() - t0)
            except Exception:
                stats.errors += 1
        else:
            doc = {
                "id": str(uuid.uuid4()),
                "title": " ".join(rng.choice(vocab) for _ in range(rng.randint(3, 7))),
                "description": " ".join(rng.choice(vocab) for _ in range(rng.randint(20, 50))),
                "category": rng.choice(categories),
                "price": round(rng.uniform(10, 100_000), 2),
                "created_at": 1_700_000_000 + rng.randint(0, 10_000_000),
            }
            t0 = time.perf_counter()
            try:
                async with session.post(f"{url}/v1/ads", json=doc) as r:
                    await r.read()
                    if r.status >= 400:
                        stats.errors += 1
                    else:
                        stats.latencies_add.append(time.perf_counter() - t0)
            except Exception:
                stats.errors += 1


async def amain(args: argparse.Namespace) -> Tuple[Stats, float]:
    tokens_path = Path(args.tokens)
    if not tokens_path.exists():
        print(f"tokens file not found: {tokens_path} — run gen_dataset.py first",
              file=sys.stderr)
        sys.exit(1)
    payload = json.loads(tokens_path.read_text())
    # Use union of popular+rare so distribution covers both hot tokens and tail.
    vocab = payload["popular"] + payload["rare"]
    categories = payload["categories"]

    rng = random.Random(args.seed)
    stats = Stats()

    timeout = aiohttp.ClientTimeout(total=10)
    connector = aiohttp.TCPConnector(limit=args.concurrency)
    started = time.monotonic()
    deadline = started + args.duration
    async with aiohttp.ClientSession(timeout=timeout, connector=connector) as session:
        workers = [worker(session, args.url, deadline, vocab, categories,
                          args.search_ratio, stats,
                          random.Random(rng.getrandbits(64)))
                   for _ in range(args.concurrency)]
        await asyncio.gather(*workers)
    return stats, time.monotonic() - started


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--url", default="http://localhost:8080")
    ap.add_argument("--duration", type=parse_duration, default=60.0,
                    help="e.g. 60s, 2m, 1h (default 60s)")
    ap.add_argument("--concurrency", type=int, default=50)
    ap.add_argument("--search-ratio", type=float, default=0.8)
    ap.add_argument("--tokens", default="data/tokens.json")
    ap.add_argument("--seed", type=int, default=1)
    args = ap.parse_args()

    stats, elapsed = asyncio.run(amain(args))
    print(stats.report(elapsed))
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Bulk-load data/ads.jsonl into a running search service.

Async POSTs with bounded concurrency — 100k docs land in seconds, not minutes.

    python3 scripts/preload.py --url http://localhost:8080
"""
from __future__ import annotations

import argparse
import asyncio
import json
import sys
import time
from pathlib import Path

try:
    import aiohttp
except ImportError:
    print("aiohttp is required: pip install aiohttp", file=sys.stderr)
    sys.exit(1)


async def post_many(url: str, docs: list[dict], concurrency: int) -> tuple[int, int]:
    sem = asyncio.Semaphore(concurrency)
    ok = err = 0

    timeout = aiohttp.ClientTimeout(total=30)
    connector = aiohttp.TCPConnector(limit=concurrency)
    async with aiohttp.ClientSession(timeout=timeout, connector=connector) as session:
        async def one(doc: dict) -> None:
            nonlocal ok, err
            async with sem:
                try:
                    async with session.post(f"{url}/v1/ads", json=doc) as r:
                        await r.read()
                        if r.status < 400:
                            ok += 1
                        else:
                            err += 1
                except Exception:
                    err += 1

        await asyncio.gather(*(one(d) for d in docs))
    return ok, err


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--url", default="http://localhost:8080")
    ap.add_argument("--data", default="data/ads.jsonl", type=Path)
    ap.add_argument("--concurrency", type=int, default=50)
    args = ap.parse_args()

    if not args.data.exists():
        print(f"dataset not found: {args.data} — run scripts/gen_dataset.py first",
              file=sys.stderr)
        return 1

    with args.data.open() as f:
        docs = [json.loads(line) for line in f if line.strip()]
    print(f"loading {len(docs)} docs into {args.url} (concurrency={args.concurrency})…")
    t0 = time.monotonic()
    ok, err = asyncio.run(post_many(args.url, docs, args.concurrency))
    dt = time.monotonic() - t0
    rate = len(docs) / dt if dt > 0 else 0.0
    print(f"loaded ok={ok} err={err} in {dt:.1f}s ({rate:.0f} docs/s)")
    return 0 if err == 0 else 2


if __name__ == "__main__":
    sys.exit(main())

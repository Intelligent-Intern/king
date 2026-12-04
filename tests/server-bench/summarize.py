"""Summarize independent rounds, retaining errors and equal-load tail latency."""

import argparse
import csv
from collections import defaultdict
from statistics import median, quantiles


def distribution(data):
    low, _, high = quantiles(data, n=4, method="inclusive")
    return median(data), low, high


def report(path, rounds):
    groups = defaultdict(list)
    with open(path, newline="") as source:
        for row in csv.DictReader(source):
            groups[row["server"], row["proto"], row["profile"], row["hybrid"]].append(
                row
            )
    for (name, proto, profile, hybrid), rows in sorted(groups.items()):
        if sorted(int(row["round"]) for row in rows) != list(range(1, rounds + 1)):
            raise ValueError(
                f"Incomplete or duplicate rounds for {name} {proto} {profile}"
            )
        ok = sum(int(r["OK"]) for r in rows)
        errors = sum(int(r["Errors"]) for r in rows)
        timeouts = sum(int(r["Timeouts"]) for r in rows)
        rss = median(float(r["rss_mib"]) for r in rows)
        cpu_us = (
            1e6 * sum(float(r["cpu_seconds"]) for r in rows) / ok
            if ok
            else float("nan")
        )
        print(
            f"{name:6s} {proto} {profile:10s} hybrid={hybrid:5s}  successes/errors/timeouts={ok}/{errors}/{timeouts}  "
            f"RSS={rss:.1f}MiB CPU={cpu_us:.2f}us/success",
            end="  ",
        )
        if profile == "handshake":
            latency = [1000 * float(r["Seconds"]) for r in rows]
            mid, low, high = distribution(latency)
            tail = sorted(latency)[(99 * len(latency) + 99) // 100 - 1]
            wire = median(int(r["RX"]) + int(r["TX"]) for r in rows)
            print(
                f"handshake median={mid:.3f}ms IQR=[{low:.3f},{high:.3f}] p99={tail:.3f}ms bytes={wire:g}"
            )
        else:
            mid, low, high = distribution([float(r["Rate"]) for r in rows])
            tail, p25, p75 = distribution([float(r["P99ms"]) for r in rows])
            short = ""
            if profile == "wait":
                short_mid, short_low, short_high = distribution(
                    [float(r["P99ShortMs"]) for r in rows]
                )
                short = f"  fast-only p99={short_mid:.3f}ms IQR=[{short_low:.3f},{short_high:.3f}]"
            print(
                f"RPS={mid:.0f} IQR=[{low:.0f},{high:.0f}]  p99={tail:.3f}ms IQR=[{p25:.3f},{p75:.3f}]{short}"
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv")
    parser.add_argument("--rounds", type=int, default=100)
    args = parser.parse_args()
    report(args.csv, args.rounds)

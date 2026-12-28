import argparse
import http.client
import json
import os
import subprocess
from contextlib import closing
from statistics import median

from verify import ADA, LIN, get, server


def measure(port, seconds):
    cmd = [
        "oha",
        "--no-tui",
        "--output-format",
        "json",
        "--worker-threads",
        "2",
        "-t",
        "3s",
        "-c",
        "16",
        "-z",
        f"{seconds}s",
        "-w",
        f"http://127.0.0.1:{port}/users/42",
    ]
    result = json.loads(subprocess.check_output(cmd, timeout=seconds + 15))
    stats = result["summary"]
    codes = result["statusCodeDistribution"]
    count = codes.get("200", 0)
    errors = result["errorDistribution"]
    if errors or not count or len(codes) != 1 or stats["totalData"] != 22 * count:
        raise RuntimeError(
            f"unexpected responses: {codes}, {errors}, {stats['totalData']} bytes"
        )
    rate = count / stats["total"]
    p99 = result["latencyPercentiles"]["p99"] * 1000
    print(f"{rate:,.0f} RPS, {count:,} HTTP 200, p99 {p99:.3f} ms", flush=True)
    return rate


def main():
    parser = argparse.ArgumentParser(
        description=(
            "Measure ordinary HTTP/1.1 keep-alive against one local server worker."
        )
    )
    parser.add_argument("binary")
    parser.add_argument("--seconds", type=int, default=12)
    parser.add_argument("--rounds", type=int, default=3)
    parser.add_argument(
        "--server-cpu", type=int, help="pin the server process on Linux"
    )
    args = parser.parse_args()
    if args.seconds < 1 or args.rounds < 1:
        parser.error("seconds and rounds must be positive")
    if args.server_cpu is not None and not hasattr(os, "sched_setaffinity"):
        parser.error("--server-cpu requires Linux")

    rates = []
    for _ in range(args.rounds):
        with server(args.binary) as (port, pid):
            if args.server_cpu is not None:
                os.sched_setaffinity(pid, {args.server_cpu})
            with closing(
                http.client.HTTPConnection("127.0.0.1", port, timeout=3)
            ) as conn:
                conn.connect()
                get(conn, "/users/42", ADA)
                get(conn, "/users/7", LIN)
            rates.append(measure(port, args.seconds))
    print(f"Median {median(rates):,.0f} RPS")


if __name__ == "__main__":
    main()

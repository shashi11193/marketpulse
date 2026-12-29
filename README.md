# MarketPulse

**When a market data message goes missing, should a feed handler request a replay or replace the entire order book?**

MarketPulse is an offline C++17 recovery simulator. It compares four policies at identical gaps in historical order streams. Python decodes the data and verifies the benchmark output. No exchange account, trading connection or third-party packages are required.

[Five-symbol results](depth/multisymbol.csv) · [Recovery model](depth/README.md) · [Synthetic and best-quote experiments](BENCHMARKS.md)

## What the experiment found

Across five displayed books, adaptive selection reduced failed replay attempts from **490 to 140**. Replay first still had the lowest median interruption for every symbol. The adaptive policy used more snapshots to avoid waiting on an impaired replay channel.

| Symbol | Events | Peak levels | Gap trials per policy | Replay first median | Adaptive median | Adaptive p99 |
|---|---:|---:|---:|---:|---:|---:|
| SAP | 30,171 | 24 | 302 | 958 µs | 1,017 µs | 7,737 µs |
| BBL | 18,570 | 21 | 304 | 905 µs | 945 µs | 7,917 µs |
| RIO | 18,163 | 39 | 302 | 902 µs | 942 µs | 7,810 µs |
| UN | 17,897 | 24 | 303 | 972 µs | 1,028 µs | 7,704 µs |
| RDS.B | 16,028 | 24 | 302 | 980 µs | 1,040 µs | 7,861 µs |

All 6,052 recoveries matched contiguous playback. The 140 failed replay requests were rescued by snapshots. The latency figures model interruption from the first missing event through recovery using historical event times and assumed network delays. They are not exchange latency measurements.

## Run locally

Use a C++17 compiler, Make and Python 3.10+ on Linux or macOS. From the repository root:

```sh
make test                # offline C++ benchmark and decoder tests
make historical          # also fetch and verify both historical samples
make clean               # remove binaries and the generated quote file
```

The offline benchmark reports CPU timings that vary by machine. Historical replay checks the exact five-symbol CSV. If a checksum fails, verify source provenance before changing the expected digest. To run only the order-level experiment:

```sh
make depth/recover
cd depth
python3 multi.py
```

## Recovery path

1. Decode adds, cancellations, executions, deletes and replacements into absolute order updates. Assign sequence numbers locally within each symbol.
2. Buffer out-of-order updates up to 64 entries. Detect missing data from a sequence jump or a simulated 1 ms heartbeat.
3. Compare jump plus snapshot, heartbeat plus snapshot, heartbeat plus replay and heartbeat plus adaptive selection. The adaptive selector uses gap size, recent message rate, measured simulated response history and a cooldown after failure.
4. Verify every recovered order, aggregate price level, final sequence and empty pending queue against uninterrupted playback.

The receiver lives in [marketpulse.cpp](marketpulse.cpp). The [scenario runner](depth/recovery.cpp) controls loss and timing. The [decoder](depth/itch.py) and [comparison script](depth/multi.py) select and validate the five streams.

## Scope and provenance

The full-depth experiment uses the five busiest displayed books by lifecycle message count in the first 8 MiB of the compressed [January 30, 2019 Nasdaq ITCH sample](https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/). The separate [LOBSTER AMZN sample](https://php.lobsterdata.com/info/DataSamples.php) tests top-of-book updates. Historical data is retrieved from the providers at runtime. Review their terms before using the samples.

Each symbol runs in isolation. The benchmark does not model shared-channel contention, hidden orders, queue priority, real packet boundaries or a full trading day. Loss patterns are seeded and repeat across symbols. The verification reference shares normalized input with the receiver. Passing these tests establishes recovery consistency under the modeled faults.

AI-assisted research software. To report a discrepancy, include the compiler version, command, scenario and a small synthetic reproduction. Do not attach proprietary market data.

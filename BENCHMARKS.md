# MarketPulse · Sequence recovery in C++17

When should a market data handler request missing messages instead of replacing an entire book? This offline prototype compares selective replay with a snapshot plus buffered updates. No trading or exchange connections.

## Reproduce

From this directory on macOS or Linux with a C++17 compiler:

```sh
c++ -std=c++17 -O2 -Wall -Wextra -Werror marketpulse.cpp -o marketpulse
./marketpulse
c++ -std=c++17 -O1 -fsanitize=address,undefined marketpulse.cpp -o checked
./checked
```

A nonzero exit indicates failure. The executable checks stale snapshots, duplicate suppression, cancellations, price aggregates, out-of-order replay and rejection of an incomplete overflow reset. Each trial compares every live order, aggregated level and final sequence to a separate order map and recomputed totals. No timing threshold gates correctness.

## Experiment

A fixed seed (241) drives one synthetic instrument with 2,048 reusable IDs and 40 signed price levels. Positive ticks represent asks and negative ticks encode bids by magnitude. Absolute-size updates add or replace an order. Zero cancels it. Each strategy starts with the same 5,000 warmup events and then sees identical traces. Each trace withholds consecutive sequence numbers, delivers newer messages and duplicates the last one.

The snapshot strategy installs an image stamped halfway through the arriving tail and drains newer buffered events. Hybrid instead requests available missing messages, delivered in reverse order. It chooses the snapshot if reverse replay could exceed 64 buffered messages or recovery is unavailable. Actual overflow freezes updates until a fresh image covers the observed high-water mark.

| Scenario | Missing | Tail | Hybrid recovery |
|---|---:|---:|---|
| Small gap | 2 | 12 | Replay |
| Burst | 16 | 48 | Replay, peak 63 pending |
| Replay pressure | 20 | 56 | Checkpoint before replay overflows |
| Unrecoverable | 8 | 32 | Checkpoint after unavailability signal |
| Overflow | 8 | 96 | Full current image |

## First measurements

[Raw CSV](results.csv) from one Apple arm64 run with Apple Clang 21, optimized build. Times are microseconds per recovery episode, nearest-rank percentiles across 300 trials after 20 warmups per strategy and scenario.

| Scenario | Snapshot p50 | Hybrid p50 | Snapshot p99 | Hybrid p99 |
|---|---:|---:|---:|---:|
| Small gap | 5.166 | 1.875 | 10.084 | 2.458 |
| Burst | 9.166 | 8.042 | 14.709 | 12.167 |
| Replay pressure | 10.125 | 10.125 | 13.417 | 17.084 |
| Unrecoverable | 7.209 | 7.250 | 15.917 | 20.500 |
| Overflow | 8.666 | 8.667 | 10.833 | 18.750 |

The small-gap case favors selective replay. Bursts consume buffer capacity and narrow the median advantage. Fallback paths perform essentially the same work, so their noisy tail differences warrant repeated trials before drawing conclusions.

**Scope.** The timer includes buffering, duplicate handling, copying an already available image or applying retransmissions, and draining the buffer. It excludes generation, image construction, network delay, decoding, retries and verification. Recovery availability is provided by the simulator. These measurements cannot establish exchange-to-application latency. The input uses absolute quantities without queue priority or trade matching. The reference checks final state and the gap boundary, not every transient state.

Next validation should use recorded packet timing, a paced recovery channel, repeated randomized strategy ordering and a larger tail sample. AI-assisted prototype, pending review.

## Historical quote replay

[LOBSTER sample files](https://php.lobsterdata.com/info/DataSamples.php) provide paired AMZN messages and top-of-book states for June 21, 2012. Download only for local validation under the provider's terms. The workflow retains no raw data artifact.

```sh
python3 prepare.py > quotes.txt
c++ -std=c++17 -O2 trace.cpp -o replay
./replay < quotes.txt
```

Each changed best ask or bid becomes an absolute update to one of two side slots. Message timestamps are converted to nanoseconds. Unchanged quotes are skipped. Sequence numbers are assigned locally. This exercises the C++ receiver with historical quote values and pacing, not raw packet sequences or full depth.

An independent trial starts after 32 updates and every 256 updates thereafter. Both strategies see the same trial starts. Withhold 1, 8, 8 or 16 changes. The next arrival detects the gap. Later updates continue while waiting. Modeled replay response times are 50–100 µs (reorder), 500–1,000 µs (burst), 2–2.5 ms (timeout with no response) and 50–55 ms (stall), with uniform integer jitter. Snapshot recovery assumes a fresh image at completion after 5 ms. A failed replay or overflow adds that delay after waiting. On overflow the receiver freezes until the fresh image covers the highest seen sequence.

Report median and p99 simulated interruption from first withheld timestamp through recovery, including detection delay. These are scenario assumptions, not measured exchange or network latency. Arrival times are historical market timestamps, not packet captures. Trials can overlap and are not independent statistical samples. For each completion we check sequence, both quote slots and signed price totals against contiguous source playback, plus an empty pending queue. This does not independently validate the input conversion.

### AMZN reference results

The reference run processed 55,072 changed quotes and 215 starts per scenario and strategy. All 1,720 recovery checks passed. Times below are simulated milliseconds.

| Fault | Snapshot median | Hybrid median | Snapshot p99 | Hybrid p99 | Hybrid overflows |
|---|---:|---:|---:|---:|---:|
| Reorder | 6.818 | 1.902 | 6696.859 | 6691.928 | 0 |
| Burst | 1395.928 | 1391.897 | 17369.726 | 17365.350 | 0 |
| Timeout | 1395.928 | 1398.397 | 17369.726 | 17371.850 | 2 |
| Stall | 4192.791 | 4241.330 | 36796.393 | 36843.740 | 2 |

The single-change gap benefits from the shorter assumed replay delay. In a burst the next changed quote can take seconds to arrive, overwhelming a few milliseconds saved. A timed-out replay adds a wait before snapshot recovery. Test heartbeat-based detection and raw packet sequences before extrapolating to a live feed.

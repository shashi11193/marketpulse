# Full displayed depth and adaptive recovery

Run from this directory with Python 3 and a C++17 compiler.

```sh
python3 -m unittest
python3 itch.py > orders.txt
c++ -O2 -std=c++17 recovery.cpp -o recover
./recover < orders.txt
```

The decoder requests the first 8 MiB of the compressed [Nasdaq January 30, 2019 sample](https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/) and verifies its checksum. The default command picks the busiest stock locate. Run `python3 multi.py` after compilation to replay the top five separately, breaking ties by ascending stock locate. The CSV comparison checks all policy metrics against the frozen results. The [ITCH 5 specification](https://www.nasdaqtrader.com/content/technicalsupport/specifications/dataproducts/NQTVITCHSpecification.pdf) defines the add, cancel, delete, execution and replace messages. An exchange replacement remaps the new ID to the original logical slot. The reference replays the same normalized updates without loss. It checks every live slot, every occupied price level, the sequence and the empty recovery queue at each completion. This validates reconstruction against continuous playback, not the decoder against an independent exchange snapshot. No hidden liquidity, queue priority or full-day claims.

## Timing model

Each trial drops 1–12 local updates ending before the next 1 ms heartbeat, whichever comes first. Heartbeats reliably advertise the emitted sequence. Detection is the earlier of the next heartbeat and the first received update after the gap. Jump-only detection waits for that update. All policies share the same trial locations and losses. Updates continue while recovering. A fresh snapshot costs 5 ms. Replay takes 50–500 µs or times out at 2 ms during seven-trial outage blocks every 21 trials. Failure or buffer overflow triggers snapshot recovery.

Adaptive mode uses observed gap size, traffic in the preceding millisecond and a smoothed replay delay (25% weight on each new observation). It snapshots for gaps above eight updates or projected pressure of 48 or more updates, and avoids replay for three trials after a failure. It never reads the simulated outage flag to choose a strategy.

## Results

The single-symbol reference run used 30,171 SAP events with a peak of 24 occupied levels across both sides. Heartbeats detected 272 of 302 gaps first. All 1,208 recovery checks passed. No overflow occurred in this historical sample.

| Detector / strategy | Failed replays | Snapshots | Median µs | p99 µs |
|---|---:|---:|---:|---:|
| Jump / snapshot | 0 | 302 | 6,770 | 1,028,618 |
| Heartbeat / snapshot | 0 | 302 | 5,497 | 5,984 |
| Heartbeat / replay first | 98 | 98 | 958 | 7,923 |
| Heartbeat / adaptive | 28 | 115 | 1,017 | 7,737 |

Adaptive mode traded 17 additional snapshots and 59 µs of median interruption for 70 fewer failed replay attempts compared with replay first. Heartbeat plus snapshot had the shortest p99. Results measure modeled interruption from the first withheld event, not CPU cost or live network performance. The synthetic heartbeat, bounded losses, clustered outages and single-symbol selection influence the rankings. Trial windows may overlap.

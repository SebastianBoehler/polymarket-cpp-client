# Benchmarks

The benchmark targets are small chrono-based executables. They are intended to
make local performance changes visible, not to enforce timing thresholds in CI.

Build them with tests and examples:

```bash
cmake -S . -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DPOLYMARKET_CLIENT_BUILD_EXAMPLES=ON \
  -DPOLYMARKET_CLIENT_BUILD_TESTS=ON \
  -DPOLYMARKET_CLIENT_BUILD_BENCHMARKS=ON
cmake --build build --parallel
```

Run individual benchmarks:

```bash
./build/benchmark_v2_signing 1000
./build/benchmark_order_payload 100000
./build/benchmark_http_fixture 200
./build/benchmark_ws_parse 100000
./build/benchmark_ws_dispatch 2000 100
./build/benchmark_order_submit 2000
```

Targets:

- `benchmark_v2_signing`: signs a fixed V2 order with a real-length 77-digit
  token ID and deterministic salts.
- `benchmark_order_payload`: serializes a fixed V2 `POST /order` body two ways:
  through a JSON DOM (`json_dom`) and with the library's direct writer
  (`direct`). Both produce identical bytes.
- `benchmark_http_fixture`: compares cold-client and warm-client GET requests
  against a local loopback HTTP fixture.
- `benchmark_ws_parse`: parses and applies market WebSocket messages to a
  persistent book, the per-frame work `OrderbookManager` does. It reports one
  line per workload: a 100-level book snapshot, a 2-change `price_change`, and a
  2-level book. Identifiers have real lengths (66-77 characters), so string
  copies are not hidden by small-string storage. The `frame_` workloads use
  `parse_market_frame`, which also locates non-book events as `OrderbookManager`
  does. `best_bid_ask_skipped` measures a `best_bid_ask` frame with no callback
  registered, and `best_bid_ask_typed` adds parsing it into `BestBidAsk`.
- `benchmark_ws_dispatch`: sends book frames from a loopback WebSocket server
  at a fixed interval (second argument, microseconds) and reports p50/p90/p99
  delivery latency for a bare IXWebSocket client, `WebSocketClient` with its
  dispatch queue, and `WebSocketClient` with `inline_dispatch`.
- `benchmark_order_submit`: posts orders to a loopback HTTP fixture and reports
  a bare libcurl POST, `post_order`, and `create_order` plus `post_order`, so
  library overhead can be separated from transport and signing cost.

## Reference numbers

Best of 5 to 7 runs, Release, Apple M4 Max, Apple clang 21:

| Workload                         | Before  | After   | Change |
| -------------------------------- | ------- | ------- | ------ |
| `ws_parse` 100-level book        | 27.1 µs | 3.70 µs | -86%   |
| `ws_parse` 2-change price_change | 3.17 µs | 0.41 µs | -87%   |
| `ws_parse` 2-level book          | 2.24 µs | 0.26 µs | -89%   |
| `v2_signing`                     | 15.0 µs | 13.3 µs | -11%   |
| `order_payload`                  | 3.65 µs | 0.31 µs | -92%   |

"Before" is `main` at `58b60dd` (v4.0.0), measured on the same machine with
the same inputs.

Market frames are now read by a strict single-pass scanner instead of a JSON
DOM. It decodes plain decimals exactly without `strtod` and validates UTF-8 as
it goes. Its output is checked against the previous parser on 40,000 mutated
frames in `test_market_frame_parser`. Order bodies are written directly in the
same byte order the DOM produced, and EIP-712 encoding uses fixed stack
buffers. Signing time is now mostly the secp256k1 signature.

The two transport benchmarks run over loopback and vary more between runs. On
the same machine, `inline_dispatch` lowered p50 frame delivery by 3 to 10 µs
against the queued mode, and `post_order` added 2 to 6 µs to a bare libcurl
POST. Real exchange latency is dominated by the network round trip.

Earlier history: `a15fbab` to `ef37a60` cut `ws_parse` from 53.7 µs to 28.7 µs
(100-level book) and `v2_signing` from 27.1 µs to 15.6 µs.

To compare branches, run each benchmark several times and keep the best result
for each line, for example:

```bash
for i in 1 2 3 4 5 6 7; do ./build/benchmark_ws_parse 200000; done | sort
```

Interpretation:

- Compare numbers on the same machine, compiler, build type, and git branch.
- Prefer Release builds for performance comparisons.
- CI builds the benchmark targets to catch compatibility regressions, but it
  does not fail on timing thresholds.

Live smoke tests are disabled by default. The build workflow only runs the live
REST smoke step when `POLYMARKET_RUN_LIVE_SMOKE=1` is explicitly set.

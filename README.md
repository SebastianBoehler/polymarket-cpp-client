<div align="center">

<img src="docs/assets/banner.svg" alt="Polymarket C++20 client" width="100%">

# polymarket-cpp-client

**A low-latency C++20 SDK for Polymarket.**<br>
CLOB REST and WebSocket streaming, EIP-712 order signing, on-chain positions, and Polygon indexing.

[![build](https://github.com/SebastianBoehler/polymarket-cpp-client/actions/workflows/build.yml/badge.svg)](https://github.com/SebastianBoehler/polymarket-cpp-client/actions/workflows/build.yml)
[![release](https://img.shields.io/github/v/release/SebastianBoehler/polymarket-cpp-client)](https://github.com/SebastianBoehler/polymarket-cpp-client/releases)
[![license](https://img.shields.io/github/license/SebastianBoehler/polymarket-cpp-client)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)](https://en.cppreference.com/w/cpp/20)
[![CMake](https://img.shields.io/badge/CMake-3.22%2B-064F8C?logo=cmake&logoColor=white)](https://cmake.org)
[![platforms](https://img.shields.io/badge/platforms-Linux%20%7C%20macOS-lightgrey)](#requirements)
[![stars](https://img.shields.io/github/stars/SebastianBoehler/polymarket-cpp-client?style=flat&logo=github)](https://github.com/SebastianBoehler/polymarket-cpp-client/stargazers)
[![PRs welcome](https://img.shields.io/badge/PRs-welcome-brightgreen)](CONTRIBUTING.md)

[Quick start](#quick-start) ·
[Features](#features) ·
[Installation](#installation) ·
[Examples](#examples) ·
[Performance](#performance) ·
[Docs](#documentation) ·
[Contributing](#contributing)

</div>

---

## C++ prediction-market clients

Part of a collection of C++20 clients for prediction markets:

- [Polymarket](https://github.com/SebastianBoehler/polymarket-cpp-client)
- [Limitless Exchange](https://github.com/SebastianBoehler/limitless-cpp-client)
- [Opinion.trade](https://github.com/SebastianBoehler/opinion-cpp-client)

Explore the other clients for market data, order signing, and trading on each platform.

For market collection, strategy hypotheses, and paper projections, see
[polymarket-research-lab](https://github.com/SebastianBoehler/polymarket-research-lab).
The lab uses this SDK and keeps experimental research separate from the reusable
client. Its execution experiments have their own compatibility and validation
requirements.

## Quick start

```cpp
#include <polymarket/clob_client.hpp>

#include <cstdlib>
#include <iostream>

int main()
{
    using namespace polymarket;
    const char *private_key = std::getenv("PRIVATE_KEY");
    if (!private_key) return 1;

    // Derive L2 API credentials from the signer once, then trade with both.
    const auto creds = ClobClient("https://clob.polymarket.com", 137, private_key)
                           .create_or_derive_api_key();
    ClobClient client("https://clob.polymarket.com", 137, private_key, creds);

    // Polymarket rejects orders from restricted regions; check before trading.
    const auto geoblock = client.get_geoblock_status();
    if (!geoblock || geoblock.value().blocked) return 1;

    client.warm_connection(); // open TCP + TLS before the first order

    PlaceLimitOrderParams order;
    order.token_id = "<token id>";
    order.price = 0.42;
    order.size = 10;
    order.side = OrderSide::BUY;

    const auto placed = client.place_limit_order(order); // GTC unless expiration is set
    std::cout << (placed ? placed.value().order_id : placed.error().message) << "\n";
}
```

Tick size and neg-risk metadata are resolved and cached for you. See
[Examples](#examples) for streaming, user events, and on-chain positions.

## Features

| Area                   | What you get                                                                                                                                       |
| ---------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Trading**            | CLOB V2 EIP-712 order signing (EOA, proxy, Safe, `POLY_1271` deposit wallets), limit and market orders, batch posting, cancels, tick-size rounding |
| **Order flow**         | Book-walk fill estimates, one-call limit and market orders with post-only, GTD, and worst-price bounds, on-chain settlement waits                  |
| **Market data**        | REST books, prices, midpoints, markets, trades; WebSocket orderbook streaming with reconnect, subscription replay, gap detection, backpressure     |
| **Discovery**          | Typed `GammaClient` for markets, events, tags, series, sports, teams, search, comments, profiles, and market clarifications                        |
| **Data API**           | Typed `DataClient` for wallet activity, positions, end-of-day snapshots, portfolio analytics, market data, UMA resolutions, and leaderboards       |
| **Public streams**     | `RtdsStream` for comments, reactions, and prices; `SportsStream` for live game results, with gap and recovery callbacks                            |
| **Pagination**         | `Paginator<T>` and CLOB, Gamma, and Data API pagers with page iteration, bounded collection, resume tokens, and explicit errors                    |
| **User stream**        | Authenticated `UserStream` with typed order/trade events, gap callbacks, and REST reconciliation hooks                                             |
| **On-chain positions** | `PositionClient` split/merge/redeem for CTF and Protocol V2, trading approvals, gasless Safe operations through the Polymarket relayer             |
| **Polygon indexing**   | JSON-RPC HTTP catch-up + WebSocket subscriptions, persistent `EvmEventIndexer`, UMA and Conditional Tokens event decoders                          |
| **Networking**         | HTTP/HTTPS/SOCKS proxies and VPN interface binding for REST **and** WebSockets, one process-wide route, fail-closed, geoblock eligibility check    |
| **Low latency**        | Warm keep-alive connections, heartbeat, `TCP_NODELAY`, DNS caching, metadata caches, per-request metrics                                           |
| **Errors**             | Opt-in `Result<T>` APIs with typed `SdkError` (transport, API, auth, rate limit, parse, signing, liquidity, timeout) and request IDs               |
| **Neg-risk markets**   | Automatic exchange and collateral-adapter selection                                                                                                |

## Requirements

- CMake 3.22+ and a C++20 compiler
- libcurl, OpenSSL, zlib
- Linux or macOS (prebuilt releases: Linux x86-64, macOS 12+ arm64)

Other dependencies (nlohmann/json, IXWebSocket, secp256k1, keccak) are fetched
and pinned by hash at configure time.

## Installation

### CMake FetchContent (recommended)

```cmake
include(FetchContent)
FetchContent_Declare(
    polymarket_client
    GIT_REPOSITORY https://github.com/SebastianBoehler/polymarket-cpp-client.git
    GIT_TAG v4.0.0 # or any release tag
)
FetchContent_MakeAvailable(polymarket_client)

target_link_libraries(your_target PRIVATE polymarket::client)
```

### Prebuilt releases

Download an archive from [Releases](https://github.com/SebastianBoehler/polymarket-cpp-client/releases)
and keep it as a dedicated prefix, since it contains its pinned static
dependencies and headers:

```bash
# macOS arm64 (use polymarket-cpp-client-linux-x64.tar.gz on Linux)
curl -LO https://github.com/SebastianBoehler/polymarket-cpp-client/releases/download/v4.0.0/polymarket-cpp-client-macos-arm64.tar.gz
mkdir -p polymarket-cpp-client-4.0.0
tar -xzf polymarket-cpp-client-macos-arm64.tar.gz -C polymarket-cpp-client-4.0.0
```

```cmake
# cmake -S . -B build -DCMAKE_PREFIX_PATH=/absolute/path/to/polymarket-cpp-client-4.0.0
find_package(polymarket_client REQUIRED)
target_link_libraries(your_target PRIVATE polymarket::client)
```

### From source

```bash
./build.sh            # configure, build examples and tests, run offline tests
# or step by step:
cmake -S . -B build -DPOLYMARKET_CLIENT_BUILD_EXAMPLES=ON -DPOLYMARKET_CLIENT_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure -LE live
cmake --install build --prefix <install_prefix>
```

Upgrading from v1 or v2? See the [migration guide](docs/migration.md). Check the
version at runtime with `polymarket::version_string` from `<polymarket/version.hpp>`.

## Usage

### Stream orderbooks

```cpp
#include <polymarket/websocket_client.hpp>

polymarket::WebSocketClient ws;
ws.set_url("wss://ws-subscriptions-clob.polymarket.com/ws/market");

polymarket::WebSocketOptions options;
options.message_queue_limit = 4096;
options.max_reconnect_attempts = 5;
ws.configure(options);

// Sent on connect and replayed after every reconnect.
ws.track_subscription(R"({"assets_ids":["<yes token>","<no token>"],"type":"market"})");
ws.on_typed_message([](const polymarket::TypedWebSocketMessage &msg) {
    if (msg.event_type == "book" || msg.event_type == "price_change") {
        // msg.asset_id changed
    }
});
ws.connect();
```

`OrderbookManager` builds on this: it keeps sorted books per token, sends real
subscribe/unsubscribe operations, and restores the token set after reconnect.
It follows the market feed's `epoch`/`seq` sequencing: stale snapshots and
duplicate deltas are dropped, and a gap triggers a resnapshot.
`WebSocketStats` counts reconnects, dropped messages, parse errors, and bytes.

For the lowest latency, set `WebSocketOptions::inline_dispatch` (or
`Config::ws_inline_dispatch` for `OrderbookManager`). Frames are then parsed and
handed to your callbacks on the socket thread, with no copy or thread hop. Keep
those callbacks short, because a slow callback delays reading the socket.

### Trades, top of book, and market lifecycle

`OrderbookManager` also delivers the market channel's other events as typed
structs from `<polymarket/market_events.hpp>`:

```cpp
books.on_last_trade_price([](const polymarket::LastTradePrice &trade) {
    // trade.price, trade.size, trade.side (taker), trade.transaction_hash
});
books.on_best_bid_ask([](const polymarket::BestBidAsk &top) { /* top.best_bid, top.best_ask */ });
books.on_new_market([](const polymarket::NewMarket &market) { /* market.asset_ids, market.slug */ });
books.on_market_resolved([](const polymarket::MarketResolved &resolved) {
    // resolved.winning_asset_id
});
```

An event type is parsed only while it has a callback, so book updates cost the
same with or without them. Trades and top-of-book events arrive for subscribed
tokens; `new_market` arrives for every new market. `best_bid_ask`, `new_market`,
and `market_resolved` need `Config::ws_custom_features`, which is on by default.
Malformed events are dropped and counted in `OrderbookManager::parse_errors()`.

### Connection lifetime

Polymarket closes CLOB WebSocket v2 connections (`/beta/ws/market` and
`/beta/ws/user`) when they reach 24 hours. After any server close, the client
reconnects on its own, restores subscriptions, and `OrderbookManager` rebuilds
its books from the fresh snapshot. To pick when that brief gap happens, set
`WebSocketOptions::max_connection_age_ms` (or `Config::ws_max_connection_age_ms`
for `OrderbookManager` and `UserStream`). The client then reconnects once a
connection reaches that age:

```cpp
polymarket::Config config;
config.ws_max_connection_age_ms = 23 * 60 * 60 * 1000; // rotate after 23 hours
```

For continuous coverage, Polymarket suggests a second connection: run another
manager on the same tokens with a different age so the two reconnect at
different times. `WebSocketStats::connection_age_reconnects` counts rotations.

### Keep connections warm

```cpp
polymarket::HttpClientOptions http;
http.timeout_ms = 2500;
http.connect_timeout_ms = 1000;
http.dns_cache_timeout_seconds = 120;

polymarket::ClobClient client("https://clob.polymarket.com", 137, private_key, creds,
                              polymarket::SignatureType::EOA, "", http);
client.warm_connection();
client.start_heartbeat(25);

auto response = client.create_and_post_order(params);
std::cout << "avg order latency: " << client.get_order_connection_stats().avg_latency_ms
          << " ms\n";
```

Orders and cancellations use their own connection, so they never wait behind
book or market-data reads. `get_order_connection_stats()` reports that
connection; `get_connection_stats()` reports reads. `start_heartbeat` only
keeps these connections open; it does not protect orders (see below).

Order helpers round prices, sizes, and maker/taker amounts to the market's tick
size. Leave `tick_size` empty to resolve it from the client's metadata cache.

### Preview, place, and settle orders

```cpp
using namespace polymarket;

// Walk the live book: worst price, average price, and shares for a $250 BUY.
auto estimate = client.estimate_market_price(token_id, OrderSide::BUY, 250.0);
if (!estimate) return; // InsufficientLiquidity when a FOK cannot fill

PlaceMarketOrderParams order;
order.token_id = token_id;
order.amount = 250.0;
order.worst_price = estimate.value().price; // never fill worse than the preview
auto placed = client.place_market_order(order); // FAK by default
if (!placed) return;

// Matched fills are final only once their transaction confirms on-chain.
auto settlement = client.wait_for_order_fill_settlement(placed.value());
```

`place_limit_order` posts GTC, or GTD when `expiration` is set, and supports
`post_only`. `estimate_market_price` also takes a book you already hold, such as
one from `OrderbookManager`, without a request. See
[docs/order-flow.md](docs/order-flow.md).

### Select an environment

`Environment` holds every endpoint and contract for one deployment. Pass it to
`ClobClient`, or build stream and position configs from it:

```cpp
#include <polymarket/environment.hpp>

const auto env = polymarket::Environment::preproduction(); // or production()
polymarket::ClobClient client(env, private_key, creds);
polymarket::UserStream stream(polymarket::Config::for_environment(env), creds);
auto position_config = polymarket::PositionClientConfig::for_environment(env);
```

`preproduction()` uses separate CLOB, Gamma, Data API, and relayer hosts, but
it is not a testnet. It runs on Polygon mainnet with the production contracts,
RPC, and CLOB WebSocket hosts, so on-chain operations and settled orders use
real funds. API keys are per environment. Copy a preset and override fields to
target a fork or a local server. The string constructors
(`ClobClient(base_url, 137, ...)`) override only the production CLOB host and
accept only chain 137.

### Send many orders in parallel

```cpp
client.set_order_connections(4);                    // 4 warm keep-alive connections
auto signed_orders = client.create_orders(params);  // signs on every core

std::vector<polymarket::BatchOrderEntry> batch;
for (const auto &order : signed_orders)
    if (order) batch.emplace_back(order.value(), polymarket::OrderType::GTC);
auto responses = client.post_orders(batch);         // any size, input order kept
```

`post_orders` splits the list into `/orders` requests of 15 (the API limit) and
sends them concurrently. With order connections reserved, `post_order` and the
cancel calls lease a connection per request, so several trading threads no
longer queue behind one socket. Without them, order traffic uses the client's
single dedicated order connection.

### Cancel orders if your process stops

```cpp
client.start_order_heartbeats(std::chrono::seconds(5),
                              [](const polymarket::SdkError &error)
                              { /* stop quoting, then reconcile open orders */ });
// ... trade ...
client.cancel_all();             // cancel and verify before stopping
client.stop_order_heartbeats();
```

Order heartbeats (`POST /v1/heartbeats`) are opt-in. After the first accepted
heartbeat, the server tries to cancel every open order of the API key once
10 seconds pass without another one. Stopping the loop or destroying the client
does not disarm that deadline. The loop chains the rotating heartbeat ID and
recovers from an ID mismatch; `send_order_heartbeat()` sends a single one. Use
one sender per API key.

### Route traffic through a proxy or VPN interface

```cpp
#include <polymarket/network.hpp>

// Every SDK connection, REST and WebSocket, now uses this route.
polymarket::set_default_network_route({.proxy_url = "socks5h://127.0.0.1:1080"});
// or bind to a VPN tunnel interface instead:
polymarket::set_default_network_route({.interface_name = "wg0"});
```

Routes fail closed: if the proxy or interface is unavailable, connections fail
instead of going direct. Per-client overrides live in `HttpClientOptions` and
`WebSocketOptions`. See [docs/networking.md](docs/networking.md).

> [!IMPORTANT]
> Proxies and VPNs change your network path, not your location. Polymarket's
> [Terms of Use](https://polymarket.com/tos) prohibit using them to get around
> geographic restrictions. Use `get_geoblock_status()` to check eligibility.

### Structured errors

Convenience methods return `std::optional`, vectors, booleans, or
`OrderResponse`. Opt-in `*_result` methods return `Result<T>` with a typed error:

```cpp
auto result = client.get_open_orders_result();
if (!result) {
    const auto &error = result.error();
    std::cerr << polymarket::sdk_error_code_to_string(error.code) << " "
              << error.http_status << " " << error.message << "\n";
}
```

`SdkError` includes the endpoint, HTTP status, response excerpt, retryability,
and the request ID when the server returns one. Rejections also carry
`retry_after_seconds` and the `Poly-RateLimit-*` state when the server sends them.

### Rate limits

Reads that get HTTP 429 are retried up to twice, each after exactly the
server's `Retry-After` delay (1 s when absent). A requested delay above 5 s
returns the error instead. Orders, cancellations, and other writes are never
retried; check `retry_after_seconds` on their error and decide yourself.

```cpp
client.set_rate_limit_retry(polymarket::RateLimitRetry{1, std::chrono::seconds(2)});
client.set_rate_limit_retry(std::nullopt); // fail on the first 429

client.set_rate_limit_listener([](const polymarket::RateLimitUpdate &update) {
    if (update.warning) std::cerr << "order rate would be rejected under enforcement\n";
});
```

The listener receives the `Poly-RateLimit-*` headers from order and cancel
responses. `PositionClientConfig::rate_limit_retry` and `Config::rate_limit_retry`
set the same policy for `PositionClient` and `MarketFetcher`. Unlike the official
SDKs, CLOB reads are retried too; disable it for latency-critical paths.

### On-chain positions

```cpp
#include <polymarket/position_client.hpp>

polymarket::PositionClientConfig config;
config.private_key = std::getenv("PRIVATE_KEY");
config.rpc_url = std::getenv("POLYGON_RPC_ENDPOINT");
config.wallet_type = polymarket::SignatureType::POLY_GNOSIS_SAFE; // or EOA
config.relayer_api_key = std::getenv("RELAYER_API_KEY");

polymarket::PositionClient positions(config);
positions.setup_trading_approvals();            // once per wallet; grants what is missing
positions.merge_positions(condition_id, "max").wait();
```

See [docs/position-operations.md](docs/position-operations.md) for wallet types,
batching and atomicity, errors, and the approval set.

### Wallet snapshots, resolutions, and clarifications

`DataClient::positions_snapshot_pager` returns a wallet's positions at the end
of a closed UTC day, with the day's totals on the first page. Days from
2025-12-31 through yesterday are served, and the Data API allows one new walk
per client every 30 seconds. `get_resolutions` reports the UMA request behind a
Protocol V2 market, and `GammaClient::market_clarifications_pager` lists the
notes posted on a market after trading begins.

```cpp
polymarket::DataClient data;
auto days = data.positions_snapshot_pager(wallet, "2026-12-10", 1000);
for (const auto &page : days.items())
{
    if (page.summary) std::cout << page.summary->value << " USDC\n";
    for (const auto &position : page.positions)
        std::cout << position.title << " " << position.price_source << "\n";
}

auto resolutions = data.get_resolutions({.condition_ids = {condition_id}});
if (resolutions.ok() && !resolutions.value().empty() && resolutions.value()[0].uma)
    std::cout << "UMA state: " << resolutions.value()[0].uma->state << "\n";

polymarket::GammaClient gamma;
auto notes = gamma.market_clarifications_pager({.market_ids = {market_id}}).collect();
```

### Neg-risk markets

`create_order()` detects neg-risk markets and signs against the matching
exchange; `PositionClient` picks the neg-risk collateral adapter the same way.

- Standard exchange: `0xE111180000d2663C0091e4f400237545B87B996B`
- Neg-risk exchange: `0xe2222d279d744050d28e00520010520000310F59`

### Protocol V2 markets

Markets created from December 1, 2026 use Polymarket Protocol V2. Trade them
with their V2 position ID: `create_order()` signs those for ExchangeV3
(`0xe3333700cA9d93003F00f0F71f8515005F6c00Aa`) with EIP-712 domain version
`"3"`. Set `CreateOrderParams::protocol` to assert the market kind. See
[docs/protocol-v2-markets.md](docs/protocol-v2-markets.md).

## Examples

Build with `-DPOLYMARKET_CLIENT_BUILD_EXAMPLES=ON` and run from `build/`.

| Example                      | What it does                                                                                 |
| ---------------------------- | -------------------------------------------------------------------------------------------- |
| `rest_example`               | Public markets and books; balances and open orders with credentials                          |
| `sign_example`               | Signs a dummy order (`PRIVATE_KEY`)                                                          |
| `ws_example`                 | Streams market-channel orderbook messages                                                    |
| `user_stream_example`        | Streams your own order and trade events (`PRIVATE_KEY`)                                      |
| `order_flow_example`         | Estimates, places, and settles a market or post-only limit order; dry run unless `--execute` |
| `position_example`           | Split, merge, or redeem from an EOA or Safe; dry run unless `--execute`                      |
| `approvals_example`          | Lists and grants missing trading approvals; dry run unless `--execute`                       |
| `uma_oracle_watch`           | Streams UMA adapter lifecycle events over Polygon JSON-RPC                                   |
| `condition_resolution_watch` | Streams Conditional Tokens resolution and redemption events                                  |
| `evm_event_indexer_example`  | Persistent HTTP catch-up + live WebSocket indexer with a cursor file                         |
| `feed_latency_benchmark`     | Compares receive timing across the Polymarket market WS and a Polygon RPC WS                 |
| `polymarket_arb`             | Analysis-only scan of complementary YES/NO books (`--15m --symbol btc --fetch-only`)         |

Examples that call Polymarket services, and `order_test`, read
`POLYMARKET_ENV` (`production` by default, or `preproduction`).

`polymarket_arb` rejects `--live`: the CLOB batch endpoint processes orders
independently, so two complementary FOK orders are not an atomic trade.

## Performance

Hot paths are measured by small benchmark targets
(`-DPOLYMARKET_CLIENT_BUILD_BENCHMARKS=ON`). Best of 7 runs, Release build,
Apple M4 Max, real-length 77-digit token IDs:

| Workload                                        | Time per operation |
| ----------------------------------------------- | ------------------ |
| Parse + apply a 2-change `price_change` message | 0.41 µs            |
| Parse + apply a 100-level book snapshot         | 3.7 µs             |
| Sign a CLOB V2 order (EIP-712, secp256k1)       | 13.3 µs            |
| Serialize a `POST /order` body                  | 0.31 µs            |

Signing is bounded by the secp256k1 signature itself, which takes most of that
time. Over loopback, `post_order` adds a few microseconds to a bare libcurl POST
on the same connection.

Methodology and how to compare branches: [docs/benchmarks.md](docs/benchmarks.md).

## Documentation

| Guide                                                | Topic                                                  |
| ---------------------------------------------------- | ------------------------------------------------------ |
| [Order flow](docs/order-flow.md)                     | Fill estimates, one-call orders, settlement waits      |
| [Networking](docs/networking.md)                     | Proxies, VPN interfaces, WebSocket routing, geoblock   |
| [Position operations](docs/position-operations.md)   | Split, merge, redeem, approvals, Safe relayer          |
| [Polygon indexing](docs/polygon-indexing.md)         | JSON-RPC watchers, persistent indexer, reorg handling  |
| [CLOB V2 migration](docs/clob-v2-migration.md)       | V2 order signing and exchange contracts                |
| [Protocol V2 markets](docs/protocol-v2-markets.md)   | Trading V2 markets alongside CTF markets               |
| [Benchmarks](docs/benchmarks.md)                     | Benchmark targets and methodology                      |
| [Migration guide](docs/migration.md)                 | Upgrading between major versions                       |
| [v4.0.0 release notes](docs/releases/v4.0.0.md)      | New APIs, compatibility changes, and validation limits |
| [Protocol development](docs/protocol-development.md) | Rules for protocol, signing, and stream lifecycle work |
| [Releasing](docs/releasing.md)                       | Release process for maintainers                        |

## Contributing

Contributions are welcome. Start with [CONTRIBUTING.md](CONTRIBUTING.md) for
coding rules, commit format, and the checks CI runs. Coding agents (Claude Code,
Codex, Cursor, Copilot) start with [AGENTS.md](AGENTS.md).

```bash
./build.sh   # build everything and run the offline test suite
```

Bugs and feature requests go to [Issues](https://github.com/SebastianBoehler/polymarket-cpp-client/issues);
security reports follow [SECURITY.md](SECURITY.md).

## Disclaimer

This is an independent open-source project, not affiliated with or endorsed by
Polymarket. Trading involves risk of loss; test with small sizes and read the
code paths you depend on. You are responsible for complying with Polymarket's
terms and the laws of your jurisdiction.

## License

[MIT](LICENSE)

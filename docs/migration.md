# Migration guide

Rebuild consumers against matching headers and libraries whenever you upgrade.
Release notes for each version live in [`docs/releases/`](releases/).

## v5

Two source changes need edits, and every consumer must rebuild:

- `positions_pager`, `redeemable_positions_pager`, and
  `mergeable_positions_pager` take a `PageRequest` to resume instead of a
  `size_t` offset. Drop the offset argument, or pass a saved
  `Paginator::resume_token()`.
- Braced `get_open_orders({})` and `get_open_orders({"0x..."})` calls no longer
  compile. Call `get_open_orders()` or pass a `std::string`.

Public layouts changed, including `ClobClient`, `Config`, `WebSocketOptions`,
`WebSocketStats`, `DataPosition`, and `DataResolution`. CMake package version
checks reject a v4 requirement against v5; update
`find_package(polymarket_client 4 ...)` to request version 5 if you specify a
major version.

### Trading approvals

`required_trading_approvals()` now also grants the CTF Neg Risk Adapter
(`0xd91E80cF2E7be2e162c6513ceD06f1dD0dA35296`) a max pUSD allowance and
ConditionalTokens operator approval, which the CLOB checks on orders in CTF
neg-risk markets. Wallets set up with an earlier version report
`is_fully_approved == false` until `setup_trading_approvals()` sends the two
missing approvals.

### Data API v2

Polymarket retired Data API v1 and the CLOB `/prices-history` route; both now
return HTTP 410. `get_positions`, `get_redeemable_positions`, and
`get_mergeable_positions` read `GET /v2/positions` and follow its cursors.
`positions_pager`, `redeemable_positions_pager`, and
`mergeable_positions_pager` now take a `PageRequest` to resume instead of an
offset, because the v2 endpoint pages with cursors. The
`Position` layout is unchanged: `asset` holds `token_id`, `size` holds
`current_size`, `initial_value` holds `entry_cost_usdc`, `cash_pnl` holds
`unrealized_pnl`, `total_bought` holds `total_size` (shares), and `cur_price`
holds `current_price`. `end_date` is now `YYYY-MM-DD`, null descriptive fields
become empty strings, and an unlabeled outcome reports `outcome_index` 999.

`get_prices_history` reads `GET /v2/prices-history` from the Data API. Absolute
windows are limited to 15 days. `fidelity` is still minutes but is sent as
`bucket_seconds`; its default is now empty, letting the API choose a bucket,
and the API's per-interval minimums apply (10 minutes for `max`, `all`, and
`1m`; 5 for `1w`). Invalid tokens, windows, intervals, or fidelity values throw
`std::invalid_argument` before any request.

### CLOB changes of December 14, 2026

Source compatible except for braced `get_open_orders` calls (below).
`ClobClient` gained a member, so rebuild consumers.

- `GET /data/orders` now rejects `asset_id` without `market`. Filter by asset
  with `get_open_orders_result(OpenOrderFilter{market, asset_id})` or the
  matching `open_orders_pager` overload. An asset-only filter fails with
  `InvalidArgument` before any request. Braced calls such as
  `get_open_orders({})` or `get_open_orders({"0x..."})` are now ambiguous;
  pass a `std::string` or no argument.
- `associate_trades` and every `fee_rate_bps` field are deprecated but still
  parsed. Track fills with `size_matched` and trades, and read fees from the
  market fee schedule.
- New opt-in order-safety heartbeats: `send_order_heartbeat`,
  `start_order_heartbeats`, and `stop_order_heartbeats`. `start_heartbeat` is
  unchanged and still only keeps HTTP connections warm.
- `UserStream` treats a `Channel buffer full` close as a gap, whatever its close
  code, and reconnects instead of reporting a credential rejection. Reconcile in
  `on_stream_recovered` as before.
- `TradeStatusTracker` no longer lets a late `FAILED` replace `CONFIRMED`. On
  NEX a `FAILED` fill can still be confirmed later, so check `get_trade` before
  treating a `TransactionFailed` settlement as final.

### Data API and Gamma additions of December 2026

Source compatible, but `DataPosition` and `DataResolution` gained members, so
rebuild everything that includes the headers.

- `DataPosition` carries `event_title` and `group_item_title`, both empty when
  unavailable. `DataPositionFilter::sort_by` accepts `AVG_PRICE`, except with a
  user's `CLOSED` or `REDEEMABLE_LOST` positions, which fail with
  `InvalidArgument` because the Data API answers them with HTTP 400.
- `DataClient::positions_snapshot_pager` reads `GET /v2/positions/snapshot`.
- `DataResolution::uma` holds the UMA request state of Protocol V2 markets that
  resolve through UMA, and stays unset for other rows.
- `GammaClient::market_clarifications_pager` reads `GET /market-clarifications`.

### Latency and order concurrency

Source compatible, but `WebSocketOptions`, `Config`, and `ClobClient` gained
members, so rebuild everything that includes the headers.

- `OrderbookManager` now honors the market feed's `epoch` and `seq` fields.
  Stale snapshots and duplicate deltas are ignored. A sequence gap or epoch
  change drops that book and requests a fresh snapshot, so expect brief
  resnapshots where a feed skips messages. Unsequenced feeds behave as before.
- Market frames are parsed strictly. Frames that repeat a field or carry a
  malformed `epoch` or `seq` are counted as parse errors instead of being
  applied.
- `post_orders` accepts any number of orders and sends them in requests of at
  most 15, the API limit. Previously, a longer list went out as one request,
  which the API rejects.
- New opt-ins: `WebSocketOptions::inline_dispatch`,
  `Config::ws_inline_dispatch`, `ClobClient::set_order_connections`, and
  `ClobClient::create_orders`. Defaults keep the previous threading behavior.

## v4

The string-based `ClobClient` constructors now accept only chain 137. Code such
as `ClobClient(url, 80002)` throws `std::invalid_argument`; it previously paired
that chain ID with production exchange addresses. For another deployment, pass
an `Environment` containing its endpoints, chain ID, and contract addresses.
Changing only the URL in a string constructor still changes only the production
CLOB host, not the Data API or contracts.

```cpp
#include <polymarket/clob_client.hpp>
#include <polymarket/environment.hpp>
#include <polymarket/position_client.hpp>

const auto env = polymarket::Environment::production();
polymarket::ClobClient client(env);
const auto stream_config = polymarket::Config::for_environment(env);
const auto position_config = polymarket::PositionClientConfig::for_environment(env);
```

For a fork or local chain, copy a preset and replace all endpoints and contracts
that differ before passing it to a client. `Environment::preproduction()` is
not a testnet: it uses Polygon mainnet and production contracts. Orders and
on-chain operations can use real funds, and API credentials are per environment.

Rebuild all consumers and shared plugins against matching v4 headers and
libraries. Public layouts changed, including `ClobClient`, `MarketFetcher`,
`PolymarketContracts`, `HttpClientOptions`, `WebSocketOptions`, `WebSocketStats`,
`Config`, and `SdkError`. Include paths remain `<polymarket/...>` and the CMake
target remains `polymarket::client`. CMake package version checks reject a v3
requirement against v4; update `find_package(polymarket_client 3 ...)` to request
version 4 if you specify a major version.

Review these behavior changes when upgrading:

- Rate-limited reads now retry HTTP 429 up to twice using `Retry-After`, subject
  to a five-second maximum delay. Writes are not retried. Use
  `set_rate_limit_retry(std::nullopt)` to disable read retries on `ClobClient`.
- Heartbeats no longer contribute to HTTP connection statistics or last-request
  metrics. A caller-supplied `tick_size` is checked against a cached minimum
  when available; otherwise the server validates it.
- Settlement waits require final transaction hashes for confirmed fills. A
  confirmation without hashes triggers REST reconciliation and remains pending
  if the hashes are still missing.
- `SdkErrorCode` adds `InsufficientLiquidity`, `Timeout`, and
  `TransactionFailed`. Update exhaustive switches.

See [the v4.0.0 release notes](releases/v4.0.0.md) for the new data clients,
pagers, streams, and trading helpers.

## v3

Public headers now live under `polymarket/`. Update includes such as
`#include <http_client.hpp>` to `#include <polymarket/http_client.hpp>`.
The CMake target remains `polymarket::client`. Rebuild consumers with the v3
headers and libraries. Flat compatibility headers are not installed. Use a clean install prefix;
installing over v2 does not remove its old flat headers.

## v2

Version 2 is not binary-compatible with v1: several public concrete types grew
to support safe concurrency, stream recovery, metadata caching, and resumable
indexing. Recompile consumers against the v2 headers and archive. `OrderSigner`
is now explicitly non-copyable (moving remains supported), and balance/allowance
methods accept an optional conditional-token ID. `BalanceAllowance::allowances`
is now a per-spender map matching the V2 response. `RewardsInfo` and
`EarningsInfo` now expose V2 reward configs, market metadata, addresses, and
rates; the invented v1 `reward_epoch` and `epoch` fields were removed.
`Position` now includes the Data API's total/realized PnL, icon, event slug,
and opposite-outcome fields. Market-list methods now return `ClobMarketPage`
so callers retain `next_cursor`; read markets from its `data` member.
`create_market_order` now returns `PreparedOrder`, which keeps the FAK/FOK
execution policy beside the signature, and posting a raw `SignedOrder` requires
an explicit `OrderType`; its no-type overload defaults to FAK, matching the
combined create-and-post helper. Unsupported order-type enum values throw
instead of silently becoming GTC. `OrderResponse` now retains asynchronous
`trade_ids`, and `OpenOrder` retains owner/maker identities, associated trades,
and outcome. `Trade` now matches the V2 response, including nested
maker orders, owner/maker identities, bucket index, trader side, and optional
error information. The no-op `Config::max_combined` and `Config::size_usdc`
members were removed. `get_fee_rate` now requires a token ID;
`get_rewards_markets()` is replaced by `get_rewards_markets_current()` or the
condition-ID overload; and `Notification` now carries numeric `type`, `owner`,
and structured `payload` fields. Authentication now requires both signer and
API credentials, and an empty order tick size resolves market metadata.

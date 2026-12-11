# Protocol V2 Market Trading

Polymarket creates new markets on Polymarket Protocol V2 from December 1, 2026.
Existing CTF markets keep their contracts, so integrations trade both. This
page covers CLOB trading on V2 markets. Split, merge and redeem are in
[position-operations.md](position-operations.md).

Keep two version numbers apart. CLOB V2 (April 2026) is the order format both
market kinds use. Protocol V2 is the position system of the new markets.

|                          | CTF market (`version: "v1"`)              | Protocol V2 market (`version: "v2"`)            |
| ------------------------ | ----------------------------------------- | ----------------------------------------------- |
| Outcome trading ID       | Gamma `clobTokenIds` (JSON-encoded array) | Gamma `positionIds` (array)                     |
| Order verifying contract | CTF Exchange or Neg Risk CTF Exchange     | ExchangeV3 (neg-risk included)                  |
| EIP-712 domain version   | `"2"`                                     | `"3"`                                           |
| Balance `asset_type`     | `CONDITIONAL`                             | `CONDITIONAL-V2`                                |
| BUY approval             | pUSD `approve(exchange)`                  | pUSD `approve(ExchangeV3)`                      |
| SELL approval            | CTF `setApprovalForAll(exchange)`         | PositionManager `setApprovalForAll(ExchangeV3)` |
| Resolution in Gamma      | `umaResolutionStatus`                     | `resolutionStatus`                              |

The signed order struct is the same for both. pUSD stays `COLLATERAL`.

## API

`include/polymarket/market_protocol.hpp` defines `MarketProtocol { Ctf, V2 }`
and the helpers below.

- `market_protocol_from_version("v1" | "v2")` throws for missing or
  unsupported versions.
- `is_v2_position_id(id)` tests the V2 position ID namespace (bits 40 to 103
  are zero). The official SDKs route orders with the same rule. CTF token IDs
  are keccak hashes and fall outside it.
- `order_domain_version(protocol)` returns `"2"` or `"3"`.
- `conditional_asset_type(protocol)` returns `CONDITIONAL` or `CONDITIONAL-V2`.
- `v2_resolution_status_from_string` parses `inactive`, `active` and `resolved`.

### Orders

`CreateOrderParams::protocol` and `CreateMarketOrderParams::protocol` are
`std::optional<MarketProtocol>`.

- Unset: the client follows `is_v2_position_id(token_id)`, as the official
  SDKs do. A V2 position ID signs for ExchangeV3 with domain `"3"`.
- Set: the value must agree with that rule. A CTF token ID marked `V2`, or a
  V2 position ID marked `Ctf`, fails with `InvalidArgument` before any request.
- V2 orders skip the `/neg-risk` lookup and ignore `neg_risk`; every V2 order
  settles on ExchangeV3.

```cpp
polymarket::CreateOrderParams params;
params.token_id = market.token_yes;   // from MarketFetcher or Gamma
params.protocol = market.protocol;    // optional assertion
params.price = 0.5;
params.size = 10;
auto order = client.create_order_result(params);
```

At the signer level, `OrderSigner::sign_order(order, exchange, MarketProtocol::V2)`
signs with domain `"3"` and rejects token IDs outside the V2 namespace. The
two-argument overloads keep domain `"2"`. `ClobClient::get_exchange_v3_address()`
and `PolymarketContracts::order_exchange(protocol, neg_risk)` return the
verifying contract.

### Market metadata

- `detail::parse_gamma_market_json` (used by `MarketFetcher` discovery) picks
  outcome IDs by Gamma `version`, even when both ID fields are present. It
  skips markets with a missing or unsupported version, missing or non-decimal
  IDs, or V2 IDs outside the V2 namespace. `MarketState::protocol` records the
  result.
- `ClobMarket::protocol` comes from the CLOB market `version`. Responses
  without the field are CTF markets; unsupported values reject the record.
- `MarketPositionContext::resolution_status` holds Gamma `resolutionStatus`
  for V2 markets.

`OrderbookRuntime::get_market()` snapshots do not carry `protocol` yet (they
also omit `neg_risk`). Order creation does not depend on it because the token
ID decides.

### Balances and approvals

```cpp
client.update_balance_allowance(polymarket::conditional_asset_type(market.protocol),
                                market.token_yes);
```

`required_trading_approvals()` already grants pUSD `approve(ExchangeV3, max)`
and PositionManager `setApprovalForAll(ExchangeV3, true)`. All pUSD allowances
in that set are the maximum, which the CLOB requires from December 29, 2026.
Like the official SDKs, the set does not include the CTF Neg Risk Adapter
(`0xd91E80cF2E7be2e162c6513ceD06f1dD0dA35296`), which the CLOB still checks
for orders on CTF neg-risk markets. Grant it with `approve_erc20` and
`approve_erc1155_for_all` when you trade those markets.

## Verification

- `tests/test_order_signer_protocol_v2.cpp`: EOA, `POLY_PROXY` and `POLY_1271`
  BUY signatures and an EOA SELL signature for domain `"3"`. They were
  generated with py-sdk `f4b42a0` (`build_order_typed_data`,
  `build_order_signature`, `eth_account`). The same script reproduces the
  domain `"2"` vectors in `tests/test_order_signer_v2.cpp`.
- `src/clob_protocol_v2_contract_tests.cpp`: high-level routing, mismatch
  rejection before network I/O, and the `CONDITIONAL-V2` query.
- `tests/test_market_protocol.cpp`: version parsing, the ID namespace (cases
  from py-sdk `tests/unit/test_poly_v2.py`), Gamma ID selection with live
  response shapes, CLOB versions and exchange routing.

No V2 order was placed or filled; these are local contract tests.

## References

- https://docs.polymarket.com/migrate/polymarket-v2/api-integrations.md
- https://docs.polymarket.com/migrate/polymarket-v2/sdk-integrations.md
- https://docs.polymarket.com/resources/contracts.md
- https://docs.polymarket.com/trading/wallets-auth.md#set-up-trading-approvals
- https://docs.polymarket.com/changelog.md
- https://github.com/Polymarket/py-sdk (`f4b42a0`): `_internal/protocol.py`,
  `_internal/actions/orders/{context,orders,typed_data,allowance}.py`,
  `_internal/actions/relayer/approvals.py`

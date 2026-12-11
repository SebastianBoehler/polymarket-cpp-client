#pragma once

#include "polymarket/market_events.hpp"

#include <string_view>

namespace polymarket::detail
{
    // Parse one market-channel event object, such as a MarketEventSpan's
    // json. Required fields, types, and numeric ranges are enforced; unknown
    // members are skipped. Malformed input throws std::invalid_argument or
    // std::out_of_range. received_ns is left for the caller to set.
    BestBidAsk parse_best_bid_ask(std::string_view json);
    LastTradePrice parse_last_trade_price(std::string_view json);
    NewMarket parse_new_market(std::string_view json);
    MarketResolved parse_market_resolved(std::string_view json);
} // namespace polymarket::detail

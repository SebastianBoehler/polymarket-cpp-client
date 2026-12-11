#pragma once

#include "polymarket/order_signer.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace polymarket
{
    // Market-channel events besides order book updates
    // (docs.polymarket.com/api-reference/wss/market). Prices and sizes are
    // parsed from the wire decimals; timestamp_ms is the server's Unix time in
    // milliseconds and received_ns the local now_ns() receipt time.

    // Parent event of a grouped market (`event_message`). Absent fields are empty.
    struct MarketEventGroup
    {
        std::string id;
        std::string ticker;
        std::string slug;
        std::string title;
        std::string description;
    };

    // `best_bid_ask`: the top of book changed. Requires custom features.
    struct BestBidAsk
    {
        std::string asset_id;
        std::string market;   // condition ID
        double best_bid{0.0}; // in [0, 1]
        double best_ask{0.0}; // in [0, 1]
        double spread{0.0};
        uint64_t timestamp_ms{0};
        uint64_t received_ns{0};
    };

    // `last_trade_price`: a trade executed. The deprecated fee_rate_bps
    // field is not read.
    struct LastTradePrice
    {
        std::string asset_id;
        std::string market; // condition ID
        double price{0.0};
        double size{0.0};
        OrderSide side{OrderSide::BUY}; // taker side
        uint64_t timestamp_ms{0};
        std::string transaction_hash; // empty when not sent
        uint64_t received_ns{0};
    };

    // `new_market`: a market was created. Requires custom features; the
    // server sends it for every new market, not only subscribed ones.
    // Optional fields that were not sent are empty.
    struct NewMarket
    {
        std::string id; // Gamma market ID
        std::string question;
        std::string market; // condition ID
        std::string slug;
        std::string description;
        std::vector<std::string> asset_ids; // one per outcome, same order
        std::vector<std::string> outcomes;
        std::optional<MarketEventGroup> event;
        uint64_t timestamp_ms{0};
        std::vector<std::string> tags;
        std::string condition_id;
        std::optional<bool> active;
        std::vector<std::string> clob_token_ids;
        std::string sports_market_type;
        std::string line;
        std::string game_start_time; // as sent; not always RFC 3339
        std::string order_price_min_tick_size;
        std::string group_item_title;
        uint64_t received_ns{0};
    };

    // `market_resolved`: a market settled. Requires custom features.
    struct MarketResolved
    {
        std::string id;     // Gamma market ID
        std::string market; // condition ID
        std::vector<std::string> asset_ids;
        std::string winning_asset_id; // one of asset_ids
        std::string winning_outcome;
        std::optional<MarketEventGroup> event;
        uint64_t timestamp_ms{0};
        std::vector<std::string> tags;
        uint64_t received_ns{0};
    };

    using BestBidAskCallback = std::function<void(const BestBidAsk &event)>;
    using LastTradePriceCallback = std::function<void(const LastTradePrice &event)>;
    using NewMarketCallback = std::function<void(const NewMarket &event)>;
    using MarketResolvedCallback = std::function<void(const MarketResolved &event)>;
} // namespace polymarket

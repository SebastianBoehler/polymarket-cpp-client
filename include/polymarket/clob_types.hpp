#pragma once

#include "polymarket/order_signer.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace polymarket
{
    // Order types supported by Polymarket
    enum class OrderType
    {
        GTC, // Good-Til-Cancelled
        GTD, // Good-Til-Date
        FOK, // Fill-Or-Kill
        FAK  // Fill-And-Kill
    };

    // Order response from API
    struct OrderResponse
    {
        bool success{false};
        std::string error_msg;
        std::string order_id;
        std::vector<std::string> transaction_hashes;
        std::vector<std::string> trade_ids;
        std::string status;
        std::string taking_amount; // Shares received
        std::string making_amount; // USDC spent
    };

    // Open order info
    struct OpenOrder
    {
        std::string id;
        std::string owner;
        std::string maker_address;
        std::string market;
        std::string asset_id;
        std::string side;
        std::string original_size;
        std::string size_matched;
        std::string price;
        std::string status;
        // Deprecated by the CLOB (Dec 14, 2026): may be absent or empty even
        // for filled orders. Use size_matched and trades instead.
        std::vector<std::string> associate_trades;
        std::string outcome;
        std::string created_at;
        std::string expiration;
        std::string order_type;
    };

    // Filters for GET /data/orders. The CLOB rejects asset_id without market
    // from Dec 14, 2026, so the client fails such a filter with
    // InvalidArgument before sending a request.
    struct OpenOrderFilter
    {
        std::string market;   // condition ID
        std::string asset_id; // token or position ID; requires market
    };

    // Acknowledgement of an accepted order-safety heartbeat
    // (ClobClient::send_order_heartbeat).
    struct OrderHeartbeat
    {
        std::string heartbeat_id; // ID the next heartbeat must carry
    };

    struct MakerOrder
    {
        std::string order_id;
        std::string owner;
        std::string maker_address;
        std::string matched_amount;
        std::string price;
        // Deprecated: always "0" or empty. Fees are set at match time from the
        // market fee schedule.
        std::string fee_rate_bps;
        std::string asset_id;
        std::string outcome;
        std::string side;
    };

    // Authenticated Trade V2 response
    struct Trade
    {
        std::string id;
        std::string taker_order_id;
        std::string market;
        std::string asset_id;
        std::string side;
        std::string size;
        std::string fee_rate_bps; // Deprecated: always "0" or empty
        std::string price;
        std::string status;
        std::string match_time;
        std::string last_update;
        std::string outcome;
        uint32_t bucket_index{0};
        std::string owner;
        std::string maker_address;
        std::vector<MakerOrder> maker_orders;
        std::string transaction_hash;
        std::string trader_side;
        std::optional<std::string> error_msg;
    };

    // Final state of the fills an order matched when it was posted.
    struct OrderSettlement
    {
        // Unique hashes of fills that did not fail, in trade_ids order.
        std::vector<std::string> transaction_hashes;
        // Each fill once CONFIRMED or FAILED, in trade_ids order.
        std::vector<Trade> trades;
    };

    // Balance/Allowance info
    struct BalanceAllowance
    {
        std::string balance;
        std::map<std::string, std::string> allowances;
    };

    // Price info
    struct PriceInfo
    {
        std::string token_id;
        double price{0.0};
    };

    // Midpoint info
    struct MidpointInfo
    {
        std::string token_id;
        double mid{0.0};
    };

    // Spread info
    struct SpreadInfo
    {
        std::string token_id;
        double spread{0.0};
    };

    // Tick size info
    struct TickSizeInfo
    {
        std::string minimum_tick_size;
    };

    // Neg risk info
    struct NegRiskInfo
    {
        bool neg_risk{false};
    };

    // Order scoring result
    struct OrderScoringResult
    {
        bool scoring{false};
    };

    // Create order parameters
    struct CreateOrderParams
    {
        std::string token_id;
        double price{0.0};
        double size{0.0};
        OrderSide side{OrderSide::BUY};
        std::string tick_size;
        std::string expiration = "0";
        std::string metadata = "0x0000000000000000000000000000000000000000000000000000000000000000";
        std::string builder_code = "0x0000000000000000000000000000000000000000000000000000000000000000";
        std::optional<bool> neg_risk; // If set, skips API call to fetch neg_risk; unused for V2
        // Market protocol of token_id (Gamma `version`). If unset, it follows
        // is_v2_position_id(token_id), as the official SDKs do; if set, it must
        // agree with that rule or order creation fails with InvalidArgument.
        // V2 orders are signed for ExchangeV3 with EIP-712 domain version "3".
        std::optional<MarketProtocol> protocol;
    };

    // Create market order parameters
    struct CreateMarketOrderParams
    {
        std::string token_id;
        double amount{0.0}; // USDC for BUY, shares for SELL
        OrderSide side{OrderSide::BUY};
        std::optional<double> price; // Optional price limit
        std::string tick_size;
        std::string metadata = "0x0000000000000000000000000000000000000000000000000000000000000000";
        std::string builder_code = "0x0000000000000000000000000000000000000000000000000000000000000000";
        std::optional<bool> neg_risk; // If set, skips API call to fetch neg_risk; unused for V2
        // Market protocol of token_id (Gamma `version`). If unset, it follows
        // is_v2_position_id(token_id), as the official SDKs do; if set, it must
        // agree with that rule or order creation fails with InvalidArgument.
        // V2 orders are signed for ExchangeV3 with EIP-712 domain version "3".
        std::optional<MarketProtocol> protocol;
    };

    // Limit order for ClobClient::place_limit_order.
    struct PlaceLimitOrderParams
    {
        std::string token_id;
        double price{0.0};
        double size{0.0};
        OrderSide side{OrderSide::BUY};
        // Rejected instead of matched if it would cross the book on arrival.
        bool post_only{false};
        // Unix seconds. Set: posted as GTD, at least 180 s ahead to allow for
        // latency and clock skew. Unset: posted as GTC.
        std::optional<std::uint64_t> expiration;
        std::string tick_size; // Empty uses the market minimum
        std::string metadata = "0x0000000000000000000000000000000000000000000000000000000000000000";
        std::string builder_code =
            "0x0000000000000000000000000000000000000000000000000000000000000000";
        std::optional<bool> neg_risk; // If set, skips API call to fetch neg_risk
    };

    // Market order for ClobClient::place_market_order.
    struct PlaceMarketOrderParams
    {
        std::string token_id;
        OrderSide side{OrderSide::BUY};
        double amount{0.0}; // Collateral to spend for BUY, shares to sell for SELL
        // Most a BUY pays, or least a SELL accepts, per share. Set: the order
        // is signed at this price without fetching the book. Unset: the price
        // comes from walking the current book.
        std::optional<double> worst_price;
        OrderType order_type{OrderType::FAK}; // FAK or FOK
        std::string tick_size;                // Empty uses the market minimum
        std::string metadata = "0x0000000000000000000000000000000000000000000000000000000000000000";
        std::string builder_code =
            "0x0000000000000000000000000000000000000000000000000000000000000000";
        std::optional<bool> neg_risk; // If set, skips API call to fetch neg_risk
    };

    // Signed order paired with the execution policy used when posting it.
    struct PreparedOrder
    {
        PreparedOrder() = delete;
        PreparedOrder(SignedOrder signed_order, OrderType type)
            : order(std::move(signed_order)), order_type(type) {}

        SignedOrder order;
        OrderType order_type;
    };

    using BatchOrderEntry = PreparedOrder;

    struct PriceHistoryPoint
    {
        uint64_t timestamp{0};
        double price{0.0};
    };

    struct LiveActivityMarket
    {
        std::string condition_id;
        int64_t id = 0;
        std::string question;
        std::string market_slug;
        std::string event_slug;
        std::string series_slug;
        std::string icon;
        std::string image;
        std::vector<std::string> tags;
    };

    struct Notification
    {
        uint32_t type{0};
        std::string owner;
        nlohmann::json payload;
    };

    struct RewardToken
    {
        std::string token_id;
        std::string outcome;
        std::string price;
    };

    struct RewardsConfig
    {
        std::string id;
        std::string asset_address;
        std::string start_date;
        std::string end_date;
        std::string rate_per_day;
        std::string total_rewards;
        std::string total_days;
    };

    struct RewardsInfo
    {
        std::string condition_id;
        std::string question;
        std::string market_slug;
        std::string event_slug;
        std::string image;
        std::string rewards_max_spread;
        std::string rewards_min_size;
        std::string market_competitiveness;
        std::vector<RewardToken> tokens;
        std::vector<RewardsConfig> rewards_config;
    };

    struct EarningsInfo
    {
        std::string date;
        std::string condition_id;
        std::string asset_address;
        std::string maker_address;
        std::string earnings;
        std::string asset_rate;
    };

    struct FeeRateInfo
    {
        std::string maker;
        std::string taker;
        std::string base_fee;
    };

    // A wallet position from Data API GET /v2/positions. Field names predate
    // the v2 schema; the v2 source field is noted where the name differs.
    struct Position
    {
        std::string proxy_wallet;
        std::string asset; // token_id
        std::string condition_id;
        double size{0.0}; // current_size: shares currently held
        double avg_price{0.0};
        double initial_value{0.0}; // entry_cost_usdc: fee-exclusive cost of the holding
        double current_value{0.0};
        double cash_pnl{0.0}; // unrealized_pnl: current_value - entry_cost_usdc
        double percent_pnl{0.0};
        double total_bought{0.0}; // total_size: lifetime shares bought
        double realized_pnl{0.0};
        double percent_realized_pnl{0.0};
        double cur_price{0.0}; // current_price
        bool redeemable{false};
        bool mergeable{false};
        std::string title;
        std::string slug;
        std::string icon;
        std::string event_slug;
        std::string outcome;
        int outcome_index{0}; // 0 or 1; 999 when the Data API cannot label it
        std::string opposite_outcome;
        std::string opposite_asset; // opposite_token_id
        std::string end_date;       // YYYY-MM-DD
        bool negative_risk{false};
    };
}

#pragma once

#include "polymarket/websocket_client.hpp"
#include "polymarket/types.hpp"
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace polymarket::detail
{
    struct QueuedMessage
    {
        std::string payload;
        uint64_t generation{0};
    };

    enum class QueuePushResult
    {
        Accepted,
        Gap,
        Closed
    };

    // Market-feed sequencing (epoch, seq). Unsequenced data has no epoch.
    // The epoch is kept as a 64-bit hash of its text to stay allocation-free.
    struct StreamSequence
    {
        bool sequenced{false};
        uint64_t epoch{0};
        uint64_t seq{0};
    };

    struct MarketPriceChange
    {
        bool bid{false};
        PriceLevel level;
        StreamSequence sequence;
    };

    struct MarketBookEvent
    {
        std::string asset_id;
        bool snapshot{false};
        std::vector<PriceLevel> bids;
        std::vector<PriceLevel> asks;
        std::vector<MarketPriceChange> changes;
        StreamSequence sequence; // snapshots only
    };

    // Market-channel events other than book and price_change.
    enum class MarketEventKind : unsigned char
    {
        Other,
        BestBidAsk,
        LastTradePrice,
        TickSizeChange,
        NewMarket,
        MarketResolved
    };

    // One such event located in a frame: `json` is its object within the
    // frame text, and `book_events_before` counts the book events that
    // precede it, so callers can keep frame order.
    struct MarketEventSpan
    {
        MarketEventKind kind{MarketEventKind::Other};
        std::string_view json;
        std::size_t book_events_before{0};
    };

    struct MarketTickSizeChange
    {
        std::string asset_id;
        std::string new_tick_size;
    };

    class BoundedMessageQueue
    {
    public:
        explicit BoundedMessageQueue(std::size_t limit);

        QueuePushResult push(QueuedMessage message);
        std::optional<QueuedMessage> pop();
        // Empty when `timeout` passes first or the queue is closed.
        std::optional<QueuedMessage> pop_for(std::chrono::milliseconds timeout);
        bool closed() const;
        std::size_t discard_pending();
        void record_drop();
        void close();
        void reset(std::size_t limit);
        uint64_t dropped() const;
        std::size_t size() const;

    private:
        mutable std::mutex mutex_;
        std::condition_variable cv_;
        std::deque<QueuedMessage> messages_;
        std::size_t limit_;
        bool closed_{false};
        uint64_t dropped_{0};
    };

    std::optional<TypedWebSocketMessage> parse_typed_message(const std::string &message);
    // custom_features requests best_bid_ask, new_market and market_resolved.
    std::string market_subscription_message(const std::vector<std::string> &asset_ids,
                                            bool custom_features = true);
    std::string market_subscription_update_message(const std::vector<std::string> &asset_ids,
                                                   bool subscribe, bool custom_features = true);
    bool reconnect_limit_reached(uint32_t retries, int max_reconnect_attempts);
    std::vector<MarketBookEvent> parse_market_book_events(const std::string &message);
    // As parse_market_book_events, and also locates the other known event
    // types in `others` (spans into `message`) without parsing their members.
    std::vector<MarketBookEvent> parse_market_frame(const std::string &message,
                                                    std::vector<MarketEventSpan> &others);
    void apply_market_price_change(Orderbook &book, const MarketPriceChange &change);
    void apply_market_book_event(Orderbook &book,
                                 const MarketBookEvent &event,
                                 uint64_t received_ns);
    std::optional<MarketTickSizeChange> parse_market_tick_size_change(const std::string &message);
}

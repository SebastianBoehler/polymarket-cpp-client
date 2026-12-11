#pragma once

#include "polymarket/orderbook.hpp"
#include "websocket_resilience.hpp"

#include <cstdint>
#include <memory>
#include <functional>
#include <optional>
#include <unordered_map>

namespace polymarket::detail
{
    using ArbCallbackAdmission = std::function<bool()>;

    struct StreamBookTop
    {
        double ask{0.0};
        double ask_size{0.0};
    };

    MarketState snapshot_market(const LiveMarketState &market);
    // Numeric fields only; enough to evaluate the arbitrage trigger.
    void snapshot_market_prices(const LiveMarketState &market, MarketState &state);
    void snapshot_market_identity(const LiveMarketState &market, MarketState &state);
    void reset_market_leg(LiveMarketState &market, const std::string &token_id);
    // Per-asset feed cursor. An asset has a cursor only once its snapshot
    // arrived; deltas for other assets are dropped.
    using StreamCursors = std::unordered_map<std::string, StreamSequence>;

    enum class StreamApply : std::uint8_t
    {
        Ignored, // no book yet, stale snapshot, or duplicate deltas
        Applied,
        Resync // sequence gap or epoch change: the asset's book was dropped
    };

    struct StreamApplyResult
    {
        StreamApply status{StreamApply::Ignored};
        StreamBookTop top;
        bool applied() const { return status == StreamApply::Applied; }
    };

    // Applies one event under the market-feed sequencing rules
    // (docs.polymarket.com/nex/market-feed-sequencing).
    StreamApplyResult apply_stream_book_event(std::unordered_map<std::string, Orderbook> &books,
                                              StreamCursors &cursors, const MarketBookEvent &event,
                                              uint64_t received_ns);
    void invalidate_stream_books(std::unordered_map<std::string, Orderbook> &books,
                                 StreamCursors &cursors);
    void dispatch_arb_callbacks(std::shared_ptr<LiveMarketState> market,
                                const MarketState &snapshot,
                                StreamGenerationPermit permit,
                                const ArbOpportunityCallback &legacy_callback,
                                const ArbOpportunitySnapshotCallback &snapshot_callback,
                                const ArbOpportunityPermitCallback &permit_callback,
                                const ArbCallbackAdmission &admit = {});
}

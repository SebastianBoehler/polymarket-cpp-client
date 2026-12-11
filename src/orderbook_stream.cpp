#include "orderbook_stream.hpp"

#include <algorithm>

namespace polymarket::detail
{
    MarketState snapshot_market(const LiveMarketState &live)
    {
        MarketState state;
        snapshot_market_prices(live, state);
        snapshot_market_identity(live, state);
        return state;
    }

    void snapshot_market_identity(const LiveMarketState &live, MarketState &state)
    {
        state.slug = live.slug;
        state.title = live.title;
        state.symbol = live.symbol;
        state.condition_id = live.condition_id;
        state.token_yes = live.token_yes;
        state.token_no = live.token_no;
        state.minimum_tick_size = live.minimum_tick_size;
        state.protocol = live.protocol;
    }

    void snapshot_market_prices(const LiveMarketState &live, MarketState &state)
    {
        state.best_ask_yes = live.best_ask_yes.load();
        state.best_ask_no = live.best_ask_no.load();
        state.best_ask_yes_size = live.best_ask_yes_size.load();
        state.best_ask_no_size = live.best_ask_no_size.load();
        state.minimum_order_size = live.minimum_order_size;
        state.end_time_ms = live.end_time_ms;
        state.neg_risk = live.neg_risk;
        state.fees_enabled = live.fees_enabled;
        state.fee_rate = live.fee_rate;
        state.fee_exponent = live.fee_exponent;
        state.last_update_ns = live.last_update_ns.load();
        state.last_update_yes_ns = live.last_update_yes_ns.load();
        state.last_update_no_ns = live.last_update_no_ns.load();
        state.update_count = live.update_count.load();
    }

    void reset_market_leg(LiveMarketState &market, const std::string &token_id)
    {
        if (token_id == market.token_yes)
        {
            market.best_ask_yes.store(0.0);
            market.best_ask_yes_size.store(0.0);
            market.last_update_yes_ns.store(0);
        }
        else if (token_id == market.token_no)
        {
            market.best_ask_no.store(0.0);
            market.best_ask_no_size.store(0.0);
            market.last_update_no_ns.store(0);
        }
        market.last_update_ns.store(std::max(market.last_update_yes_ns.load(),
                                             market.last_update_no_ns.load()));
    }

    namespace
    {
        StreamBookTop book_top(const Orderbook &book)
        {
            return book.asks.empty()
                       ? StreamBookTop{}
                       : StreamBookTop{book.asks.front().price, book.asks.front().size};
        }
    } // namespace

    StreamApplyResult apply_stream_book_event(std::unordered_map<std::string, Orderbook> &books,
                                              StreamCursors &cursors, const MarketBookEvent &event,
                                              uint64_t received_ns)
    {
        auto cursor = cursors.find(event.asset_id);
        if (event.snapshot)
        {
            const auto &incoming = event.sequence;
            if (cursor != cursors.end() && cursor->second.sequenced && incoming.sequenced &&
                cursor->second.epoch == incoming.epoch && incoming.seq < cursor->second.seq)
                return {}; // older snapshot of the same publisher
            auto &book = books[event.asset_id];
            apply_market_book_event(book, event, received_ns);
            if (cursor == cursors.end())
                cursors.emplace(event.asset_id, incoming);
            else
                cursor->second = incoming;
            return {StreamApply::Applied, book_top(book)};
        }
        if (cursor == cursors.end()) return {};
        const auto found = books.find(event.asset_id);
        if (found == books.end()) return {};
        auto &book = found->second;
        auto &position = cursor->second;
        bool applied = false;
        for (const auto &change : event.changes)
        {
            const auto &sequence = change.sequence;
            bool gap = false;
            if (!sequence.sequenced)
                gap = position.sequenced;
            else if (!position.sequenced)
                position = sequence; // first update after an unsequenced snapshot
            else if (sequence.epoch != position.epoch)
                gap = true;
            else if (sequence.seq <= position.seq)
                continue; // duplicate
            else if (sequence.seq != position.seq + 1)
                gap = true;
            else
                position.seq = sequence.seq;
            if (gap)
            {
                books.erase(found);
                cursors.erase(cursor);
                return {StreamApply::Resync, {}};
            }
            apply_market_price_change(book, change);
            applied = true;
        }
        if (!applied) return {};
        book.timestamp_ns = received_ns;
        return {StreamApply::Applied, book_top(book)};
    }

    void invalidate_stream_books(std::unordered_map<std::string, Orderbook> &books,
                                 StreamCursors &cursors)
    {
        books.clear();
        cursors.clear();
    }

    void dispatch_arb_callbacks(
        std::shared_ptr<LiveMarketState> market,
        const MarketState &snapshot,
        StreamGenerationPermit permit,
        const ArbOpportunityCallback &legacy_callback,
        const ArbOpportunitySnapshotCallback &snapshot_callback,
        const ArbOpportunityPermitCallback &permit_callback,
        const ArbCallbackAdmission &admit)
    {
        const auto admitted = [&] { return !admit || admit(); };
        if (legacy_callback && market && admitted())
            legacy_callback(*market, snapshot.combined());
        if (snapshot_callback && admitted())
            snapshot_callback(snapshot, snapshot.combined());
        if (permit_callback && admitted())
            permit_callback(snapshot, snapshot.combined(), permit);
    }
}

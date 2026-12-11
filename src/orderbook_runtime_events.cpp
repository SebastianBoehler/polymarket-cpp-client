// Market-channel events other than book updates: tick size changes update
// market state; the rest are parsed and delivered only while a callback for
// their type is registered.

#include "market_event_parser.hpp"
#include "orderbook_runtime.hpp"
#include "websocket_resilience.hpp"

#include <iostream>
#include <stdexcept>

namespace polymarket::detail
{
    void OrderbookRuntime::handle_market_event(const MarketEventSpan &span, uint64_t received_ns,
                                               uint64_t expected_generation,
                                               uint64_t expected_websocket_generation)
    {
        if (span.kind == MarketEventKind::TickSizeChange)
            return apply_tick_size_change(span, expected_generation, expected_websocket_generation);

        // Holds the callbacks alive even if the owner resets them meanwhile.
        const auto callbacks = callbacks_snapshot();
        const auto deliver = [&](const auto &callback, auto parse, const char *name)
        {
            if (!callback) return;
            decltype(parse(span.json)) event;
            try
            {
                event = parse(span.json);
            }
            catch (const std::exception &error)
            {
                report_parse_error(name, error);
                return;
            }
            event.received_ns = received_ns;
            if constexpr (requires { event.asset_id; })
            {
                if (!is_subscribed(event.asset_id)) return;
            }
            if (!stream_is_current(expected_generation, expected_websocket_generation)) return;
            callback(event);
        };

        switch (span.kind)
        {
        case MarketEventKind::BestBidAsk:
            deliver(callbacks->best_bid_ask, parse_best_bid_ask, "best_bid_ask");
            break;
        case MarketEventKind::LastTradePrice:
            deliver(callbacks->last_trade_price, parse_last_trade_price, "last_trade_price");
            break;
        case MarketEventKind::NewMarket:
            deliver(callbacks->new_market, parse_new_market, "new_market");
            break;
        case MarketEventKind::MarketResolved:
            deliver(callbacks->market_resolved, parse_market_resolved, "market_resolved");
            break;
        default:
            break;
        }
    }

    void OrderbookRuntime::apply_tick_size_change(const MarketEventSpan &span,
                                                  uint64_t expected_generation,
                                                  uint64_t expected_websocket_generation)
    {
        const auto tick = parse_market_tick_size_change(std::string(span.json));
        if (!tick)
        {
            report_parse_error("tick_size_change",
                               std::invalid_argument("unsupported or missing tick size"));
            return;
        }
        std::string condition_id;
        {
            std::lock_guard lock(subscriptions_mutex_);
            const auto condition = token_to_condition_.find(tick->asset_id);
            if (condition == token_to_condition_.end()) return;
            condition_id = condition->second;
        }
        std::unique_lock lock(markets_mutex_);
        if (!stream_is_current(expected_generation, expected_websocket_generation)) return;
        const auto market = markets_.find(condition_id);
        if (market != markets_.end()) market->second->minimum_tick_size = tick->new_tick_size;
    }

    bool OrderbookRuntime::is_subscribed(const std::string &asset_id) const
    {
        std::lock_guard lock(subscriptions_mutex_);
        return token_to_condition_.find(asset_id) != token_to_condition_.end();
    }

    void OrderbookRuntime::report_parse_error(const char *what, const std::exception &error)
    {
        parse_errors_++;
        if (!owner_active_.load(std::memory_order_acquire)) return;
        std::cerr << "[WS] Parse error in " << what << ": " << error.what() << '\n';
    }
} // namespace polymarket::detail

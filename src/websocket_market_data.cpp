#include "websocket_resilience.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

using json = nlohmann::json;

namespace polymarket::detail
{
    namespace
    {
        void validate_level(const PriceLevel &level)
        {
            if (!std::isfinite(level.price) || !std::isfinite(level.size) ||
                level.price <= 0.0 || level.price >= 1.0 || level.size < 0.0)
            {
                throw std::invalid_argument("orderbook level is invalid");
            }
        }

        bool supported_tick_size(const std::string &tick_size)
        {
            constexpr std::array<const char *, 6> supported{
                "0.1", "0.01", "0.005", "0.0025", "0.001", "0.0001"};
            return std::find(supported.begin(), supported.end(), tick_size) !=
                   supported.end();
        }

        void apply_change(std::vector<PriceLevel> &levels,
                          const PriceLevel &change,
                          bool bids)
        {
            const auto before = [bids](const PriceLevel &level, double price)
            {
                return bids ? level.price > price : level.price < price;
            };
            auto existing = std::lower_bound(levels.begin(), levels.end(),
                                             change.price, before);
            const bool same_price = existing != levels.end() &&
                                    std::abs(existing->price - change.price) < 1e-12;
            if (change.size <= 0.0)
            {
                if (same_price)
                {
                    levels.erase(existing);
                }
                return;
            }
            if (same_price)
            {
                *existing = change;
            }
            else
            {
                levels.insert(existing, change);
            }
        }
    }

    void apply_market_price_change(Orderbook &book, const MarketPriceChange &change)
    {
        validate_level(change.level);
        apply_change(change.bid ? book.bids : book.asks, change.level, change.bid);
    }

    void apply_market_book_event(Orderbook &book,
                                 const MarketBookEvent &event,
                                 uint64_t received_ns)
    {
        book.asset_id = event.asset_id;
        if (event.snapshot)
        {
            for (const auto &level : event.bids) validate_level(level);
            for (const auto &level : event.asks) validate_level(level);
            book.bids = event.bids;
            book.asks = event.asks;
            const auto descending = [](const auto &left, const auto &right)
            { return left.price > right.price; };
            const auto ascending = [](const auto &left, const auto &right)
            { return left.price < right.price; };
            // Parsed snapshots arrive in book order; sort others.
            if (!std::is_sorted(book.bids.begin(), book.bids.end(), descending))
                std::sort(book.bids.begin(), book.bids.end(), descending);
            if (!std::is_sorted(book.asks.begin(), book.asks.end(), ascending))
                std::sort(book.asks.begin(), book.asks.end(), ascending);
        }
        else
        {
            for (const auto &change : event.changes)
                apply_market_price_change(book, change);
        }
        book.timestamp_ns = received_ns;
    }

    std::optional<MarketTickSizeChange> parse_market_tick_size_change(const std::string &message)
    {
        const auto parsed = json::parse(message);
        if (!parsed.is_object() || parsed.value("event_type", "") != "tick_size_change")
        {
            return std::nullopt;
        }
        if (!parsed.contains("asset_id") || !parsed["asset_id"].is_string() ||
            !parsed.contains("new_tick_size") ||
            !parsed["new_tick_size"].is_string())
        {
            return std::nullopt;
        }
        MarketTickSizeChange change{parsed["asset_id"].get<std::string>(),
                                    parsed["new_tick_size"].get<std::string>()};
        if (change.asset_id.empty() ||
            !supported_tick_size(change.new_tick_size))
        {
            return std::nullopt;
        }
        return change;
    }
}

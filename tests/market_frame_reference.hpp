#pragma once

// The nlohmann-based market frame parser from v3.0.0, kept as a test oracle
// for the allocation-light scanner in src/market_frame_parser.cpp.

#include "websocket_resilience.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace polymarket::detail::reference
{
    using json = nlohmann::json;

    namespace
    {
        double json_number(const json &value)
        {
            double number = 0.0;
            if (value.is_string())
            {
                // Same grammar as std::stod without copying the string.
                const auto &text = value.get_ref<const std::string &>();
                char *end = nullptr;
                errno = 0;
                number = std::strtod(text.c_str(), &end);
                if (end == text.c_str())
                {
                    throw std::invalid_argument("orderbook number is not numeric");
                }
                if (errno == ERANGE)
                {
                    throw std::out_of_range("orderbook number is out of range");
                }
                if (end != text.c_str() + text.size())
                {
                    throw std::invalid_argument("orderbook number has trailing data");
                }
            }
            else
            {
                number = value.get<double>();
            }
            if (!std::isfinite(number))
            {
                throw std::invalid_argument("orderbook number must be finite");
            }
            return number;
        }

        PriceLevel parse_level(const json &level)
        {
            PriceLevel parsed{json_number(level.at("price")),
                              json_number(level.at("size"))};
            if (parsed.price <= 0.0 || parsed.price >= 1.0 || parsed.size < 0.0)
            {
                throw std::invalid_argument("orderbook level is outside the market range");
            }
            return parsed;
        }

        void parse_snapshot(const json &message, MarketBookEvent &event)
        {
            if (!message.contains("bids") || !message["bids"].is_array() ||
                !message.contains("asks") || !message["asks"].is_array())
            {
                throw std::invalid_argument(
                    "book snapshot requires bids and asks arrays");
            }

            // Emits each side in book order (bids descending, asks
            // ascending) so applying the snapshot needs no second sort.
            const auto parse_side =
                [](const json &levels, std::vector<PriceLevel> &output, bool bids)
            {
                output.reserve(levels.size());
                for (const auto &level : levels)
                {
                    if (!level.is_object())
                    {
                        throw std::invalid_argument(
                            "orderbook level must be an object");
                    }
                    output.push_back(parse_level(level));
                }
                const auto ordered = [bids](const PriceLevel &left, const PriceLevel &right)
                { return bids ? left.price > right.price : left.price < right.price; };
                if (!std::is_sorted(output.begin(), output.end(), ordered))
                    std::sort(output.begin(), output.end(), ordered);
                if (std::adjacent_find(output.begin(), output.end(),
                                       [](const PriceLevel &left, const PriceLevel &right)
                                       { return left.price == right.price; }) != output.end())
                {
                    throw std::invalid_argument("book snapshot contains a duplicate price");
                }
            };
            parse_side(message["bids"], event.bids, true);
            parse_side(message["asks"], event.asks, false);
        }

    }

    std::vector<MarketBookEvent> parse_market_book_events_reference(const std::string &message)
    {
        const auto parsed = json::parse(message);
        std::vector<MarketBookEvent> events;
        const auto handle_item = [&events](const json &item)
        {
            const auto event_type = item.value("event_type", "");
            if (event_type == "book")
            {
                if (!item.is_object() || !item.contains("asset_id") ||
                    !item["asset_id"].is_string())
                {
                    throw std::invalid_argument(
                        "book snapshot requires a string asset_id");
                }
                MarketBookEvent event;
                event.asset_id = item["asset_id"].get<std::string>();
                event.snapshot = true;
                if (event.asset_id.empty())
                {
                    throw std::invalid_argument(
                        "book snapshot asset_id must not be empty");
                }
                parse_snapshot(item, event);
                events.push_back(std::move(event));
            }
            else if (event_type == "price_change" && item.contains("price_changes"))
            {
                for (const auto &change : item["price_changes"])
                {
                    // Reference the parsed strings; like value(), get_ref
                    // throws on non-object changes and non-string fields.
                    if (!change.is_object())
                    {
                        throw std::invalid_argument("price change must be an object");
                    }
                    const auto asset_field = change.find("asset_id");
                    if (asset_field == change.end())
                    {
                        continue;
                    }
                    const auto &asset_id = asset_field->get_ref<const std::string &>();
                    if (asset_id.empty())
                    {
                        continue;
                    }
                    auto event = std::find_if(events.begin(), events.end(), [&asset_id](const auto &candidate)
                                              { return candidate.asset_id == asset_id; });
                    if (event == events.end())
                    {
                        events.push_back({asset_id});
                        event = std::prev(events.end());
                    }
                    const auto side_field = change.find("side");
                    const bool buy = side_field != change.end() &&
                                     side_field->get_ref<const std::string &>() == "BUY";
                    if (!buy && (side_field == change.end() ||
                                 side_field->get_ref<const std::string &>() != "SELL"))
                    {
                        throw std::invalid_argument(
                            "price change side must be BUY or SELL");
                    }
                    event->changes.push_back({buy, parse_level(change)});
                }
            }
        };

        if (parsed.is_array())
        {
            for (const auto &item : parsed)
                handle_item(item);
        }
        else
        {
            handle_item(parsed);
        }
        return events;
    }

}

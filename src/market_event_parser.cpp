// Typed parsers for the market-channel events that are not book updates.
// They run only for events a caller has a callback for, after the frame
// parser has validated the JSON syntax and located each event.

#include "market_event_parser.hpp"
#include "market_event_fields.hpp"

#include <algorithm>
#include <string>

namespace polymarket::detail
{
    using json_scan::Cursor;
    using market_scalar::read_once;
    using market_scalar::Scalar;
    using namespace market_event_fields;

    BestBidAsk parse_best_bid_ask(std::string_view json)
    {
        constexpr const char *type = "best_bid_ask";
        Scalar event_type, asset, market, bid, ask, spread, timestamp;
        scan(json, type,
             [&](std::string_view name, Cursor &value)
             {
                 if (name == "event_type")
                     read_once(event_type, value);
                 else if (name == "asset_id")
                     read_once(asset, value);
                 else if (name == "market")
                     read_once(market, value);
                 else if (name == "best_bid")
                     read_once(bid, value);
                 else if (name == "best_ask")
                     read_once(ask, value);
                 else if (name == "spread")
                     read_once(spread, value);
                 else if (name == "timestamp")
                     read_once(timestamp, value);
                 else
                     value.skip();
             });
        expect_type(event_type, type);
        BestBidAsk event;
        event.asset_id = required_id(asset, type, "requires a string asset_id");
        event.market = required_id(market, type, "requires a string market");
        event.best_bid = to_price(bid, true, type, "best_bid must be a price in [0, 1]");
        event.best_ask = to_price(ask, true, type, "best_ask must be a price in [0, 1]");
        event.spread = to_price(spread, true, type, "spread must be in [0, 1]");
        event.timestamp_ms = to_timestamp(timestamp, type);
        return event;
    }

    LastTradePrice parse_last_trade_price(std::string_view json)
    {
        constexpr const char *type = "last_trade_price";
        Scalar event_type, asset, market, price, size, side, timestamp;
        LastTradePrice event;
        bool hash = false;
        scan(json, type,
             [&](std::string_view name, Cursor &value)
             {
                 if (name == "event_type")
                     read_once(event_type, value);
                 else if (name == "asset_id")
                     read_once(asset, value);
                 else if (name == "market")
                     read_once(market, value);
                 else if (name == "price")
                     read_once(price, value);
                 else if (name == "size")
                     read_once(size, value);
                 else if (name == "side")
                     read_once(side, value);
                 else if (name == "timestamp")
                     read_once(timestamp, value);
                 else if (name == "transaction_hash")
                     read_optional_text(value, event.transaction_hash, hash, type,
                                        "transaction_hash must be a string");
                 else
                     value.skip();
             });
        expect_type(event_type, type);
        event.asset_id = required_id(asset, type, "requires a string asset_id");
        event.market = required_id(market, type, "requires a string market");
        event.price = to_price(price, false, type, "price must be in (0, 1)");
        if (size.kind == Scalar::Kind::Missing) reject(type, "requires a size");
        event.size = market_scalar::to_number(size);
        if (event.size <= 0.0) reject(type, "size must be positive");
        const auto side_text = required_text(side, type, "side must be BUY or SELL");
        if (side_text == "BUY")
            event.side = OrderSide::BUY;
        else if (side_text == "SELL")
            event.side = OrderSide::SELL;
        else
            reject(type, "side must be BUY or SELL");
        event.timestamp_ms = to_timestamp(timestamp, type);
        return event;
    }

    NewMarket parse_new_market(std::string_view json)
    {
        constexpr const char *type = "new_market";
        constexpr const char *invalid_text = "optional fields must be strings";
        constexpr const char *invalid_list = "lists must hold strings";
        Scalar event_type, id, question, market, slug, timestamp;
        NewMarket event;
        bool description = false, assets = false, outcomes = false, tags = false, condition = false,
             active = false, tokens = false, sports = false, line = false, start = false,
             tick = false, title = false;
        scan(json, type,
             [&](std::string_view name, Cursor &value)
             {
                 if (name == "event_type")
                     read_once(event_type, value);
                 else if (name == "id")
                     read_once(id, value);
                 else if (name == "question")
                     read_once(question, value);
                 else if (name == "market")
                     read_once(market, value);
                 else if (name == "slug")
                     read_once(slug, value);
                 else if (name == "timestamp")
                     read_once(timestamp, value);
                 else if (name == "description")
                     read_optional_text(value, event.description, description, type, invalid_text);
                 else if (name == "assets_ids")
                     read_text_array(value, event.asset_ids, assets, false, type, invalid_list);
                 else if (name == "outcomes")
                     read_text_array(value, event.outcomes, outcomes, false, type, invalid_list);
                 else if (name == "tags")
                     read_text_array(value, event.tags, tags, true, type, invalid_list);
                 else if (name == "clob_token_ids")
                     read_text_array(value, event.clob_token_ids, tokens, true, type, invalid_list);
                 else if (name == "event_message")
                     read_group(value, event.event, type);
                 else if (name == "condition_id")
                     read_optional_text(value, event.condition_id, condition, type, invalid_text);
                 else if (name == "sports_market_type")
                     read_optional_text(value, event.sports_market_type, sports, type,
                                        invalid_text);
                 else if (name == "line")
                     read_optional_text(value, event.line, line, type, invalid_text);
                 else if (name == "game_start_time")
                     read_optional_text(value, event.game_start_time, start, type, invalid_text);
                 else if (name == "order_price_min_tick_size")
                     read_optional_text(value, event.order_price_min_tick_size, tick, type,
                                        invalid_text);
                 else if (name == "group_item_title")
                     read_optional_text(value, event.group_item_title, title, type, invalid_text);
                 else if (name == "active")
                 {
                     if (active) reject(type, "repeats a field");
                     active = true;
                     const char next = value.peek();
                     if (next != 't' && next != 'f' && next != 'n')
                         reject(type, "active must be a boolean");
                     value.skip();
                     if (next != 'n') event.active = next == 't';
                 }
                 else
                     value.skip();
             });
        expect_type(event_type, type);
        event.id = required_id(id, type, "requires a string id");
        event.question = required_text(question, type, "requires a string question");
        event.market = required_id(market, type, "requires a string market");
        event.slug = required_text(slug, type, "requires a string slug");
        if (!assets || !outcomes) reject(type, "requires assets_ids and outcomes");
        if (event.asset_ids.empty() || event.asset_ids.size() != event.outcomes.size())
            reject(type, "requires one asset ID per outcome");
        if (std::find(event.asset_ids.begin(), event.asset_ids.end(), "") != event.asset_ids.end())
            reject(type, "asset IDs must not be empty");
        event.timestamp_ms = to_timestamp(timestamp, type);
        return event;
    }

    MarketResolved parse_market_resolved(std::string_view json)
    {
        constexpr const char *type = "market_resolved";
        constexpr const char *invalid_list = "lists must hold strings";
        Scalar event_type, id, market, winner, outcome, timestamp;
        MarketResolved event;
        bool assets = false, tags = false;
        scan(json, type,
             [&](std::string_view name, Cursor &value)
             {
                 if (name == "event_type")
                     read_once(event_type, value);
                 else if (name == "id")
                     read_once(id, value);
                 else if (name == "market")
                     read_once(market, value);
                 else if (name == "winning_asset_id")
                     read_once(winner, value);
                 else if (name == "winning_outcome")
                     read_once(outcome, value);
                 else if (name == "timestamp")
                     read_once(timestamp, value);
                 else if (name == "assets_ids")
                     read_text_array(value, event.asset_ids, assets, false, type, invalid_list);
                 else if (name == "tags")
                     read_text_array(value, event.tags, tags, true, type, invalid_list);
                 else if (name == "event_message")
                     read_group(value, event.event, type);
                 else
                     value.skip();
             });
        expect_type(event_type, type);
        event.id = required_id(id, type, "requires a string id");
        event.market = required_id(market, type, "requires a string market");
        if (!assets || event.asset_ids.empty()) reject(type, "requires assets_ids");
        event.winning_asset_id = required_id(winner, type, "requires a string winning_asset_id");
        if (std::find(event.asset_ids.begin(), event.asset_ids.end(), event.winning_asset_id) ==
            event.asset_ids.end())
            reject(type, "winning_asset_id must be one of assets_ids");
        event.winning_outcome = required_id(outcome, type, "requires a string winning_outcome");
        event.timestamp_ms = to_timestamp(timestamp, type);
        return event;
    }
} // namespace polymarket::detail

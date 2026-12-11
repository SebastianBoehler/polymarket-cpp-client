// Typed market-channel events: doc examples, a live capture, malformed
// variants, and how the frame parser locates them.

#include "market_event_parser.hpp"
#include "websocket_resilience.hpp"

#include <iostream>
#include <string>
#include <vector>

using namespace polymarket;

namespace
{
    int failures = 0;

    void check(bool value, const std::string &name)
    {
        if (!value)
        {
            ++failures;
            std::cerr << "FAIL: " << name << '\n';
        }
    }

    template <typename Parse> bool rejects(Parse parse, const std::string &json)
    {
        try
        {
            parse(json);
        }
        catch (const std::exception &)
        {
            return true;
        }
        return false;
    }

    // Examples from docs.polymarket.com/api-reference/wss/market.
    const std::string best_bid_ask_doc = R"({
  "event_type": "best_bid_ask",
  "market": "0x0005c0d312de0be897668695bae9f32b624b4a1ae8b140c49f08447fcc74f442",
  "asset_id": "85354956062430465315924116860125388538595433819574542752031640332592237464430",
  "best_bid": "0.73",
  "best_ask": "0.77",
  "spread": "0.04",
  "timestamp": "1766789469958"
})";

    const std::string last_trade_price_doc = R"({
  "event_type": "last_trade_price",
  "asset_id": "114122071509644379678018727908709560226618148003371446110114509806601493071694",
  "market": "0x6a67b9d828d53862160e470329ffea5246f338ecfffdf2cab45211ec578b0347",
  "price": "0.456",
  "size": "219.217767",
  "fee_rate_bps": "0",
  "side": "BUY",
  "timestamp": "1750428146322",
  "transaction_hash": "0xeeefffggghhh"
})";

    const std::string new_market_doc = R"({
  "event_type": "new_market",
  "id": "1031769",
  "question": "Will NVIDIA (NVDA) close above $240 end of January?",
  "market": "0x311d0c4b6671ab54af4970c06fcf58662516f5168997bdda209ec3db5aa6b0c1",
  "slug": "nvda-above-240-on-january-30-2026",
  "description": "This market will resolve to \"Yes\" if the official closing price for NVIDIA (NVDA) on the final trading day of January 2026 is higher than the listed price. Otherwise, this market will resolve to \"No\".",
  "assets_ids": [
    "76043073756653678226373981964075571318267289248134717369284518995922789326425",
    "31690934263385727664202099278545688007799199447969475608906331829650099442770"
  ],
  "outcomes": [
    "Yes",
    "No"
  ],
  "event_message": {
    "id": "125819",
    "ticker": "nvda-above-in-january-2026",
    "slug": "nvda-above-in-january-2026",
    "title": "Will NVIDIA (NVDA) close above ___ end of January?",
    "description": "This market will resolve to \"Yes\" if the official closing price for NVIDIA (NVDA) on the final trading day of January 2026 is higher than the listed price. Otherwise, this market will resolve to \"No\"."
  },
  "timestamp": "1766790415550",
  "tags": [
    "stocks"
  ],
  "condition_id": "0x311d0c4b6671ab54af4970c06fcf58662516f5168997bdda209ec3db5aa6b0c1",
  "active": true,
  "clob_token_ids": [
    "76043073756653678226373981964075571318267289248134717369284518995922789326425",
    "31690934263385727664202099278545688007799199447969475608906331829650099442770"
  ],
  "sports_market_type": "",
  "line": "",
  "game_start_time": "",
  "order_price_min_tick_size": "0.01",
  "group_item_title": "NVDA above $240"
})";

    const std::string market_resolved_doc = R"({
  "event_type": "market_resolved",
  "id": "1031769",
  "market": "0x311d0c4b6671ab54af4970c06fcf58662516f5168997bdda209ec3db5aa6b0c1",
  "assets_ids": [
    "76043073756653678226373981964075571318267289248134717369284518995922789326425",
    "31690934263385727664202099278545688007799199447969475608906331829650099442770"
  ],
  "winning_asset_id": "76043073756653678226373981964075571318267289248134717369284518995922789326425",
  "winning_outcome": "Yes",
  "timestamp": "1766790415550",
  "tags": [
    "stocks"
  ]
})";

    // Live frame shape (December 2026): event_type last, extra fee fields,
    // a non-RFC 3339 game_start_time, and an empty top-of-book side.
    const std::string new_market_live =
        R"({"id":"7746807","question":"Jack Rudoni: 2+ goals","market":"0x0171ea24ac72e4c28ae832ebb901f00135000000000000000000000000000000","slug":"epl-cov-ast-2026-12-13-goals-jack-rudoni-90077012-gte2","description":"d","assets_ids":["653582564267431476878837709005149120525249072622778609581797856195412754432","653582564267431476878837709005149120525249072622778609581797856195412754433"],"outcomes":["Yes","No"],"event_message":{"id":"1545361","ticker":"t","slug":"s","title":"Coventry City FC vs. Aston Villa FC - Player Props","description":"d"},"timestamp":"1797006746522","event_type":"new_market","tags":[],"condition_id":"0x0171ea24ac72e4c28ae832ebb901f00135000000000000000000000000000000","active":true,"clob_token_ids":["653582564267431476878837709005149120525249072622778609581797856195412754432","653582564267431476878837709005149120525249072622778609581797856195412754433"],"sports_market_type":"soccer_player_goals","line":"1.5","game_start_time":"2026-12-13 16:30:00+00","order_price_min_tick_size":"0.01","group_item_title":"Jack Rudoni: 2+ goals","taker_base_fee":"1000","fees_enabled":true,"fee_schedule":{"exponent":"1","rate":"0.05","taker_only":true,"rebate_rate":"0.15"}})";
    const std::string best_bid_ask_empty_bids =
        R"({"market":"0x01a7","asset_id":"7479","best_bid":"0","best_ask":"0.001","spread":"0.001","timestamp":"1797006764600","event_type":"best_bid_ask"})";

    std::string replace(std::string text, const std::string &from, const std::string &to)
    {
        const auto at = text.find(from);
        if (at == std::string::npos) throw std::logic_error("fixture lacks " + from);
        return text.replace(at, from.size(), to);
    }

    void doc_examples()
    {
        const auto bba = detail::parse_best_bid_ask(best_bid_ask_doc);
        check(bba.asset_id.size() == 77 && bba.market.size() == 66 && bba.best_bid == 0.73 &&
                  bba.best_ask == 0.77 && bba.spread == 0.04 &&
                  bba.timestamp_ms == 1766789469958ULL,
              "best_bid_ask doc example");
        const auto empty = detail::parse_best_bid_ask(best_bid_ask_empty_bids);
        check(empty.best_bid == 0.0 && empty.best_ask == 0.001, "best_bid_ask empty side");

        const auto trade = detail::parse_last_trade_price(last_trade_price_doc);
        check(trade.price == 0.456 && trade.size == 219.217767 && trade.side == OrderSide::BUY &&
                  trade.timestamp_ms == 1750428146322ULL &&
                  trade.transaction_hash == "0xeeefffggghhh",
              "last_trade_price doc example");
        const auto sell = detail::parse_last_trade_price(
            replace(replace(last_trade_price_doc, "\"BUY\"", "\"SELL\""),
                    R"(,
  "transaction_hash": "0xeeefffggghhh")",
                    ""));
        check(sell.side == OrderSide::SELL && sell.transaction_hash.empty(),
              "last_trade_price without transaction_hash");

        const auto created = detail::parse_new_market(new_market_doc);
        check(created.id == "1031769" && created.slug == "nvda-above-240-on-january-30-2026" &&
                  created.asset_ids.size() == 2 && created.outcomes[0] == "Yes" && created.event &&
                  created.event->ticker == "nvda-above-in-january-2026" &&
                  created.description.find("\"Yes\"") != std::string::npos &&
                  created.tags == std::vector<std::string>{"stocks"} && created.active == true &&
                  created.clob_token_ids == created.asset_ids &&
                  created.order_price_min_tick_size == "0.01" &&
                  created.group_item_title == "NVDA above $240" &&
                  created.timestamp_ms == 1766790415550ULL,
              "new_market doc example");
        const auto live = detail::parse_new_market(new_market_live);
        check(live.line == "1.5" && live.game_start_time == "2026-12-13 16:30:00+00" &&
                  live.tags.empty() && live.sports_market_type == "soccer_player_goals",
              "new_market live frame");

        const auto resolved = detail::parse_market_resolved(market_resolved_doc);
        check(resolved.winning_outcome == "Yes" &&
                  resolved.winning_asset_id == resolved.asset_ids[0] && !resolved.event &&
                  resolved.tags.size() == 1 && resolved.timestamp_ms == 1766790415550ULL,
              "market_resolved doc example");
    }

    void malformed_events()
    {
        const auto bba = [](const std::string &json) { detail::parse_best_bid_ask(json); };
        for (
            const auto &[from, to] : std::vector<std::pair<std::string, std::string>>{
                {R"("best_bid": "0.73")", R"("best_bid": "1.5")"},
                {R"("best_bid": "0.73")", R"("best_bid": "-0.1")"},
                {R"("best_bid": "0.73")", R"("best_bid": "abc")"},
                {R"("best_bid": "0.73")", R"("best_bid": true)"},
                {R"("best_ask": "0.77",)", ""},
                {R"("spread": "0.04")", R"("spread": "NaN")"},
                {R"("timestamp": "1766789469958")", R"("timestamp": "-1")"},
                {R"("timestamp": "1766789469958")", R"("timestamp": "17.5")"},
                {R"("asset_id": "85354956062430465315924116860125388538595433819574542752031640332592237464430")",
                 R"("asset_id": "")"},
                {R"("market": "0x0005)", R"("market": 5, "x": "0x0005)"},
                {R"("event_type": "best_bid_ask")", R"("event_type": "last_trade_price")"},
                {R"("best_bid": "0.73")", R"("best_bid": "0.73", "best_bid": "0.74")"},
            })
            check(rejects(bba, replace(best_bid_ask_doc, from, to)), "best_bid_ask rejects " + to);

        const auto trade = [](const std::string &json) { detail::parse_last_trade_price(json); };
        for (const auto &[from, to] : std::vector<std::pair<std::string, std::string>>{
                 {R"("price": "0.456")", R"("price": "1")"},
                 {R"("price": "0.456")", R"("price": "0")"},
                 {R"("size": "219.217767")", R"("size": "0")"},
                 {R"("size": "219.217767",)", ""},
                 {R"("side": "BUY")", R"("side": "buy")"},
                 {R"("side": "BUY",)", ""},
                 {R"("transaction_hash": "0xeeefffggghhh")", R"("transaction_hash": 7)"},
                 {R"("timestamp": "1750428146322",)", ""},
             })
            check(rejects(trade, replace(last_trade_price_doc, from, to)),
                  "last_trade_price rejects " + to);
        check(!rejects(trade, replace(last_trade_price_doc, R"("0xeeefffggghhh")", "null")),
              "last_trade_price accepts a null transaction_hash");

        const auto created = [](const std::string &json) { detail::parse_new_market(json); };
        for (const auto &[from, to] : std::vector<std::pair<std::string, std::string>>{
                 {R"("id": "1031769",)", ""},
                 {R"("question": "Will)", R"("question": null, "q": "Will)"},
                 {R"("outcomes": [
    "Yes",
    "No"
  ],)",
                  ""},
                 {R"("Yes",
    "No")",
                  R"("Yes")"},
                 {R"("Yes",)", R"(1,)"},
                 {R"("active": true)", R"("active": "true")"},
                 {R"("id": "125819")", R"("id": 125819)"},
                 {R"("line": "")", R"("line": 1.5)"},
                 {R"("tags": [)", R"("tags": "stocks", "t": [)"},
             })
            check(rejects(created, replace(new_market_doc, from, to)), "new_market rejects " + to);

        const auto resolved = [](const std::string &json) { detail::parse_market_resolved(json); };
        for (const auto &[from, to] : std::vector<std::pair<std::string, std::string>>{
                 {R"("winning_asset_id": "7604)", R"("winning_asset_id": "9604)"},
                 {R"("winning_outcome": "Yes",)", ""},
                 {R"("assets_ids": [)", R"("assets_ids": [], "a": [)"},
                 {R"("market": "0x311d)", R"("market": "", "m": "0x311d)"},
             })
            check(rejects(resolved, replace(market_resolved_doc, from, to)),
                  "market_resolved rejects " + to);
    }

    void frame_location()
    {
        std::vector<detail::MarketEventSpan> others;
        const std::string frame =
            R"([{"event_type":"best_bid_ask","asset_id":"a"},{"event_type":"book","asset_id":"a","bids":[],"asks":[]},)"
            R"({"event_type":"tick_size_change","asset_id":"a"},{"event_type":"unknown_future_type"},)"
            R"({"event_type":"new_market"},{"event_type":"last_trade_price"},{"event_type":"market_resolved"}])";
        const auto books = detail::parse_market_frame(frame, others);
        check(books.size() == 1 && others.size() == 5, "frame locates known events only");
        if (others.size() == 5)
        {
            check(others[0].kind == detail::MarketEventKind::BestBidAsk &&
                      others[0].book_events_before == 0 &&
                      others[0].json == R"({"event_type":"best_bid_ask","asset_id":"a"})",
                  "span covers the event object before the book");
            check(others[1].kind == detail::MarketEventKind::TickSizeChange &&
                      others[1].book_events_before == 1 &&
                      others[2].kind == detail::MarketEventKind::NewMarket &&
                      others[3].kind == detail::MarketEventKind::LastTradePrice &&
                      others[4].kind == detail::MarketEventKind::MarketResolved,
                  "later events keep their kind and order");
        }
        detail::parse_market_frame(best_bid_ask_doc, others);
        check(others.size() == 1 && detail::parse_best_bid_ask(others[0].json).spread == 0.04,
              "located span parses as the event");
        check(detail::parse_market_book_events(frame).size() == 1,
              "book-only parsing ignores other events");
        bool threw = false;
        try
        {
            detail::parse_market_frame(R"([{"event_type":"best_bid_ask","x":tru}])", others);
        }
        catch (const std::exception &)
        {
            threw = true;
        }
        check(threw, "frame syntax errors reject the whole frame");
    }
} // namespace

int main()
{
    doc_examples();
    malformed_events();
    frame_location();
    if (failures == 0) std::cout << "test_market_events passed\n";
    return failures == 0 ? 0 : 1;
}

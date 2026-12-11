// OrderbookManager delivery of best_bid_ask, last_trade_price, new_market and
// market_resolved through a local WebSocket server.

#include "polymarket/orderbook.hpp"
#include "websocket_resilience.hpp"
#include "websocket_test_server.hpp"

#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace polymarket;
using namespace std::chrono_literals;

namespace
{
    bool check(bool value, const std::string &name)
    {
        if (!value) std::cerr << "failed: " << name << '\n';
        return value;
    }

    template <typename Predicate>
    bool wait_until(Predicate predicate, std::chrono::milliseconds timeout = 2s)
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < deadline)
        {
            if (predicate()) return true;
            std::this_thread::sleep_for(2ms);
        }
        return predicate();
    }

    Config local_config(const websocket_test::LocalWebSocketServer &server)
    {
        Config config;
        config.clob_ws_url = server.url();
        config.ws_connect_timeout_ms = 1'000;
        config.max_book_age_ms = 60'000;
        return config;
    }

    MarketState test_market()
    {
        MarketState market;
        market.slug = "market-events";
        market.condition_id = "condition";
        market.token_yes = "yes";
        market.token_no = "no";
        market.minimum_order_size = 1.0;
        market.minimum_tick_size = "0.01";
        return market;
    }

    std::string best_bid_ask(const std::string &asset, const std::string &bid = "0.73")
    {
        return R"({"market":"condition","asset_id":")" + asset + R"(","best_bid":")" + bid +
               R"(","best_ask":"0.77","spread":"0.04","timestamp":"1766789469958","event_type":"best_bid_ask"})";
    }

    std::string last_trade(const std::string &asset, const std::string &price = "0.456")
    {
        return R"({"event_type":"last_trade_price","asset_id":")" + asset +
               R"(","market":"condition","price":")" + price +
               R"(","size":"219.217767","fee_rate_bps":"0","side":"SELL","timestamp":"1750428146322"})";
    }

    std::string book(const std::string &asset)
    {
        return R"({"event_type":"book","asset_id":")" + asset +
               R"(","bids":[{"price":"0.40","size":"10"}],"asks":[{"price":"0.60","size":"10"}]})";
    }

    const std::string new_market =
        R"({"event_type":"new_market","id":"1031769","question":"Q?","market":"0x311d","slug":"q","assets_ids":["7604","3169"],"outcomes":["Yes","No"],"event_message":{"id":"125819","ticker":"t"},"timestamp":"1766790415550","active":true})";
    const std::string market_resolved =
        R"({"event_type":"market_resolved","id":"1031769","market":"0x311d","assets_ids":["7604","3169"],"winning_asset_id":"7604","winning_outcome":"Yes","timestamp":"1766790415550","tags":["stocks"]})";

    struct Recorder
    {
        std::mutex mutex;
        std::vector<std::string> seen;

        void add(std::string entry)
        {
            std::lock_guard lock(mutex);
            seen.push_back(std::move(entry));
        }

        std::vector<std::string> snapshot()
        {
            std::lock_guard lock(mutex);
            return seen;
        }

        std::size_t size() { return snapshot().size(); }
    };

    void record_all(OrderbookManager &manager, const std::shared_ptr<Recorder> &recorder)
    {
        manager.on_orderbook_update([recorder](const std::string &asset, const Orderbook &)
                                    { recorder->add("book:" + asset); });
        manager.on_best_bid_ask(
            [recorder](const BestBidAsk &event)
            {
                const bool valid = event.best_bid == 0.73 && event.spread == 0.04 &&
                                   event.market == "condition" && event.received_ns > 0;
                recorder->add("bba:" + event.asset_id + (valid ? "" : ":bad"));
            });
        manager.on_last_trade_price(
            [recorder](const LastTradePrice &event)
            {
                const bool valid = event.side == OrderSide::SELL && event.size == 219.217767;
                recorder->add("trade:" + event.asset_id + (valid ? "" : ":bad"));
            });
        manager.on_new_market(
            [recorder](const NewMarket &event)
            { recorder->add("new:" + event.id + (event.event ? ":" + event.event->ticker : "")); });
        manager.on_market_resolved([recorder](const MarketResolved &event)
                                   { recorder->add("resolved:" + event.winning_outcome); });
    }

    bool start(OrderbookManager &manager, websocket_test::LocalWebSocketServer &server,
               bool custom_features = true)
    {
        manager.subscribe(test_market());
        return manager.connect() && server.wait_for_connections(1, 1s) &&
               server.wait_for_message_count(
                   detail::market_subscription_message({"yes", "no"}, custom_features), 1, 1s);
    }

    bool delivers_events_in_frame_order()
    {
        websocket_test::LocalWebSocketServer server;
        OrderbookManager manager(local_config(server));
        auto recorder = std::make_shared<Recorder>();
        record_all(manager, recorder);
        bool ok = start(manager, server);
        // The unsubscribed asset's top of book and trade are filtered out.
        ok =
            ok &&
            server.send_to_clients("[" + book("yes") + "," + best_bid_ask("yes") + "," +
                                   best_bid_ask("other") + "," + book("no") + "]") &&
            server.send_to_clients(last_trade("other")) &&
            server.send_to_clients(last_trade("no")) && server.send_to_clients(new_market) &&
            server.send_to_clients(market_resolved) &&
            server.send_to_clients(
                R"({"event_type":"tick_size_change","asset_id":"yes","market":"condition","old_tick_size":"0.01","new_tick_size":"0.001","timestamp":"1"})") &&
            wait_until([&] { return recorder->size() >= 6; }) &&
            wait_until([&]
                       { return manager.get_market("condition").minimum_tick_size == "0.001"; });
        std::this_thread::sleep_for(50ms);
        const std::vector<std::string> expected{"book:yes", "bba:yes",       "book:no",
                                                "trade:no", "new:1031769:t", "resolved:Yes"};
        const auto seen = recorder->snapshot();
        const auto parse_errors = manager.parse_errors();
        manager.stop();
        return check(ok && seen == expected && parse_errors == 0,
                     "events must arrive typed, filtered, and in frame order");
    }

    bool malformed_events_are_counted_not_applied()
    {
        websocket_test::LocalWebSocketServer server;
        OrderbookManager manager(local_config(server));
        auto recorder = std::make_shared<Recorder>();
        manager.on_best_bid_ask([recorder](const BestBidAsk &event)
                                { recorder->add("bba:" + event.asset_id); });
        bool ok = start(manager, server) && server.send_to_clients(best_bid_ask("yes", "1.5")) &&
                  wait_until([&] { return manager.parse_errors() == 1; });
        // Without a callback the event is not parsed, so it costs nothing.
        ok = ok && server.send_to_clients(last_trade("yes", "7")) &&
             server.send_to_clients(best_bid_ask("yes")) &&
             wait_until([&] { return recorder->size() == 1; });
        std::this_thread::sleep_for(50ms);
        // A bad event leaves the books intact: no resnapshot reconnect.
        const bool reconnected = server.wait_for_connections(2, 200ms);
        const auto parse_errors = manager.parse_errors();
        manager.stop();
        return check(ok && parse_errors == 1 && !reconnected &&
                         recorder->snapshot() == std::vector<std::string>{"bba:yes"},
                     "malformed events must be counted and dropped without a resnapshot");
    }

    struct Owner
    {
        std::unique_ptr<OrderbookManager> manager;
    };

    bool owner_reset_from_event_callback(bool from_new_market)
    {
        websocket_test::LocalWebSocketServer server;
        auto owner = std::make_shared<Owner>();
        const std::weak_ptr<Owner> weak_owner = owner;
        owner->manager = std::make_unique<OrderbookManager>(local_config(server));
        auto *manager = owner->manager.get();
        auto calls = std::make_shared<std::atomic<int>>(0);
        auto later = std::make_shared<std::atomic<int>>(0);
        const auto reset = [weak_owner, calls]
        {
            ++*calls;
            if (auto callback_owner = weak_owner.lock()) callback_owner->manager.reset();
        };
        if (from_new_market)
        {
            manager->on_new_market([reset](const NewMarket &) { reset(); });
            manager->on_market_resolved([later](const MarketResolved &) { ++*later; });
        }
        else
        {
            manager->on_best_bid_ask([reset](const BestBidAsk &) { reset(); });
            manager->on_orderbook_update([later](const std::string &, const Orderbook &)
                                         { ++*later; });
        }
        const std::string frame =
            from_new_market
                ? "[" + new_market + "," + new_market + "," + market_resolved + "]"
                : "[" + best_bid_ask("yes") + "," + best_bid_ask("no") + "," + book("yes") + "]";
        const bool ok = start(*manager, server) && server.send_to_clients(frame) &&
                        wait_until([&] { return calls->load() >= 1; });
        std::this_thread::sleep_for(100ms);
        return check(ok && calls->load() == 1 && later->load() == 0 && !owner->manager,
                     std::string("owner reset inside ") +
                         (from_new_market ? "on_new_market" : "on_best_bid_ask") +
                         " must stop delivery");
    }

    bool throwing_callback_resnapshots()
    {
        websocket_test::LocalWebSocketServer server;
        OrderbookManager manager(local_config(server));
        auto calls = std::make_shared<std::atomic<int>>(0);
        manager.on_last_trade_price(
            [calls](const LastTradePrice &)
            {
                if (++*calls == 1) throw std::runtime_error("boom");
            });
        const bool ok = start(manager, server) && server.send_to_clients(last_trade("yes")) &&
                        server.wait_for_connections(2, 2s) &&
                        wait_until([&] { return manager.is_connected(); }) &&
                        server.send_to_clients(last_trade("yes")) &&
                        wait_until([&] { return calls->load() == 2; });
        const auto parse_errors = manager.parse_errors();
        manager.stop();
        return check(ok && parse_errors == 0,
                     "a throwing event callback must trigger a resnapshot, not a parse error");
    }

    bool custom_features_can_be_disabled()
    {
        websocket_test::LocalWebSocketServer server;
        auto config = local_config(server);
        config.ws_custom_features = false;
        OrderbookManager manager(config);
        const bool ok = start(manager, server, false);
        manager.stop();
        return check(ok, "ws_custom_features=false must subscribe without custom features");
    }
} // namespace

int main()
{
    const bool passed =
        delivers_events_in_frame_order() && malformed_events_are_counted_not_applied() &&
        owner_reset_from_event_callback(false) && owner_reset_from_event_callback(true) &&
        throwing_callback_resnapshots() && custom_features_can_be_disabled();
    if (!passed) return 1;
    std::cout << "test_orderbook_market_events passed\n";
    return 0;
}

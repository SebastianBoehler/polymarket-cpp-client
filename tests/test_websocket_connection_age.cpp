// Connection lifetime: recovery from a normal server close (Polymarket closes
// CLOB WebSockets at 24 hours) and proactive max_connection_age_ms rotation.

#include "polymarket/orderbook.hpp"
#include "polymarket/websocket_client.hpp"
#include "websocket_resilience.hpp"
#include "websocket_test_server.hpp"

#include <atomic>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace
{
    using namespace std::chrono_literals;
    using websocket_test::LocalWebSocketServer;

    const std::string subscription = R"({"action":"subscribe"})";

    bool check(bool condition, const std::string &message)
    {
        if (!condition) std::cerr << "failed: " << message << '\n';
        return condition;
    }

    template <typename Predicate>
    bool wait_until(Predicate predicate, std::chrono::milliseconds timeout)
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < deadline)
        {
            if (predicate()) return true;
            std::this_thread::sleep_for(2ms);
        }
        return predicate();
    }

    polymarket::WebSocketOptions quiet_options()
    {
        polymarket::WebSocketOptions options;
        options.ping_message.clear();
        options.min_backoff_ms = 10;
        options.max_backoff_ms = 50;
        return options;
    }

    bool test_option_validation()
    {
        polymarket::WebSocketClient client;
        auto options = quiet_options();
        const bool off_by_default = options.max_connection_age_ms == 0 &&
                                    polymarket::Config{}.ws_max_connection_age_ms == 0;
        options.max_connection_age_ms = 999;
        bool rejected = false;
        try
        {
            client.configure(options);
        }
        catch (const std::invalid_argument &)
        {
            rejected = true;
        }
        options.max_connection_age_ms = 1000;
        client.configure(options);
        return check(off_by_default && rejected,
                     "max connection age is off by default and rejects ages under 1 s");
    }

    bool test_server_close_recovers(uint16_t code)
    {
        LocalWebSocketServer server;
        polymarket::WebSocketClient client;
        client.configure(quiet_options());
        client.set_url(server.url());
        std::atomic<int> gaps{0};
        client.on_stream_gap([&](uint64_t) { gaps++; });
        client.track_subscription(subscription);
        client.connect();
        bool ok =
            client.wait_until_connected(2s) && server.wait_for_message_count(subscription, 1, 2s);
        const int gaps_before = gaps.load();
        server.close_clients(code, "connection lifetime reached");
        ok = ok && server.wait_for_connections(2, 3s) &&
             server.wait_for_message_count(subscription, 2, 2s) && client.wait_until_connected(2s);
        const auto stats = client.stats();
        client.disconnect();
        return check(ok && stats.reconnects >= 1 && gaps.load() >= gaps_before + 2 &&
                         stats.connection_age_reconnects == 0,
                     "a server close with code " + std::to_string(code) +
                         " must reconnect, report a gap, and resubscribe");
    }

    bool test_age_rotation(bool inline_dispatch, bool busy)
    {
        LocalWebSocketServer server;
        polymarket::WebSocketClient client;
        auto options = quiet_options();
        options.max_connection_age_ms = 1000;
        options.inline_dispatch = inline_dispatch;
        client.configure(options);
        client.set_url(server.url());
        std::atomic<int> gaps{0};
        std::atomic<int> messages{0};
        client.on_stream_gap([&](uint64_t) { gaps++; });
        client.on_message([&](const std::string &) { messages++; });
        client.track_subscription(subscription);
        const auto started = std::chrono::steady_clock::now();
        client.connect();
        bool ok = client.wait_until_connected(2s) && server.wait_for_connections(1, 1s);
        // A busy stream keeps the dispatch thread from ever idling.
        std::atomic<bool> sending{busy};
        std::thread sender(
            [&]
            {
                while (sending.load())
                {
                    server.send_to_clients("tick");
                    std::this_thread::sleep_for(5ms);
                }
            });
        const bool early = server.wait_for_connections(2, 700ms);
        ok = ok && server.wait_for_connections(2, 3s) &&
             server.wait_for_message_count(subscription, 2, 2s) && client.wait_until_connected(2s);
        const auto rotated_after = std::chrono::steady_clock::now() - started;
        sending.store(false);
        sender.join();
        const auto stats = client.stats();
        client.disconnect();
        const std::string mode =
            std::string(inline_dispatch ? "inline" : "queued") + (busy ? " busy" : " idle");
        return check(ok && !early && rotated_after < 3s,
                     mode + " connection must rotate after max_connection_age_ms") &&
               check(stats.connection_age_reconnects >= 1 && stats.reconnects >= 1 &&
                         gaps.load() >= 2 && stats.idle_timeouts == 0 &&
                         (!busy || messages.load() > 0),
                     mode + " rotation must be counted and reported as a gap");
    }

    polymarket::MarketState market()
    {
        polymarket::MarketState value;
        value.slug = "lifetime";
        value.condition_id = "condition";
        value.token_yes = "yes";
        value.token_no = "no";
        value.minimum_tick_size = "0.01";
        return value;
    }

    std::string snapshot(int seq)
    {
        return R"({"event_type":"book","asset_id":"yes","bids":[{"price":"0.40","size":"10"}],"asks":[{"price":"0.60","size":"10"}],"epoch":"e1","seq":)" +
               std::to_string(seq) + "}";
    }

    // After the old connection ends, the manager must drop its books and
    // sequencing cursors and rebuild from the fresh snapshot.
    bool test_orderbook_recovers(bool rotate)
    {
        LocalWebSocketServer server;
        polymarket::Config config;
        config.clob_ws_url = server.url();
        config.ws_connect_timeout_ms = 1'000;
        if (rotate) config.ws_max_connection_age_ms = 1000;
        polymarket::OrderbookManager manager(config);
        manager.subscribe(market());
        const auto subscribe_message =
            polymarket::detail::market_subscription_message({"yes", "no"});
        bool ok = manager.connect() && server.wait_for_connections(1, 1s) &&
                  server.wait_for_message_count(subscribe_message, 1, 1s) &&
                  server.send_to_clients(snapshot(100)) &&
                  wait_until([&] { return manager.get_orderbook("yes").has_value(); }, 1s);
        if (!rotate) server.close_clients(1000, "connection lifetime reached");
        ok = ok && server.wait_for_connections(2, 3s) &&
             server.wait_for_message_count(subscribe_message, 2, 2s) &&
             wait_until([&] { return manager.is_connected(); }, 2s);
        const bool cleared = !manager.get_orderbook("yes").has_value();
        // A delta before the new snapshot has no book to apply to.
        ok =
            ok &&
            server.send_to_clients(
                R"({"event_type":"price_change","price_changes":[{"asset_id":"yes","price":"0.41","size":"5","side":"BUY","epoch":"e1","seq":101}]})");
        std::this_thread::sleep_for(50ms);
        const bool delta_ignored = !manager.get_orderbook("yes").has_value();
        // The new connection's snapshot restarts at a lower seq; a kept
        // cursor would discard it as stale.
        ok = ok && server.send_to_clients(snapshot(5)) &&
             wait_until([&] { return manager.get_orderbook("yes").has_value(); }, 1s);
        manager.stop();
        return check(ok && cleared && delta_ignored,
                     std::string("orderbook must resnapshot after ") +
                         (rotate ? "an age rotation" : "a server close"));
    }
} // namespace

int main()
{
    const bool passed = test_option_validation() && test_server_close_recovers(1000) &&
                        test_server_close_recovers(1001) && test_age_rotation(false, false) &&
                        test_age_rotation(false, true) && test_age_rotation(true, false) &&
                        test_age_rotation(true, true) && test_orderbook_recovers(false) &&
                        test_orderbook_recovers(true);
    if (!passed) return 1;
    std::cout << "test_websocket_connection_age passed\n";
    return 0;
}

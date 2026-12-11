#pragma once

// WebSocketOptions::inline_dispatch: callbacks run on the transport thread,
// keep frame order, and keep the queued mode's failure handling.

#include "polymarket/websocket_client.hpp"
#include "websocket_test_server.hpp"

#include <atomic>
#include <chrono>
#include <functional>
#include <stdexcept>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace websocket_test
{
    inline bool inline_wait(const std::function<bool()> &predicate)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (std::chrono::steady_clock::now() < deadline)
        {
            if (predicate()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return predicate();
    }

    inline bool run_inline_order_test()
    {
        LocalWebSocketServer server;
        polymarket::WebSocketClient client;
        polymarket::WebSocketOptions options;
        options.reconnect_enabled = false;
        options.inline_dispatch = true;
        client.configure(options);
        client.set_url(server.url());

        std::mutex mutex;
        std::vector<std::string> received;
        std::thread::id callback_thread;
        client.on_message(
            [&](const std::string &message)
            {
                std::lock_guard lock(mutex);
                callback_thread = std::this_thread::get_id();
                received.push_back(message);
            });

        constexpr int count = 200;
        bool sent = client.connect() && server.wait_for_connections(1, std::chrono::seconds(1));
        for (int index = 0; sent && index < count; ++index)
            sent = server.send_to_clients(std::to_string(index));
        const bool delivered = sent && inline_wait(
                                           [&]
                                           {
                                               std::lock_guard lock(mutex);
                                               return received.size() == count;
                                           });
        client.stop();

        std::lock_guard lock(mutex);
        bool ordered = received.size() == count;
        for (int index = 0; ordered && index < count; ++index)
            ordered = received[index] == std::to_string(index);
        if (!delivered || !ordered || callback_thread == std::this_thread::get_id())
        {
            std::cerr
                << "failed: inline dispatch must deliver frames in order on the transport thread\n";
            return false;
        }
        return true;
    }

    inline bool run_inline_callback_failure_test()
    {
        LocalWebSocketServer server;
        polymarket::WebSocketClient client;
        polymarket::WebSocketOptions options;
        options.inline_dispatch = true;
        options.min_backoff_ms = 1;
        options.max_backoff_ms = 10;
        client.configure(options);
        client.set_url(server.url());

        std::atomic<int> gaps{0};
        std::atomic<int> messages{0};
        client.on_stream_gap([&](uint64_t) { gaps++; });
        client.on_message(
            [&](const std::string &)
            {
                if (messages++ == 0) throw std::runtime_error("callback failure");
            });

        const bool sent = client.connect() &&
                          server.wait_for_connections(1, std::chrono::seconds(1)) &&
                          server.send_to_clients("first");
        // A failed callback requests a resnapshot: the client reconnects.
        const bool reconnected = sent && server.wait_for_connections(2, std::chrono::seconds(2)) &&
                                 client.wait_until_connected(std::chrono::seconds(1));
        const bool resumed = reconnected && server.send_to_clients("second") &&
                             inline_wait([&] { return messages.load() == 2; });
        client.stop();
        if (!resumed || client.stats().callback_errors != 1)
        {
            std::cerr << "failed: inline callback failure must resnapshot and resume\n";
            return false;
        }
        return true;
    }

    inline bool run_inline_dispatch_tests()
    {
        return run_inline_order_test() && run_inline_callback_failure_test();
    }
} // namespace websocket_test

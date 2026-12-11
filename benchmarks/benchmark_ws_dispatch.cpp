// Send-to-callback latency over loopback for paced market-sized frames.
// Compares the raw IXWebSocket callback (transport floor) with
// WebSocketClient in queued and inline dispatch modes.

#include "polymarket/websocket_client.hpp"
#include "../tests/websocket_test_server.hpp"

#include <ixwebsocket/IXWebSocket.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace
{
    using clock_type = std::chrono::steady_clock;

    uint64_t now_ns()
    {
        return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                         clock_type::now().time_since_epoch())
                                         .count());
    }

    struct Recorder
    {
        std::mutex mutex;
        std::vector<uint64_t> latencies;

        void record(const std::string &message)
        {
            const auto received = now_ns();
            const auto sent = std::strtoull(message.c_str() + 5, nullptr, 10);
            std::lock_guard lock(mutex);
            latencies.push_back(received - sent);
        }
    };

    std::string frame(uint64_t sent_ns)
    {
        std::string message =
            R"({"t":)" + std::to_string(sent_ns) + R"(,"event_type":"price_change","pad":")";
        message.append(400, 'x');
        return message + "\"}";
    }

    void report(const std::string &name, std::vector<uint64_t> latencies)
    {
        std::sort(latencies.begin(), latencies.end());
        const auto at = [&](double quantile)
        {
            return latencies.empty()
                       ? 0.0
                       : latencies[static_cast<std::size_t>(quantile * (latencies.size() - 1))] /
                             1000.0;
        };
        std::cout << "benchmark=ws_dispatch mode=" << name << " messages=" << latencies.size()
                  << " p50_us=" << at(0.5) << " p90_us=" << at(0.9) << " p99_us=" << at(0.99)
                  << "\n";
    }

    void drive(websocket_test::LocalWebSocketServer &server, Recorder &recorder, int messages,
               std::chrono::microseconds gap)
    {
        server.wait_for_connections(1, std::chrono::seconds(5));
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        for (int index = 0; index < messages; ++index)
        {
            server.send_to_clients(frame(now_ns()));
            std::this_thread::sleep_for(gap);
        }
        for (int wait = 0; wait < 200; ++wait)
        {
            {
                std::lock_guard lock(recorder.mutex);
                if (recorder.latencies.size() >= static_cast<std::size_t>(messages)) break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    void run_raw(int messages, std::chrono::microseconds gap)
    {
        websocket_test::LocalWebSocketServer server;
        Recorder recorder;
        ix::WebSocket socket;
        socket.setUrl(server.url());
        socket.setOnMessageCallback(
            [&](const ix::WebSocketMessagePtr &message)
            {
                if (message->type == ix::WebSocketMessageType::Message)
                    recorder.record(message->str);
            });
        socket.start();
        drive(server, recorder, messages, gap);
        socket.stop();
        report("raw_ix", recorder.latencies);
    }

    void run_client(bool inline_dispatch, int messages, std::chrono::microseconds gap)
    {
        websocket_test::LocalWebSocketServer server;
        Recorder recorder;
        {
            polymarket::WebSocketClient client;
            client.set_url(server.url());
            auto options = client.options();
            options.inline_dispatch = inline_dispatch;
            client.configure(options);
            client.on_message([&](const std::string &message) { recorder.record(message); });
            client.connect();
            drive(server, recorder, messages, gap);
            client.disconnect();
        }
        report(inline_dispatch ? "client_inline" : "client_queued", recorder.latencies);
    }
} // namespace

int main(int argc, char **argv)
{
    const int messages = argc > 1 ? std::stoi(argv[1]) : 2000;
    const std::chrono::microseconds gap(argc > 2 ? std::stoi(argv[2]) : 200);
    run_raw(messages, gap);
    run_client(false, messages, gap);
    run_client(true, messages, gap);
    return 0;
}

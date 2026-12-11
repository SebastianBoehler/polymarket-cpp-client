#pragma once

#include "polymarket/clob_types.hpp"
#include "polymarket/sdk_error.hpp"

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace polymarket::detail
{
    // State behind ClobClient's order-safety heartbeats: the rotating
    // heartbeat ID and the optional background sender.
    class OrderHeartbeats
    {
      public:
        using Send = std::function<Result<OrderHeartbeat>()>;
        using ErrorCallback = std::function<void(const SdkError &)>;

        static constexpr const char *mismatch_message = "Invalid Heartbeat ID";

        OrderHeartbeats() = default;
        ~OrderHeartbeats();
        OrderHeartbeats(const OrderHeartbeats &) = delete;
        OrderHeartbeats &operator=(const OrderHeartbeats &) = delete;

        // Held for one whole exchange: the server rotates the ID on every
        // accepted heartbeat, so sends for one API key must not overlap.
        std::mutex send_mutex;

        std::string heartbeat_id() const;
        void set_heartbeat_id(std::string heartbeat_id);

        // Sends now, then every `interval`, until stop(). Replaces a running
        // loop. Throws std::logic_error when called from the loop thread.
        void start(std::chrono::milliseconds interval, Send send, ErrorCallback on_error);
        // Joins the loop, so no callback runs after it returns. From the loop
        // thread (on_error) it only requests the stop.
        void stop();
        bool running() const;

        static bool is_id_mismatch(const SdkError &error);

      private:
        void run(std::chrono::milliseconds interval, const Send &send,
                 const ErrorCallback &on_error);
        // False once a stop was requested.
        bool wait_until(std::chrono::steady_clock::time_point deadline);
        bool stop_requested() const;
        bool on_loop_thread() const;
        void stop_and_join();

        mutable std::mutex id_mutex_;
        std::string heartbeat_id_;

        // Serializes start() and stop() from threads other than the loop.
        std::mutex control_mutex_;
        mutable std::mutex loop_mutex_;
        std::condition_variable wake_;
        std::thread thread_;
        bool stop_requested_{false};
        bool running_{false};
    };
} // namespace polymarket::detail

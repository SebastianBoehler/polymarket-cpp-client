// The message worker: dispatches queued frames and runs the timed checks
// (idle timeout and maximum connection age) for a connected client.

#include "websocket_client_state.hpp"
#include "websocket_resilience.hpp"

#include <algorithm>
#include <chrono>

namespace polymarket::detail
{
    void WebSocketClientState::start_message_worker()
    {
        if (worker_running_.load())
        {
            return;
        }
        if (message_worker_.joinable())
        {
            message_worker_.join();
            message_queue_->reset(options_.message_queue_limit);
        }

        worker_running_.store(true);
        auto self = shared_from_this();
        message_worker_ = std::thread(
            [self]
            {
                using std::chrono::milliseconds;
                const auto idle_timeout = milliseconds(self->options_.idle_timeout_ms);
                const auto max_age = milliseconds(self->options_.max_connection_age_ms);
                const uint64_t max_age_ns =
                    static_cast<uint64_t>(self->options_.max_connection_age_ms) * 1'000'000ULL;
                const bool timed = idle_timeout.count() > 0 || max_age_ns > 0;
                const auto shortest = idle_timeout.count() == 0 ? max_age
                                      : max_age_ns == 0         ? idle_timeout
                                                                : std::min(idle_timeout, max_age);
                const auto check_every =
                    std::clamp(shortest / 4, milliseconds(10), milliseconds(1000));
                while (self->worker_running_.load())
                {
                    auto message = timed ? self->message_queue_->pop_for(check_every)
                                         : self->message_queue_->pop();
                    if (message)
                    {
                        self->dispatch_message(message->payload, message->generation);
                        // A busy stream never times out the pop; the receipt
                        // time stands in for the clock.
                        if (max_age_ns > 0)
                            self->check_connection_age(max_age_ns, self->last_activity_ns_.load());
                        continue;
                    }
                    if (self->message_queue_->closed()) break;
                    if (idle_timeout.count() > 0) self->check_idle(idle_timeout);
                    if (max_age_ns > 0) self->check_connection_age(max_age_ns, now_ns());
                }
            });
    }

    void WebSocketClientState::check_idle(std::chrono::milliseconds idle_timeout)
    {
        if (state_.load() != WsState::CONNECTED) return;
        const auto last_activity = last_activity_ns_.load();
        const auto now = now_ns();
        if (now < last_activity ||
            now - last_activity <
                static_cast<uint64_t>(
                    std::chrono::duration_cast<std::chrono::nanoseconds>(idle_timeout).count()))
            return;
        last_activity_ns_.store(now_ns());
        idle_timeouts_++;
        request_resnapshot("no WebSocket frame within the idle timeout; reconnecting");
    }

    void WebSocketClientState::check_connection_age(uint64_t max_age_ns, uint64_t now)
    {
        if (state_.load() != WsState::CONNECTED) return;
        auto opened = connected_at_ns_.load();
        if (opened == 0 || now < opened || now - opened < max_age_ns) return;
        // One rotation per connection; handle_open stamps the next one.
        if (!connected_at_ns_.compare_exchange_strong(opened, 0)) return;
        connection_age_reconnects_++;
        restart_connection(ix::WebSocketCloseConstants::kNormalClosureCode,
                           "connection reached max_connection_age_ms; reconnecting");
    }
} // namespace polymarket::detail

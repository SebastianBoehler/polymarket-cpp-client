#include "order_heartbeats.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace polymarket::detail
{
    namespace
    {
        // Bounds a server-requested wait so the deadline arithmetic cannot
        // overflow; a wait this long already lets the server cancel orders.
        constexpr double max_retry_after_seconds = 3600.0;
    } // namespace

    OrderHeartbeats::~OrderHeartbeats()
    {
        stop();
    }

    std::string OrderHeartbeats::heartbeat_id() const
    {
        std::lock_guard lock(id_mutex_);
        return heartbeat_id_;
    }

    void OrderHeartbeats::set_heartbeat_id(std::string heartbeat_id)
    {
        std::lock_guard lock(id_mutex_);
        heartbeat_id_ = std::move(heartbeat_id);
    }

    bool OrderHeartbeats::is_id_mismatch(const SdkError &error)
    {
        return error.code == SdkErrorCode::ApiResponse && error.http_status == 400 &&
               error.message == mismatch_message;
    }

    void OrderHeartbeats::start(std::chrono::milliseconds interval, Send send,
                                ErrorCallback on_error)
    {
        if (on_loop_thread())
            throw std::logic_error("order heartbeats cannot be restarted from their own callback");
        std::lock_guard control(control_mutex_);
        stop_and_join();
        std::lock_guard lock(loop_mutex_);
        stop_requested_ = false;
        running_ = true;
        thread_ = std::thread([this, interval, send = std::move(send),
                               on_error = std::move(on_error)] { run(interval, send, on_error); });
    }

    void OrderHeartbeats::stop()
    {
        if (on_loop_thread())
        {
            // Joining here would deadlock; the loop exits once the callback
            // returns, and the next start(), stop() or destruction joins it.
            std::lock_guard lock(loop_mutex_);
            stop_requested_ = true;
            running_ = false;
            return;
        }
        std::lock_guard control(control_mutex_);
        stop_and_join();
    }

    bool OrderHeartbeats::running() const
    {
        std::lock_guard lock(loop_mutex_);
        return running_;
    }

    void OrderHeartbeats::stop_and_join()
    {
        std::thread finished;
        {
            std::lock_guard lock(loop_mutex_);
            stop_requested_ = true;
            running_ = false;
            finished = std::move(thread_);
        }
        wake_.notify_all();
        if (finished.joinable()) finished.join();
    }

    bool OrderHeartbeats::on_loop_thread() const
    {
        std::lock_guard lock(loop_mutex_);
        return thread_.get_id() == std::this_thread::get_id();
    }

    bool OrderHeartbeats::stop_requested() const
    {
        std::lock_guard lock(loop_mutex_);
        return stop_requested_;
    }

    bool OrderHeartbeats::wait_until(std::chrono::steady_clock::time_point deadline)
    {
        std::unique_lock lock(loop_mutex_);
        wake_.wait_until(lock, deadline, [this] { return stop_requested_; });
        return !stop_requested_;
    }

    void OrderHeartbeats::run(std::chrono::milliseconds interval, const Send &send,
                              const ErrorCallback &on_error)
    {
        using clock = std::chrono::steady_clock;
        auto next_send = clock::now();
        while (wait_until(next_send))
        {
            const auto started = clock::now();
            auto result = send();
            // A mismatch leaves the server's expected ID in place, so one
            // immediate retry restores the chain, as the official SDKs do.
            if (!result && is_id_mismatch(result.error()) && !stop_requested()) result = send();
            next_send = started + interval;
            if (result) continue;

            const auto &error = result.error();
            if (error.retry_after_seconds && *error.retry_after_seconds > 0)
            {
                const auto wait = std::chrono::duration<double>(
                    std::min(*error.retry_after_seconds, max_retry_after_seconds));
                next_send = std::max(
                    next_send, clock::now() + std::chrono::duration_cast<clock::duration>(wait));
            }
            if (!on_error || stop_requested()) continue;
            try
            {
                on_error(error);
            }
            catch (...)
            {
                // A failing callback must not end the heartbeats.
            }
        }
    }
} // namespace polymarket::detail

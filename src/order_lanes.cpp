#include "order_lanes.hpp"
#include "bounded_workers.hpp"

#include <atomic>
#include <stdexcept>

namespace polymarket::detail
{
    OrderLanes::OrderLanes(std::size_t count, const HttpClientOptions &options,
                           const std::string &base_url)
    {
        if (count == 0) throw std::invalid_argument("order lanes require at least one connection");
        clients_.reserve(count);
        idle_.reserve(count);
        for (std::size_t index = 0; index < count; ++index)
        {
            clients_.push_back(std::make_unique<HttpClient>(options));
            clients_.back()->set_base_url(base_url);
            idle_.push_back(count - 1 - index); // lane 0 is leased first
        }
    }

    OrderLanes::Lease OrderLanes::acquire()
    {
        std::unique_lock lock(mutex_);
        idle_cv_.wait(lock, [this] { return !idle_.empty(); });
        const auto index = idle_.back();
        idle_.pop_back();
        return Lease(*this, index);
    }

    void OrderLanes::release(std::size_t index)
    {
        {
            std::lock_guard lock(mutex_);
            idle_.push_back(index);
        }
        idle_cv_.notify_one();
    }

    bool OrderLanes::warm()
    {
        std::atomic<bool> warmed{true};
        run_bounded_tasks(clients_.size(), clients_.size(),
                          [this, &warmed](std::size_t task, std::size_t)
                          {
                              if (!clients_[task]->warm_connection()) warmed = false;
                          });
        return warmed;
    }
} // namespace polymarket::detail

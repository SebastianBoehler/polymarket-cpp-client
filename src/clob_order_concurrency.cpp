// Concurrent order traffic: reserved order connections, batches of
// max_orders_per_batch sent in parallel, and parallel order creation.

#include "polymarket/clob_client.hpp"
#include "bounded_workers.hpp"
#include "order_lanes.hpp"

#include <algorithm>
#include <cstring>
#include <optional>
#include <thread>

namespace polymarket
{
    namespace
    {
        // Runs tasks inline when there is nothing to overlap, avoiding
        // thread start-up on the common single-task path.
        void run_tasks(std::size_t count, std::size_t workers, const detail::BoundedTask &task)
        {
            if (count <= 1 || workers <= 1)
            {
                for (std::size_t index = 0; index < count; ++index)
                    task(index, 0);
                return;
            }
            detail::run_bounded_tasks(count, workers, task);
        }
    } // namespace

    bool ClobClient::set_order_connections(std::size_t connections)
    {
        std::shared_ptr<detail::OrderLanes> lanes;
        bool warmed = true;
        if (connections > 0)
        {
            lanes = std::make_shared<detail::OrderLanes>(connections, order_http_.options(),
                                                         environment_.clob_url);
            warmed = lanes->warm();
        }
        std::lock_guard lock(order_lanes_mutex_);
        // Requests in flight keep their lanes alive through their own reference.
        order_lanes_ = std::move(lanes);
        return warmed;
    }

    std::size_t ClobClient::order_connections() const
    {
        std::lock_guard lock(order_lanes_mutex_);
        return order_lanes_ ? order_lanes_->size() : 0;
    }

    void ClobClient::refresh_order_lanes()
    {
        std::lock_guard lock(order_lanes_mutex_);
        if (!order_lanes_) return;
        // Rebuild with the new transport options; connections open on first use.
        order_lanes_ = std::make_shared<detail::OrderLanes>(
            order_lanes_->size(), order_http_.options(), environment_.clob_url);
    }

    HttpResponse ClobClient::order_request(const char *method, const std::string &path,
                                           const std::string &body)
    {
        const bool post = std::strcmp(method, "POST") == 0;
        std::shared_ptr<detail::OrderLanes> lanes;
        {
            std::lock_guard lock(order_lanes_mutex_);
            lanes = order_lanes_;
        }
        if (!lanes)
        {
            const auto headers = get_l2_headers(method, path, body);
            return post ? order_http_.post(path, body, headers)
                        : order_http_.del(path, body, headers);
        }
        auto lease = lanes->acquire();
        // Sign after leasing so a request that waited carries a fresh timestamp.
        const auto headers = get_l2_headers(method, path, body);
        auto &client = lease.client();
        return post ? client.post(path, body, headers) : client.del(path, body, headers);
    }

    std::vector<OrderResponse> ClobClient::post_orders(const std::vector<BatchOrderEntry> &orders)
    {
        const auto batches = (orders.size() + max_orders_per_batch - 1) / max_orders_per_batch;
        if (batches <= 1) return post_order_batch(orders.data(), orders.size());

        std::vector<std::vector<OrderResponse>> batch_results(batches);
        run_tasks(batches, std::max<std::size_t>(1, order_connections()),
                  [&](std::size_t batch, std::size_t)
                  {
                      const auto first = batch * max_orders_per_batch;
                      batch_results[batch] =
                          post_order_batch(orders.data() + first,
                                           std::min(max_orders_per_batch, orders.size() - first));
                  });

        std::vector<OrderResponse> results;
        results.reserve(orders.size());
        for (auto &batch : batch_results)
            std::move(batch.begin(), batch.end(), std::back_inserter(results));
        return results;
    }

    std::vector<Result<SignedOrder>>
    ClobClient::create_orders(const std::vector<CreateOrderParams> &params, std::size_t workers)
    {
        if (workers == 0) workers = std::max(1U, std::thread::hardware_concurrency());
        std::vector<std::optional<Result<SignedOrder>>> slots(params.size());
        // create_order_result reports every failure as a Result, so tasks do not throw.
        run_tasks(params.size(), workers, [&](std::size_t index, std::size_t)
                  { slots[index].emplace(create_order_result(params[index])); });

        std::vector<Result<SignedOrder>> results;
        results.reserve(params.size());
        for (auto &slot : slots)
            results.push_back(std::move(*slot));
        return results;
    }
} // namespace polymarket

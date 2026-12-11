#pragma once

#include "polymarket/http_client.hpp"

#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace polymarket::detail
{
    // A fixed set of keep-alive connections reserved for order traffic, so
    // concurrent submissions do not queue behind one libcurl handle. Each
    // request leases one idle connection and returns it when done.
    class OrderLanes
    {
      public:
        OrderLanes(std::size_t count, const HttpClientOptions &options,
                   const std::string &base_url);

        class Lease
        {
          public:
            Lease(OrderLanes &lanes, std::size_t index) : lanes_(lanes), index_(index) {}
            ~Lease() { lanes_.release(index_); }
            Lease(const Lease &) = delete;
            Lease &operator=(const Lease &) = delete;

            HttpClient &client() { return *lanes_.clients_[index_]; }

          private:
            OrderLanes &lanes_;
            std::size_t index_;
        };

        // Blocks until a connection is idle.
        Lease acquire();
        std::size_t size() const { return clients_.size(); }
        // Opens every connection (TCP and TLS) in parallel; returns false if any failed.
        bool warm();

      private:
        void release(std::size_t index);

        std::vector<std::unique_ptr<HttpClient>> clients_;
        std::mutex mutex_;
        std::condition_variable idle_cv_;
        std::vector<std::size_t> idle_;
    };
} // namespace polymarket::detail

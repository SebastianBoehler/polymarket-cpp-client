// Order connections, concurrent /orders batches, and parallel order creation.

#include "polymarket/clob_client.hpp"

#include <nlohmann/json.hpp>

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace polymarket;

namespace
{
    int failures = 0;

    void check(bool value, const std::string &name)
    {
        if (!value)
        {
            ++failures;
            std::cerr << "FAIL: " << name << '\n';
        }
    }

    // Keep-alive HTTP server with one thread per connection. Batch requests
    // are answered with each order's salt as its orderID, so the client's
    // response mapping is visible.
    class ConcurrentServer
    {
      public:
        explicit ConcurrentServer(int delay_ms) : delay_ms_(delay_ms)
        {
            fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
            int enable = 1;
            ::setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable));
            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if (::bind(fd_, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0 ||
                ::listen(fd_, 32) != 0)
                throw std::runtime_error("listen failed");
            socklen_t length = sizeof(address);
            ::getsockname(fd_, reinterpret_cast<sockaddr *>(&address), &length);
            port_ = ntohs(address.sin_port);
            acceptor_ = std::thread([this] { accept_loop(); });
        }

        ~ConcurrentServer()
        {
            running_ = false;
            ::shutdown(fd_, SHUT_RDWR);
            ::close(fd_);
            acceptor_.join();
            std::lock_guard lock(mutex_);
            for (const int client : clients_)
                ::shutdown(client, SHUT_RDWR);
            for (auto &thread : threads_)
                thread.join();
        }

        std::string url() const { return "http://127.0.0.1:" + std::to_string(port_); }
        int max_in_flight() const { return max_in_flight_; }
        std::vector<std::size_t> batch_sizes() const
        {
            std::lock_guard lock(mutex_);
            return batch_sizes_;
        }
        bool authenticated() const { return authenticated_; }

      private:
        void accept_loop()
        {
            while (running_)
            {
                const int client = ::accept(fd_, nullptr, nullptr);
                if (client < 0) continue;
                std::lock_guard lock(mutex_);
                clients_.push_back(client);
                threads_.emplace_back([this, client] { serve(client); });
            }
        }

        void serve(int client)
        {
            std::string buffer;
            char chunk[8192];
            while (true)
            {
                const auto header_end = buffer.find("\r\n\r\n");
                if (header_end == std::string::npos)
                {
                    const auto bytes = ::read(client, chunk, sizeof(chunk));
                    if (bytes <= 0) break;
                    buffer.append(chunk, static_cast<std::size_t>(bytes));
                    continue;
                }
                std::size_t body_size = 0;
                const auto length = buffer.find("Content-Length: ");
                if (length != std::string::npos && length < header_end)
                    body_size = std::stoul(buffer.substr(length + 16));
                while (buffer.size() < header_end + 4 + body_size)
                {
                    const auto bytes = ::read(client, chunk, sizeof(chunk));
                    if (bytes <= 0) return finish(client);
                    buffer.append(chunk, static_cast<std::size_t>(bytes));
                }
                const auto head = buffer.substr(0, header_end);
                const auto body = buffer.substr(header_end + 4, body_size);
                buffer.erase(0, header_end + 4 + body_size);
                respond(client, head, body);
            }
            finish(client);
        }

        void respond(int client, const std::string &head, const std::string &body)
        {
            std::string reply = "{}";
            if (head.rfind("GET /tick-size", 0) == 0) reply = R"({"minimum_tick_size":"0.01"})";
            if (head.rfind("POST /orders ", 0) == 0)
            {
                const int now = ++in_flight_;
                int seen = max_in_flight_;
                while (now > seen && !max_in_flight_.compare_exchange_weak(seen, now))
                {
                }
                if (head.find("POLY_SIGNATURE") == std::string::npos &&
                    head.find("poly_signature") == std::string::npos)
                    authenticated_ = false;
                const auto orders = nlohmann::json::parse(body);
                auto responses = nlohmann::json::array();
                for (const auto &entry : orders)
                    responses.push_back(
                        {{"success", true},
                         {"orderID", std::to_string(entry["order"]["salt"].get<long long>())},
                         {"status", "live"}});
                {
                    std::lock_guard lock(mutex_);
                    batch_sizes_.push_back(orders.size());
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms_));
                --in_flight_;
                reply = responses.dump();
            }
            const auto wire =
                "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                std::to_string(reply.size()) + "\r\nConnection: keep-alive\r\n\r\n" + reply;
            (void)::write(client, wire.data(), wire.size());
        }

        void finish(int client) { ::close(client); }

        int delay_ms_;
        int fd_{-1};
        int port_{0};
        std::atomic<bool> running_{true};
        std::atomic<int> in_flight_{0};
        std::atomic<int> max_in_flight_{0};
        std::atomic<bool> authenticated_{true};
        std::thread acceptor_;
        mutable std::mutex mutex_;
        std::vector<int> clients_;
        std::vector<std::thread> threads_;
        std::vector<std::size_t> batch_sizes_;
    };

    constexpr const char *test_private_key =
        "0x0000000000000000000000000000000000000000000000000000000000000001";
    const std::string test_token =
        "53135072462907880191400140706440867753044989936304433583131786753949599718775";

    std::vector<BatchOrderEntry> sample_orders(std::size_t count)
    {
        std::vector<BatchOrderEntry> orders;
        orders.reserve(count);
        for (std::size_t index = 0; index < count; ++index)
        {
            SignedOrder order;
            order.salt = std::to_string(1000 + index);
            orders.emplace_back(std::move(order), OrderType::GTC);
        }
        return orders;
    }

    bool responses_follow_input(const std::vector<OrderResponse> &responses, std::size_t count)
    {
        if (responses.size() != count) return false;
        for (std::size_t index = 0; index < count; ++index)
        {
            if (!responses[index].success ||
                responses[index].order_id != std::to_string(1000 + index))
                return false;
        }
        return true;
    }
} // namespace

int main()
{
    const ApiCredentials credentials{"test-key", "c2VjcmV0", "test-pass"};
    {
        ConcurrentServer server(0);
        ClobClient client(server.url(), 137, test_private_key, credentials);
        const auto responses = client.post_orders(sample_orders(40));
        check(responses_follow_input(responses, 40),
              "batches keep input order without order connections");
        auto sizes = server.batch_sizes();
        check(sizes == std::vector<std::size_t>({15, 15, 10}),
              "orders are split into batches of 15");
        check(server.max_in_flight() == 1, "the shared connection sends one batch at a time");
        check(client.post_orders({}).empty(), "no orders, no request");
        check(server.authenticated(), "batch requests carry L2 headers");
    }
    {
        ConcurrentServer server(150);
        ClobClient client(server.url(), 137, test_private_key, credentials);
        check(client.set_order_connections(3), "order connections open");
        check(client.order_connections() == 3, "order connection count");
        const auto responses = client.post_orders(sample_orders(45));
        check(responses_follow_input(responses, 45), "concurrent batches keep input order");
        check(server.max_in_flight() >= 2, "order connections send batches concurrently");

        // Independent callers no longer queue behind one connection either.
        std::vector<std::thread> callers;
        std::atomic<int> accepted{0};
        callers.reserve(3);
        for (int caller = 0; caller < 3; ++caller)
            callers.emplace_back(
                [&]
                {
                    if (responses_follow_input(client.post_orders(sample_orders(2)), 2)) accepted++;
                });
        for (auto &caller : callers)
            caller.join();
        check(accepted == 3, "concurrent callers all succeed");

        client.set_timeout_ms(4000); // rebuilds the order connections
        check(client.order_connections() == 3, "transport changes keep the order connection count");
        check(responses_follow_input(client.post_orders(sample_orders(16)), 16),
              "rebuilt connections work");
        check(client.set_order_connections(0) && client.order_connections() == 0,
              "order connections can be released");
    }
    {
        ConcurrentServer server(0);
        ClobClient client(server.url(), 137, test_private_key, credentials);
        std::vector<CreateOrderParams> params(24);
        for (std::size_t index = 0; index < params.size(); ++index)
        {
            params[index].token_id = test_token;
            params[index].price = 0.01 * static_cast<double>(1 + index);
            params[index].size = 10.0 + static_cast<double>(index);
            params[index].tick_size = "0.01";
            params[index].neg_risk = false;
        }
        const auto created = client.create_orders(params, 4);
        bool all_match = created.size() == params.size();
        for (std::size_t index = 0; all_match && index < params.size(); ++index)
        {
            const auto sequential = client.create_order(params[index]);
            all_match = created[index] &&
                        created[index].value().maker_amount == sequential.maker_amount &&
                        created[index].value().taker_amount == sequential.taker_amount &&
                        !created[index].value().signature.empty();
        }
        check(all_match, "parallel creation matches sequential creation in input order");
        params[3].price = -1.0;
        const auto with_failure = client.create_orders(params, 4);
        check(!with_failure[3] && with_failure[2] && with_failure[4],
              "one invalid order fails alone");
    }
    return failures == 0 ? 0 : 1;
}

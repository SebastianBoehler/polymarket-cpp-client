// Client-side cost of submitting one order over a warm loopback connection:
// sign, serialize, L2-authenticate, POST through libcurl, and parse the
// response. A raw HttpClient POST of the same body is the transport floor.

#include "polymarket/clob_client.hpp"
#include "polymarket/http_client.hpp"
#include "polymarket/order_signer.hpp"

#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <iostream>
#include <netinet/in.h>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

using namespace polymarket;

namespace
{
    constexpr const char *bench_private_key =
        "0x0000000000000000000000000000000000000000000000000000000000000001";
    constexpr const char *bench_exchange = "0xE111180000d2663C0091e4f400237545B87B996B";

    // Minimal keep-alive HTTP/1.1 server answering every request with a
    // successful order response.
    class OrderFixture
    {
      public:
        OrderFixture()
        {
            server_ = ::socket(AF_INET, SOCK_STREAM, 0);
            int enable = 1;
            ::setsockopt(server_, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable));
            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if (::bind(server_, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0 ||
                ::listen(server_, 16) != 0)
                throw std::runtime_error("fixture listen failed");
            socklen_t length = sizeof(address);
            ::getsockname(server_, reinterpret_cast<sockaddr *>(&address), &length);
            port_ = ntohs(address.sin_port);
            thread_ = std::thread([this] { serve(); });
        }

        ~OrderFixture()
        {
            running_ = false;
            ::shutdown(server_, SHUT_RDWR);
            ::close(server_);
            thread_.join();
        }

        std::string url() const { return "http://127.0.0.1:" + std::to_string(port_); }

      private:
        void serve()
        {
            while (running_)
            {
                const int client = ::accept(server_, nullptr, nullptr);
                if (client < 0) continue;
                std::string buffer;
                char chunk[4096];
                while (running_)
                {
                    const auto header_end = buffer.find("\r\n\r\n");
                    if (header_end != std::string::npos)
                    {
                        std::size_t body_size = 0;
                        const auto length = buffer.find("Content-Length: ");
                        if (length != std::string::npos && length < header_end)
                            body_size = std::stoul(buffer.substr(length + 16));
                        if (buffer.size() >= header_end + 4 + body_size)
                        {
                            buffer.erase(0, header_end + 4 + body_size);
                            static const std::string body =
                                R"({"success":true,"errorMsg":"","orderID":"0xabc","status":"live","takingAmount":"","makingAmount":""})";
                            const std::string response = "HTTP/1.1 200 OK\r\nContent-Type: "
                                                         "application/json\r\nContent-Length: " +
                                                         std::to_string(body.size()) +
                                                         "\r\nConnection: keep-alive\r\n\r\n" +
                                                         body;
                            (void)::write(client, response.data(), response.size());
                            continue;
                        }
                    }
                    const auto bytes = ::read(client, chunk, sizeof(chunk));
                    if (bytes <= 0) break;
                    buffer.append(chunk, static_cast<std::size_t>(bytes));
                }
                ::close(client);
            }
        }

        int server_{-1};
        int port_{0};
        std::atomic<bool> running_{true};
        std::thread thread_;
    };

    OrderData sample_order(const std::string &maker)
    {
        OrderData order;
        order.maker = maker;
        order.signer = maker;
        order.token_id =
            "83782113303236477866335970881283179052006378592241188539196785830237452024272";
        order.maker_amount = "1000000";
        order.taker_amount = "2000000";
        order.side = OrderSide::BUY;
        order.signature_type = SignatureType::EOA;
        return order;
    }

    template <typename Step> void run(const char *name, int iterations, Step step)
    {
        for (int warmup = 0; warmup < 100; ++warmup)
            step();
        const auto start = std::chrono::steady_clock::now();
        for (int index = 0; index < iterations; ++index)
            step();
        const auto elapsed = std::chrono::steady_clock::now() - start;
        std::cout << "benchmark=order_submit step=" << name << " iterations=" << iterations
                  << " avg_us="
                  << std::chrono::duration<double, std::micro>(elapsed).count() / iterations
                  << "\n";
    }
} // namespace

int main(int argc, char **argv)
{
    const int iterations = argc > 1 ? std::stoi(argv[1]) : 2000;
    OrderFixture fixture;
    ApiCredentials credentials{"00000000-0000-0000-0000-000000000000",
                               "c2VjcmV0c2VjcmV0c2VjcmV0c2VjcmV0c2VjcmV0c2U=", "passphrase"};
    ClobClient client(fixture.url(), 137, bench_private_key, credentials);
    OrderSigner signer(bench_private_key, 137);
    const auto order = sample_order(signer.address());
    const auto signed_order = signer.sign_order(order, bench_exchange);

    {
        // The fixture serves one connection at a time; this one closes first.
        HttpClient raw;
        raw.set_base_url(fixture.url());
        const std::string body(560, 'x');
        run("raw_http_post", iterations, [&] { (void)raw.post("/order", body); });
    }
    run("post_order", iterations,
        [&]
        {
            if (!client.post_order(signed_order, OrderType::GTC).success)
                throw std::runtime_error("order rejected");
        });
    run("sign_and_post", iterations,
        [&] { (void)client.post_order(signer.sign_order(order, bench_exchange), OrderType::GTC); });
    return 0;
}

#include "order_execution.hpp"
#include "polymarket/order_signer.hpp"
#include <chrono>
#include <iostream>
using namespace polymarket;

namespace
{
    SignedOrder sample_order()
    {
        SignedOrder order;
        order.salt = "123456789";
        order.maker = "0x1111111111111111111111111111111111111111";
        order.signer = order.maker;
        order.taker = "0x0000000000000000000000000000000000000000";
        order.token_id = "1234567890";
        order.maker_amount = "1000000";
        order.taker_amount = "2000000";
        order.expiration = "0";
        order.side = 0;
        order.signature_type = 0;
        order.timestamp = "1713398400000";
        order.metadata = "0x0000000000000000000000000000000000000000000000000000000000000000";
        order.builder = order.metadata;
        order.signature = "0xabc";
        return order;
    }

    template <typename Serialize>
    void run(const char *name, const SignedOrder &order, int iterations, Serialize serialize)
    {
        const auto start = std::chrono::steady_clock::now();
        std::size_t bytes = 0;
        for (int i = 0; i < iterations; ++i)
            bytes += serialize(order).size();
        const auto elapsed = std::chrono::steady_clock::now() - start;
        const auto elapsed_ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
        std::cout << "benchmark=order_payload mode=" << name << " iterations=" << iterations
                  << " avg_ns=" << static_cast<double>(elapsed_ns) / iterations
                  << " bytes=" << bytes << "\n";
    }
}

int main(int argc, char **argv)
{
    const int iterations = argc > 1 ? std::stoi(argv[1]) : 100000;
    const auto order = sample_order();
    // The JSON DOM path is kept for tests; POST /order uses the direct writer.
    run("json_dom", order, iterations, [](const SignedOrder &value)
        { return polymarket::detail::order_payload_json(value, "owner-key", "GTC").dump(); });
    run("direct", order, iterations, [](const SignedOrder &value)
        { return polymarket::detail::order_payload_body(value, "owner-key", "GTC"); });
    return 0;
}

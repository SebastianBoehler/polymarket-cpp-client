// GET /data/orders filters: from Dec 14, 2026 the CLOB rejects asset_id
// without market, so the client must refuse that filter before sending.

#include "../src/clob_client_test_fixture.hpp"

#include <stdexcept>
#include <string>

namespace clob_test
{
    namespace
    {
        constexpr const char *empty_page = R"({"next_cursor":"LTE=","data":[]})";

        bool test_asset_filter_sends_market_and_asset()
        {
            LocalServer server;
            auto client = authenticated_client(server.url());
            server.enqueue(empty_page);
            const auto orders = client.get_open_orders_result(OpenOrderFilter{"0xcond+/", "123"});
            const auto requests = server.requests();
            return check(orders.ok() && orders.value().empty(),
                         "a market and asset filter must load") &&
                   check(requests.size() == 1 && requests[0].target ==
                                                     "/data/orders?market=0xcond%2B%2F"
                                                     "&asset_id=123&next_cursor=MA%3D%3D",
                         "the filter must send market and asset_id") &&
                   check(requests[0].headers.at("poly_signature") ==
                             expected_signature(requests[0], "/data/orders"),
                         "filtered reads must sign the endpoint path");
        }

        bool test_asset_without_market_fails_before_request()
        {
            LocalServer server;
            auto client = authenticated_client(server.url());
            const OpenOrderFilter asset_only{"", "123"};
            const auto result = client.get_open_orders_result(asset_only);
            auto pager = client.open_orders_pager(asset_only, "C2");
            const auto page = pager.next_page();
            bool threw = false;
            try
            {
                (void)client.get_open_orders(asset_only);
            }
            catch (const std::invalid_argument &)
            {
                threw = true;
            }
            return check(!result.ok() && result.error().code == SdkErrorCode::InvalidArgument &&
                             result.error().endpoint == "/data/orders",
                         "asset_id without market must fail with InvalidArgument") &&
                   check(!page.ok() && page.error().code == SdkErrorCode::InvalidArgument,
                         "the pager must fail its first page") &&
                   check(threw, "the vector overload must throw std::invalid_argument") &&
                   check(server.requests().empty(), "an invalid filter must not send a request");
        }

        bool test_market_only_and_unfiltered_reads_keep_their_query()
        {
            LocalServer server;
            auto client = authenticated_client(server.url());
            server.enqueue(empty_page);
            server.enqueue(empty_page);
            server.enqueue(empty_page);
            (void)client.get_open_orders_result(OpenOrderFilter{"cond", ""});
            (void)client.get_open_orders_result(OpenOrderFilter{});
            (void)client.get_open_orders_result("cond");
            const auto requests = server.requests();
            return check(requests.size() == 3 &&
                             requests[0].target ==
                                 "/data/orders?market=cond&next_cursor=MA%3D%3D" &&
                             requests[1].target == "/data/orders?next_cursor=MA%3D%3D" &&
                             requests[2].target == requests[0].target,
                         "market-only and unfiltered reads must not send asset_id");
        }
    } // namespace
} // namespace clob_test

int main()
{
    using namespace clob_test;
    const bool passed = test_asset_filter_sends_market_and_asset() &&
                        test_asset_without_market_fails_before_request() &&
                        test_market_only_and_unfiltered_reads_keep_their_query();
    if (!passed) return 1;
    std::cout << "test_clob_open_order_filter passed\n";
    return 0;
}

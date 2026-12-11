#include "../src/clob_client_test_fixture.hpp"
#include "gamma_catalog_fixtures.hpp"
#include "gamma_parsing.hpp"
#include "polymarket/gamma_client.hpp"

#include <functional>
#include <string>
#include <vector>

namespace clob_test
{
    namespace
    {
        namespace fixtures = gamma_catalog_fixtures;

        Environment local_environment(const std::string &url)
        {
            auto environment = Environment::production();
            environment.gamma_url = url;
            return environment;
        }

        bool rejected(const std::function<void()> &parse)
        {
            try
            {
                parse();
            }
            catch (const std::exception &)
            {
                return true;
            }
            return false;
        }

        bool item_rejected(const std::string &key, const nlohmann::json &value)
        {
            auto items = nlohmann::json::parse(fixtures::gamma_market_clarifications);
            items[0][key] = value;
            return rejected([&] { (void)detail::parse_gamma_market_clarifications(items.dump()); });
        }

        bool test_recorded_clarifications()
        {
            const auto clarifications =
                detail::parse_gamma_market_clarifications(fixtures::gamma_market_clarifications);
            if (!check(clarifications.size() == 2, "recorded clarifications must parse"))
                return false;
            const auto &first = clarifications[0];
            const auto &second = clarifications[1];
            return check(first.id == "25503" && first.market_id == "1279608" &&
                             first.event_id == "190688" &&
                             first.question_id.starts_with("0xb89c209a") &&
                             first.content.starts_with("This market's rules have been updated") &&
                             first.content.find('\n') != std::string::npos &&
                             first.state == "success" && first.clear_book == true &&
                             first.notify_discord == false && first.show_in_frontend == true &&
                             first.adapter_address ==
                                 "0x2F5e3684cb1F318ec51b00Edba38d79Ac2c0aA9d" &&
                             first.neg_risk_request_id.starts_with("0x7d431f18") &&
                             first.tx_hash.starts_with("0xc1452325") &&
                             first.created_at == "2026-09-25T21:20:24.99825Z" &&
                             first.queued_at == "2026-09-25T21:21:05.816423Z" &&
                             first.scheduled_for == "2026-09-25T21:20:00Z" &&
                             first.tx_timestamp == "2026-09-25T21:22:14.165217Z",
                         "a recorded clarification must keep its fields and numeric ids as text") &&
                   check(second.id == "18002" && second.neg_risk_request_id.empty() &&
                             second.raw.contains("txTimestamp"),
                         "a clarification without a neg-risk request must leave it empty");
        }

        bool test_clarification_variants()
        {
            const auto sparse = detail::parse_gamma_market_clarifications(
                R"([{"id":7,"marketId":null,"state":null,"clearBook":null}])");
            return check(sparse.size() == 1 && sparse[0].id == "7" && sparse[0].market_id.empty() &&
                             sparse[0].state.empty() && !sparse[0].clear_book,
                         "null clarification fields must read as unset") &&
                   check(
                       item_rejected("state", "posted") && item_rejected("id", nullptr) &&
                           item_rejected("clearBook", "true") && item_rejected("txHash", "abc") &&
                           item_rejected("marketId", 1.5) &&
                           rejected(
                               []
                               { (void)detail::parse_gamma_market_clarifications(R"({"id":1})"); }),
                       "malformed clarifications must be rejected");
        }

        bool test_clarifications_pager()
        {
            LocalServer server;
            GammaClient client(local_environment(server.url()));
            server.enqueue(fixtures::gamma_market_clarifications);
            server.enqueue("[]");
            server.enqueue("[]");
            GammaMarketClarificationFilter filter;
            filter.market_ids = {"1279608", "3421269"};
            filter.question_ids = {"0xb89c"};
            filter.tx_hash = "0xc145";
            filter.order = "id";
            filter.ascending = false;
            auto items = client.market_clarifications_pager(filter, 2).collect();
            GammaMarketClarificationFilter by_event;
            by_event.event_ids = {"190688"};
            auto events = client.market_clarifications_pager(by_event).next_page();
            auto too_large = client.market_clarifications_pager({}, 101).next_page();
            const auto requests = server.requests();
            return check(items.ok() && items.value().size() == 2 && events.ok(),
                         "the clarifications pager must stop on a short page") &&
                   check(requests.size() == 3 &&
                             requests[0].target ==
                                 "/market-clarifications?ascending=false&market_id=1279608"
                                 "&market_id=3421269&order=id&question_id=0xb89c&tx_hash=0xc145"
                                 "&limit=2&offset=0" &&
                             requests[1].target.ends_with("&limit=2&offset=2") &&
                             requests[2].target ==
                                 "/market-clarifications?event_id=190688&limit=20&offset=0",
                         "the clarifications pager must repeat list filters and page by offset") &&
                   check(!too_large.ok() && too_large.error().code == SdkErrorCode::InvalidArgument,
                         "a page above Gamma's cap of 100 must fail before any request");
        }
    } // namespace
} // namespace clob_test

int main()
{
    using namespace clob_test;
    const bool passed = test_recorded_clarifications() && test_clarification_variants() &&
                        test_clarifications_pager();
    if (!passed) return 1;
    std::cout << "test_gamma_clarifications passed\n";
    return 0;
}

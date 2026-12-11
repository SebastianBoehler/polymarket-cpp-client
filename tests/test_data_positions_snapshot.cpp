#include "../src/clob_client_test_fixture.hpp"
#include "data_parsing.hpp"
#include "data_query.hpp"
#include "data_snapshot_fixtures.hpp"
#include "polymarket/data_client.hpp"

#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace clob_test
{
    namespace
    {
        const std::string user = "0x2222222222222222222222222222222222222222";
        constexpr std::int64_t day_seconds = 86400;
        constexpr std::int64_t december_10 = 1796860800; // 2026-12-10T00:00:00Z

        Environment local_environment(const std::string &url)
        {
            auto environment = Environment::production();
            environment.data_url = url;
            return environment;
        }

        bool near(double value, double expected)
        {
            return std::abs(value - expected) < 1e-9 * std::max(1.0, std::abs(expected));
        }

        bool rejected(const std::function<void()> &call)
        {
            try
            {
                call();
            }
            catch (const std::exception &)
            {
                return true;
            }
            return false;
        }

        nlohmann::json recorded_row()
        {
            return nlohmann::json::parse(data_fixtures::data_snapshot_last_page).at("data").at(0);
        }

        bool row_rejected(const std::string &key, const nlohmann::json &value)
        {
            auto row = recorded_row();
            if (value.is_discarded())
                row.erase(key);
            else
                row[key] = value;
            return rejected([&] { (void)detail::parse_data_snapshot_position(row); });
        }

        bool test_recorded_pages()
        {
            const auto first =
                detail::parse_data_positions_snapshot_page(data_fixtures::data_snapshot_first_page);
            const auto last =
                detail::parse_data_positions_snapshot_page(data_fixtures::data_snapshot_last_page);
            if (!check(first.items.size() == 1 && !first.next_cursor.empty() &&
                           last.items.size() == 1 && last.next_cursor.empty(),
                       "a snapshot page must be one item with the server cursor"))
                return false;
            const auto &page = first.items.front();
            const auto &summary = page.summary;
            const auto &settled = page.positions.at(0);
            const auto &tail = last.items.front();
            const auto &mark = tail.positions.at(0);
            const auto &v2 = tail.positions.at(1);
            return check(summary && summary->date == "2026-12-10" &&
                             summary->cut == december_10 + day_seconds &&
                             summary->closed_block == 98827793 && summary->position_count == 1611 &&
                             near(summary->cost_basis, 9951779.794945) &&
                             near(summary->value, 224340.597725) &&
                             near(summary->settlement_value, 1.53) &&
                             near(summary->mark_value, 224339.067725) &&
                             summary->basis_value == 0.0 &&
                             summary->raw.contains("value_by_source"),
                         "the first page must carry the day's totals") &&
                   check(page.positions.size() == 3 && settled.module == 0 &&
                             settled.condition_id.starts_with("0x2728a24c") &&
                             settled.asset_id.starts_with("31443993") &&
                             settled.title == "Spread: England (-1.5)" &&
                             settled.event_slug == "unl-eng-hrv-2026-11-12-more-markets" &&
                             settled.outcome == "England" && near(settled.size, 20523.838343) &&
                             near(settled.avg_price, 0.557117) &&
                             near(settled.cost_basis, 11434.179246) && settled.price == 0.0 &&
                             settled.price_source == "settlement" && settled.value == 0.0,
                         "recorded settled positions must parse") &&
                   check(!tail.summary && tail.positions.size() == 2,
                         "a later page must have no summary") &&
                   check(mark.price_source == "mark" && near(mark.price, 0.405) &&
                             near(mark.value, 4.05) && mark.raw.contains("asset"),
                         "a marked position must parse") &&
                   check(v2.module == 1 && v2.condition_id.ends_with("000000"),
                         "a Protocol V2 position must keep its structural condition ID");
        }

        bool test_snapshot_variants()
        {
            auto combo = recorded_row();
            combo["module"] = 3;
            combo["title"] = nullptr;
            combo["slug"] = nullptr;
            combo["event_slug"] = nullptr;
            combo["condition_id"] = nullptr;
            combo["price_source"] = "basis";
            const auto position = detail::parse_data_snapshot_position(combo);
            auto summary = nlohmann::json::parse(data_fixtures::data_snapshot_first_page);
            summary["summary"]["value_by_source"].erase("basis");
            auto null_summary = nlohmann::json::parse(data_fixtures::data_snapshot_last_page);
            null_summary["summary"] = nullptr;
            const auto without =
                detail::parse_data_positions_snapshot_page(null_summary.dump()).items.front();
            return check(position.module == 3 && position.title.empty() && position.slug.empty() &&
                             position.condition_id.empty() && position.price_source == "basis",
                         "a combo row must leave its market text empty") &&
                   check(!without.summary, "a null summary must read as no summary") &&
                   check(row_rejected("price_source", "close") &&
                             row_rejected("price_source", nlohmann::json::value_t::discarded) &&
                             row_rejected("size", nullptr) && row_rejected("module", 1.5) &&
                             row_rejected("module", -1) && row_rejected("asset", 5) &&
                             row_rejected("value", "x"),
                         "malformed snapshot rows must be rejected") &&
                   check(rejected(
                             [&]
                             { (void)detail::parse_data_positions_snapshot_page(summary.dump()); }),
                         "a summary missing a source total must be rejected");
        }

        bool test_query_validation()
        {
            const auto now = december_10 + 2 * day_seconds + 60; // 2026-12-12T00:01:00Z
            const auto query = [&](const std::string &date)
            { return detail::data_positions_snapshot_query(user, date, now); };
            const bool bad_dates =
                rejected([&] { (void)query("2025-12-30"); }) &&
                rejected([&] { (void)query("2026-12-12"); }) &&
                rejected([&] { (void)query("2026-02-30"); }) &&
                rejected([&] { (void)query("2026-1-10"); }) &&
                rejected([&] { (void)query("2026/12/10"); }) &&
                rejected([&] { (void)query(""); }) &&
                rejected([&]
                         { (void)detail::data_positions_snapshot_query("", "2026-12-10", now); });
            return check(query("2026-12-11") == "?user=" + user + "&date=2026-12-11" &&
                             query("2025-12-31") == "?user=" + user + "&date=2025-12-31",
                         "closed days from 2025-12-31 through yesterday must be accepted") &&
                   check(bad_dates, "open, early, malformed and impossible days must be rejected");
        }

        bool test_snapshot_pager()
        {
            LocalServer server;
            DataClient client(local_environment(server.url()));
            server.enqueue(data_fixtures::data_snapshot_first_page);
            server.enqueue(data_fixtures::data_snapshot_last_page);
            auto pager = client.positions_snapshot_pager(user, "2026-12-10", 3);
            auto pages = pager.collect();
            const auto requests = server.requests();
            const auto first_target =
                "/v2/positions/snapshot?user=" + user + "&date=2026-12-10&limit=3";
            const bool gzip =
                !requests.empty() && requests[0].headers.contains("accept-encoding") &&
                requests[0].headers.at("accept-encoding").find("gzip") != std::string::npos;
            auto invalid = client.positions_snapshot_pager(user, "2025-12-01").next_page();
            auto too_large = client.positions_snapshot_pager(user, "2026-12-10", 1001).next_page();
            auto no_user = client.positions_snapshot_pager("", "2026-12-10").next_page();
            const auto invalid_argument = [](const auto &page)
            { return !page.ok() && page.error().code == SdkErrorCode::InvalidArgument; };
            return check(pages.ok() && pages.value().size() == 2 && pages.value()[0].summary &&
                             !pages.value()[1].summary && pages.value()[0].positions.size() == 3 &&
                             pages.value()[1].positions.size() == 2 && pager.done(),
                         "the snapshot pager must yield one item per page until the last") &&
                   check(requests.size() == 2 && requests[0].target == first_target &&
                             requests[1].target.starts_with(first_target + "&cursor=eyJ"),
                         "the snapshot pager must restate the wallet and follow the cursor") &&
                   check(gzip, "snapshot requests must accept gzip, which the endpoint requires") &&
                   check(invalid_argument(invalid) && invalid_argument(too_large) &&
                             invalid_argument(no_user) && server.requests().size() == 2,
                         "invalid snapshot requests must fail before any request");
        }
    } // namespace
} // namespace clob_test

int main()
{
    using namespace clob_test;
    const bool passed = test_recorded_pages() && test_snapshot_variants() &&
                        test_query_validation() && test_snapshot_pager();
    if (!passed) return 1;
    std::cout << "test_data_positions_snapshot passed\n";
    return 0;
}

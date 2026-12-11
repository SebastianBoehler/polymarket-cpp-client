#include "polymarket/clob_client.hpp"
#include "clob_price_history_internal.hpp"

#include <nlohmann/json.hpp>

#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    using json = nlohmann::json;
    using namespace polymarket;

    const std::string history_query = "?token_id=tok&interval=1d";
    const std::string history_path = "/v2/prices-history" + history_query + "&limit=10000";

    std::string price_history_path(const std::string &token, uint64_t start, uint64_t end,
                                   const std::string &interval, const std::string &fidelity)
    {
        return "/v2/prices-history" +
               detail::price_history_query(token, start, end, interval, fidelity) + "&limit=10000";
    }

    json point(uint64_t timestamp, double price)
    {
        return {{"timestamp", timestamp}, {"price", price}, {"resolution_seconds", 86400}};
    }

    // Envelope observed from GET /v2/prices-history on 2026-12-12.
    json page(json items, std::optional<std::string> next_cursor = std::nullopt)
    {
        return {{"data", std::move(items)},
                {"pagination",
                 {{"limit", 10000},
                  {"offset", 0},
                  {"has_more", next_cursor.has_value()},
                  {"next_cursor", next_cursor ? json(*next_cursor) : json(nullptr)}}}};
    }

    HttpResponse response(const json &body, long status = 200)
    {
        HttpResponse result;
        result.status_code = status;
        result.body = body.dump();
        return result;
    }

    bool check(bool condition, const char *message)
    {
        if (!condition) std::cerr << message << '\n';
        return condition;
    }

    std::vector<PriceHistoryPoint> fetch_single(const json &body, long status = 200)
    {
        return detail::fetch_price_history_pages(history_query, [&](const std::string &)
                                                 { return response(body, status); });
    }

    template <typename Call> bool throws_invalid_argument(Call call)
    {
        try
        {
            call();
        }
        catch (const std::invalid_argument &)
        {
            return true;
        }
        return false;
    }

    bool test_request_paths()
    {
        return check(price_history_path("tok+/=", 100, 200, "1h", "5") ==
                         "/v2/prices-history?token_id=tok%2B%2F%3D&start=100&end=200"
                         "&bucket_seconds=300&limit=10000",
                     "absolute price history query mismatch") &&
               check(price_history_path("tok", 0, 0, "1d", "60") ==
                         "/v2/"
                         "prices-history?token_id=tok&interval=1d&bucket_seconds=3600&limit=10000",
                     "relative price history query mismatch") &&
               check(price_history_path("tok", 0, 0, "1d", "") == history_path,
                     "empty fidelity must let the API choose the bucket") &&
               check(price_history_path("tok", 0, 0, "max", "10") ==
                         "/v2/"
                         "prices-history?token_id=tok&interval=max&bucket_seconds=600&limit=10000",
                     "long intervals accept their minimum bucket") &&
               check(price_history_path("tok", 1, 1 + 15 * 86400, "1h", "") ==
                         "/v2/prices-history?token_id=tok&start=1&end=1296001&limit=10000",
                     "a 15-day absolute window must be accepted");
    }

    bool test_rejected_inputs()
    {
        const auto rejects = [](const std::string &token, uint64_t start, uint64_t end,
                                const std::string &interval, const std::string &fidelity)
        {
            return throws_invalid_argument(
                [&] { (void)price_history_path(token, start, end, interval, fidelity); });
        };
        ClobClient client;
        return check(rejects("", 0, 0, "1d", ""), "empty token must be rejected") &&
               check(rejects("tok", 100, 0, "1d", "") && rejects("tok", 0, 100, "1d", ""),
                     "partial absolute windows must be rejected") &&
               check(rejects("tok", 200, 100, "1d", ""), "reversed windows must be rejected") &&
               check(rejects("tok", 1, 2 + 15 * 86400, "1d", ""),
                     "windows over 15 days must be rejected") &&
               check(rejects("tok", 0, 0, "", "") && rejects("tok", 0, 0, "1y", ""),
                     "unknown intervals must be rejected") &&
               check(rejects("tok", 0, 0, "1d", "5+/=") && rejects("tok", 0, 0, "1d", "0") &&
                         rejects("tok", 0, 0, "1d", "1441") && rejects("tok", 0, 0, "1d", "-1"),
                     "fidelity must be whole minutes up to one day") &&
               check(rejects("tok", 0, 0, "max", "5") && rejects("tok", 0, 0, "all", "9") &&
                         rejects("tok", 0, 0, "1m", "1") && rejects("tok", 0, 0, "1w", "4"),
                     "fidelity must respect the per-interval bucket floor") &&
               check(throws_invalid_argument([&]
                                             { (void)client.get_prices_history("", 0, 0, "1d"); }),
                     "the public method must validate before any request");
    }

    bool test_cursor_pagination()
    {
        std::vector<std::string> paths;
        const auto points = detail::fetch_price_history_pages(
            history_query,
            [&](const std::string &path)
            {
                paths.push_back(path);
                if (paths.size() == 1)
                    return response(
                        page(json::array({point(100, 0.115), point(200, 0.12)}), "p+/="));
                return response(page(json::array({point(300, 1.0)})));
            });
        return check(paths.size() == 2 && paths[0] == history_path &&
                         paths[1] == history_path + "&cursor=p%2B%2F%3D",
                     "price history must re-send the window with each cursor") &&
               check(points.size() == 3 && points[0].timestamp == 100 && points[0].price == 0.115 &&
                         points[2].timestamp == 300 && points[2].price == 1.0,
                     "price history pages must be combined oldest first");
    }

    bool test_empty_last_page()
    {
        size_t calls = 0;
        const auto points =
            detail::fetch_price_history_pages(history_query,
                                              [&](const std::string &)
                                              {
                                                  ++calls;
                                                  return response(page(json::array()));
                                              });
        return check(points.empty() && calls == 1,
                     "an empty last page must end price history after one request");
    }

    bool test_malformed_points_fail_closed()
    {
        std::vector<json> malformed(7, point(100, 0.4));
        malformed[0].erase("timestamp");
        malformed[1]["timestamp"] = 0;
        malformed[2]["timestamp"] = -5;
        malformed[3]["price"] = "forty";
        malformed[4]["price"] = 1.5;
        malformed[5].erase("resolution_seconds");
        malformed[6]["resolution_seconds"] = 0.5;
        for (std::size_t i = 0; i < malformed.size(); ++i)
            if (!fetch_single(page(json::array({point(50, 0.3), malformed[i]}))).empty())
                return check(false, ("a malformed point must invalidate the whole page: case " +
                                     std::to_string(i))
                                        .c_str());

        size_t calls = 0;
        const auto later = detail::fetch_price_history_pages(
            history_query,
            [&](const std::string &)
            {
                if (calls++ == 0) return response(page(json::array({point(100, 0.4)}), "next"));
                return response(page(json::array({json{{"timestamp", 200}}})));
            });
        const json retired = {{"error", "CLOB price history has been retired"}};
        return check(calls == 2 && later.empty(),
                     "a malformed later page must invalidate earlier pages") &&
               check(fetch_single(json{{"history", json::array({{{"t", 1}, {"p", 0.4}}})}}).empty(),
                     "the retired CLOB history shape must be rejected") &&
               check(fetch_single(retired, 410).empty(), "HTTP errors must yield no points");
    }
} // namespace

int main(int argc, char **argv)
{
    if (argc == 3 && std::string(argv[1]) == "--live")
    {
        http_global_init();
        ClobClient client;
        const auto points = client.get_prices_history(argv[2], 0, 0, "max", "1440");
        http_global_cleanup();
        return check(!points.empty(), "live Data API price history response must parse") ? 0 : 1;
    }
    return test_request_paths() && test_rejected_inputs() && test_cursor_pagination() &&
                   test_empty_last_page() && test_malformed_points_fail_closed()
               ? 0
               : 1;
}

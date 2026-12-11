#include "polymarket/clob_client.hpp"
#include "clob_positions_internal.hpp"

#include <nlohmann/json.hpp>

#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace
{
    using json = nlohmann::json;
    using namespace polymarket;

    constexpr size_t PAGE_LIMIT = 1000;
    const std::string FIRST_PATH = "/v2/positions?user=0xuser&limit=1000";

    // Row shape observed from GET /v2/positions on 2026-12-12 and documented
    // by the Data API v2 Position schema.
    json position_item(size_t index)
    {
        return {
            {"proxy_wallet", "0x1111111111111111111111111111111111111111"},
            {"token_id", "token-" + std::to_string(index)},
            {"condition_id", "0xaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"},
            {"current_size", 12.5},
            {"avg_price", 0.4},
            {"entry_cost_usdc", 5.0},
            {"entry_fees_usdc", 0.05},
            {"total_cost_usdc", 5.05},
            {"current_price", 0.6},
            {"current_value", 7.5},
            {"total_size", 20.0},
            {"realized_pnl", 1.25},
            {"unrealized_pnl", 2.5},
            {"total_pnl", 3.75},
            {"percent_pnl", 50.0},
            {"percent_realized_pnl", 6.25},
            {"status", "OPEN"},
            {"redeemable", true},
            {"mergeable", false},
            {"negative_risk", false},
            {"archived", false},
            {"title", "Title"},
            {"slug", "market-slug"},
            {"icon", "https://example.test/icon.png"},
            {"event_id", "16125"},
            {"event_slug", "event-slug"},
            {"event_title", "Event"},
            {"group_item_title", "Group"},
            {"outcome", "Yes"},
            {"outcome_index", 0},
            {"opposite_outcome", "No"},
            {"opposite_token_id", "opposite-token"},
            {"end_date", "2026-08-01"},
            {"last_event_at", 0},
            {"first_entry_at", 0},
            {"name", "trader"},
            {"profile_image", ""},
            {"verified", false}};
    }

    json page(json items, std::optional<std::string> next_cursor = std::nullopt)
    {
        return {{"data", std::move(items)},
                {"pagination",
                 {{"limit", PAGE_LIMIT},
                  {"offset", 0},
                  {"has_more", next_cursor.has_value()},
                  {"next_cursor", next_cursor ? json(*next_cursor) : json(nullptr)}}}};
    }

    HttpResponse response_body(std::string body, long status = 200)
    {
        HttpResponse result;
        result.status_code = status;
        result.body = std::move(body);
        return result;
    }

    HttpResponse response(const json &body, long status = 200)
    {
        return response_body(body.dump(), status);
    }

    bool check(bool condition, const char *message)
    {
        if (!condition)
            std::cerr << message << '\n';
        return condition;
    }

    std::vector<Position> fetch_single(const json &body, long status = 200)
    {
        return detail::fetch_position_pages("0xuser", detail::PositionFilter::all,
                                            [&](const std::string &)
                                            { return response(body, status); });
    }

    bool test_cursor_pagination_and_field_mapping()
    {
        std::vector<std::string> paths;
        const auto positions = detail::fetch_position_pages(
            "0xabc+/=", detail::PositionFilter::all,
            [&](const std::string &path)
            {
                paths.push_back(path);
                json items = json::array();
                const size_t count = paths.size() == 1 ? PAGE_LIMIT : 1;
                for (size_t i = 0; i < count; ++i)
                    items.push_back(position_item(i + (count == 1 ? PAGE_LIMIT : 0)));
                return response(paths.size() == 1 ? page(std::move(items), "c+/=")
                                                  : page(std::move(items)));
            });

        const std::string first = "/v2/positions?user=0xabc%2B%2F%3D&limit=1000";
        return check(paths.size() == 2, "positions must stop on a null next_cursor") &&
               check(paths[0] == first && paths[1] == first + "&cursor=c%2B%2F%3D",
                     "positions cursor query mismatch") &&
               check(positions.size() == PAGE_LIMIT + 1 && positions.back().asset == "token-1000",
                     "positions pages must be combined") &&
               check(positions[0].proxy_wallet == "0x1111111111111111111111111111111111111111" &&
                         positions[0].size == 12.5 && positions[0].avg_price == 0.4 &&
                         positions[0].initial_value == 5.0 && positions[0].current_value == 7.5 &&
                         positions[0].cash_pnl == 2.5 && positions[0].percent_pnl == 50.0 &&
                         positions[0].total_bought == 20.0 && positions[0].realized_pnl == 1.25 &&
                         positions[0].percent_realized_pnl == 6.25 && positions[0].cur_price == 0.6,
                     "v2 numeric fields must map onto Position") &&
               check(positions[0].redeemable && !positions[0].mergeable &&
                         !positions[0].negative_risk && positions[0].title == "Title" &&
                         positions[0].slug == "market-slug" &&
                         positions[0].icon == "https://example.test/icon.png" &&
                         positions[0].event_slug == "event-slug" && positions[0].outcome == "Yes" &&
                         positions[0].outcome_index == 0 && positions[0].opposite_outcome == "No" &&
                         positions[0].opposite_asset == "opposite-token" &&
                         positions[0].end_date == "2026-08-01",
                     "v2 descriptive fields must map onto Position");
    }

    bool test_status_filters_and_empty_last_page()
    {
        std::vector<std::string> paths;
        const auto fetch = [&](const std::string &path)
        {
            paths.push_back(path);
            return response(page(json::array()));
        };
        const auto all = detail::fetch_position_pages("0xuser", detail::PositionFilter::all, fetch);
        (void)detail::fetch_position_pages("0xuser", detail::PositionFilter::redeemable, fetch);
        (void)detail::fetch_position_pages("0xuser", detail::PositionFilter::mergeable, fetch);
        return check(all.empty() && paths.size() == 3,
                     "an empty last page must end each listing after one request") &&
               check(paths[0] == FIRST_PATH,
                     "unfiltered positions must use the API default status") &&
               check(paths[1] == "/v2/positions?user=0xuser&status=REDEEMABLE&limit=1000",
                     "redeemable positions must use status=REDEEMABLE") &&
               check(paths[2] == "/v2/positions?user=0xuser&status=MERGEABLE&limit=1000",
                     "mergeable positions must use status=MERGEABLE");
    }

    bool test_atomic_malformed_later_page()
    {
        size_t call = 0;
        const auto positions = detail::fetch_position_pages(
            "0xuser", detail::PositionFilter::all,
            [&](const std::string &)
            {
            if (call++ == 0) return response(page(json::array({position_item(0)}), "next"));
            auto malformed = position_item(1);
            malformed["icon"] = json::object();
            return response(page(json::array({std::move(malformed)})));
            });
        return check(call == 2 && positions.empty(),
                     "a malformed later positions page must invalidate the whole result");
    }

    bool test_failed_later_page_discards_result()
    {
        size_t call = 0;
        const auto positions = detail::fetch_position_pages(
            "0xuser", detail::PositionFilter::all,
            [&](const std::string &)
            {
                if (call++ == 0) return response(page(json::array({position_item(0)}), "next"));
                return response(json{{"error", "rate limited"}}, 429);
            });
        return check(call == 2 && positions.empty(),
                     "a failed later positions page must invalidate the whole result");
    }

    bool test_required_fields_and_strict_types()
    {
        const std::vector<const char *> fields{"proxy_wallet",
                                               "token_id",
                                               "condition_id",
                                               "current_size",
                                               "avg_price",
                                               "entry_cost_usdc",
                                               "current_value",
                                               "unrealized_pnl",
                                               "percent_pnl",
                                               "total_size",
                                               "realized_pnl",
                                               "percent_realized_pnl",
                                               "current_price",
                                               "redeemable",
                                               "mergeable",
                                               "negative_risk"};
        for (const auto *field : fields)
        {
            auto malformed = position_item(0);
            malformed.erase(field);
            if (!fetch_single(page(json::array({malformed}))).empty())
                return check(false, "positions must require identity, amount, and flag fields");
        }

        std::vector<json> malformed(4, position_item(0));
        malformed[0]["current_value"] = "seven";
        malformed[1]["redeemable"] = 1;
        malformed[2]["outcome_index"] = 0.5;
        malformed[3]["token_id"] = nullptr;
        for (const auto &item : malformed)
            if (!fetch_single(page(json::array({item}))).empty())
                return check(false,
                             "position money, flags, index, and identity must be strictly typed");
        return true;
    }

    bool test_nullable_descriptive_fields()
    {
        auto item = position_item(0);
        for (const auto *field : {"title", "slug", "icon", "event_slug", "outcome",
                                  "opposite_outcome", "opposite_token_id", "end_date"})
            item[field] = nullptr;
        item["outcome_index"] = nullptr;
        const auto positions = fetch_single(page(json::array({item})));
        return check(positions.size() == 1 && positions[0].title.empty() &&
                         positions[0].opposite_asset.empty() && positions[0].end_date.empty() &&
                         positions[0].outcome_index == 999,
                     "null descriptive fields must map to empty text and an unlabeled index");
    }

    bool test_envelope_contract()
    {
        auto has_more_without_cursor = page(json::array());
        has_more_without_cursor["pagination"]["has_more"] = true;
        auto cursor_without_has_more = page(json::array(), "next");
        cursor_without_has_more["pagination"]["has_more"] = false;
        auto empty_cursor = page(json::array(), "");
        auto missing_pagination = page(json::array({position_item(0)}));
        missing_pagination.erase("pagination");
        json oversized = json::array();
        for (size_t i = 0; i <= PAGE_LIMIT; ++i)
            oversized.push_back(position_item(i));
        const json retired = {{"error", "Data API v1 has been retired"},
                              {"migration", "https://data-api.polymarket.com/v2/"}};

        return check(fetch_single(json::array({position_item(0)})).empty(),
                     "the retired v1 bare-array shape must be rejected") &&
               check(fetch_single(has_more_without_cursor).empty() &&
                         fetch_single(cursor_without_has_more).empty() &&
                         fetch_single(empty_cursor).empty(),
                     "has_more and next_cursor must agree") &&
               check(fetch_single(missing_pagination).empty(),
                     "positions pages require pagination metadata") &&
               check(fetch_single(page(std::move(oversized))).empty(),
                     "positions pages must not exceed the requested limit") &&
               check(fetch_single(retired, 410).empty(), "HTTP 410 must yield no positions");
    }

    bool test_cursor_cycle_fails_closed()
    {
        std::vector<std::string> paths;
        const auto positions = detail::fetch_position_pages(
            "0xuser", detail::PositionFilter::all,
            [&](const std::string &path)
            {
                paths.push_back(path);
                return response(page(json::array({position_item(paths.size())}), "same"));
            });
        return check(positions.empty() && paths.size() == 2,
                     "a repeated cursor must stop pagination and discard the result");
    }
}

int main(int argc, char **argv)
{
    if (argc == 3 && std::string(argv[1]) == "--live")
    {
        ClobClient client;
        const auto positions = client.get_positions(argv[2]);
        return check(!positions.empty(), "live Data API positions response must parse")
                   ? 0
                   : 1;
    }
    return test_cursor_pagination_and_field_mapping() &&
                   test_status_filters_and_empty_last_page() &&
                   test_atomic_malformed_later_page() && test_failed_later_page_discards_result() &&
                   test_required_fields_and_strict_types() && test_nullable_descriptive_fields() &&
                   test_envelope_contract() && test_cursor_cycle_fails_closed()
               ? 0
               : 1;
}

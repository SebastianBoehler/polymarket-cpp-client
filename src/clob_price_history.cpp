// ClobClient::get_prices_history on top of the Data API v2 client internals.
// The CLOB /prices-history route returns 410 since December 11, 2026.

#include "polymarket/clob_client.hpp"
#include "clob_client_internal.hpp"
#include "clob_price_history_internal.hpp"
#include "data_parsing.hpp"
#include "data_query.hpp"
#include "rest_paging.hpp"

#include <charconv>
#include <chrono>
#include <optional>
#include <stdexcept>

namespace polymarket
{
    namespace detail
    {
        namespace
        {
            constexpr const char *PRICE_HISTORY_ENDPOINT = "/v2/prices-history";
            constexpr std::int64_t MAX_BUCKET_MINUTES = 1440;

            std::int64_t bucket_seconds(const std::string &fidelity)
            {
                std::int64_t minutes = 0;
                const auto *end = fidelity.data() + fidelity.size();
                const auto [ptr, error] = std::from_chars(fidelity.data(), end, minutes);
                if (error != std::errc{} || ptr != end || minutes <= 0 ||
                    minutes > MAX_BUCKET_MINUTES)
                    throw std::invalid_argument(
                        "price history fidelity must be whole minutes up to 1440");
                return minutes * 60;
            }

            Page<PriceHistoryPoint> parse_page(const std::string &body)
            {
                auto source = parse_data_price_history_page(body);
                if (source.items.size() > data_price_history_page_size)
                    throw std::invalid_argument("price history page exceeds the requested limit");
                Page<PriceHistoryPoint> page;
                page.items.reserve(source.items.size());
                for (const auto &item : source.items)
                {
                    if (item.timestamp <= 0)
                        throw std::invalid_argument("price history timestamp must be positive");
                    if (!(item.price >= 0.0 && item.price <= 1.0))
                        throw std::invalid_argument("price history price must be within [0, 1]");
                    page.items.push_back(
                        {static_cast<uint64_t>(item.timestamp), item.price});
                }
                page.next_cursor = std::move(source.next_cursor);
                page.has_more = source.has_more;
                return page;
            }
        } // namespace

        std::string price_history_query(const std::string &token_id, uint64_t start_ts,
                                        uint64_t end_ts, const std::string &interval,
                                        const std::string &fidelity)
        {
            if ((start_ts == 0) != (end_ts == 0))
                throw std::invalid_argument("price history requires both start_ts and end_ts");
            DataPriceHistoryFilter filter;
            if (start_ts > 0)
            {
                filter.start = static_cast<std::int64_t>(start_ts);
                filter.end = static_cast<std::int64_t>(end_ts);
            }
            else
            {
                if (interval.empty())
                    throw std::invalid_argument(
                        "price history interval must be one of max, all, 1m, 1w, 1d, 6h, 1h");
                filter.interval = interval;
            }
            if (!fidelity.empty()) filter.bucket_seconds = bucket_seconds(fidelity);
            const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                                 std::chrono::system_clock::now().time_since_epoch())
                                 .count();
            return data_price_history_query(token_id, filter, data_price_history_page_size, now);
        }

        std::vector<PriceHistoryPoint> fetch_price_history_pages(const std::string &query,
                                                                 const PriceHistoryFetch &fetch)
        {
            try
            {
                auto points = keyset_pager<PriceHistoryPoint>(
                                  PRICE_HISTORY_ENDPOINT, query, data_price_history_page_size,
                                  {}, std::nullopt, "cursor", fetch, parse_page)
                                  .collect();
                return points ? std::move(points.value()) : std::vector<PriceHistoryPoint>{};
            }
            catch (...)
            {
                return {};
            }
        }
    } // namespace detail

    std::vector<ClobClient::PriceHistoryPoint>
    ClobClient::get_prices_history(const std::string &token_id, uint64_t start_ts, uint64_t end_ts,
                                   const std::string &interval, const std::string &fidelity)
    {
        const auto query =
            detail::price_history_query(token_id, start_ts, end_ts, interval, fidelity);
        return detail::fetch_price_history_pages(
            query, [this](const std::string &path) { return read([&] { return data_http_.get(path); }); });
    }
} // namespace polymarket

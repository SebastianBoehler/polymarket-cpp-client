#pragma once

#include "polymarket/clob_types.hpp"
#include "polymarket/http_client.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace polymarket::detail
{
    using PriceHistoryFetch = std::function<HttpResponse(const std::string &)>;

    // Builds the Data API GET /v2/prices-history query ("?token_id=..."). A
    // nonzero start_ts/end_ts pair selects an absolute window of at most 15
    // days; otherwise `interval` (max, all, 1m, 1w, 1d, 6h, 1h) selects a
    // relative one. A non-empty `fidelity` is a bucket width in whole minutes,
    // sent as bucket_seconds. Throws std::invalid_argument for inputs the API
    // rejects.
    std::string price_history_query(const std::string &token_id, uint64_t start_ts,
                                    uint64_t end_ts, const std::string &interval,
                                    const std::string &fidelity);

    // Follows every cursor page of a price history query. Returns an empty
    // vector when any page fails or is malformed.
    std::vector<PriceHistoryPoint> fetch_price_history_pages(const std::string &query,
                                                             const PriceHistoryFetch &fetch);
} // namespace polymarket::detail

#pragma once

#include "polymarket/clob_types.hpp"
#include "polymarket/http_client.hpp"
#include "polymarket/pagination.hpp"

#include <functional>
#include <string>
#include <vector>

namespace polymarket::detail
{
    enum class PositionFilter
    {
        all,
        redeemable,
        mergeable
    };

    using PositionFetch = std::function<HttpResponse(const std::string &)>;

    // Pages of GET /v2/positions for `address`, mapped to the legacy Position
    // layout. The Data API pages with opaque cursors.
    Paginator<Position> position_paginator(const std::string &address, PositionFilter filter,
                                           PositionFetch fetch, const PageRequest &resume = {});

    // Every page of GET /v2/positions for `address`. Returns an empty vector
    // when any page fails or is malformed.
    std::vector<Position> fetch_position_pages(const std::string &address,
                                               PositionFilter filter,
                                               const PositionFetch &fetch);
}

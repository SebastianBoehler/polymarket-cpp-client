// ClobClient's position reads on top of the Data API v2 client internals.

#include "clob_positions_internal.hpp"
#include "data_client_internal.hpp"
#include "data_parsing.hpp"
#include "data_query.hpp"
#include "rest_paging.hpp"

#include <optional>
#include <stdexcept>
#include <utility>

namespace polymarket::detail
{
    namespace
    {
        constexpr const char *positions_endpoint = "/v2/positions";
        // The Data API reports an unlabeled outcome as null; Position keeps 999.
        constexpr int unlabeled_outcome_index = 999;

        Position to_position(DataPosition &&item)
        {
            Position position;
            position.proxy_wallet = std::move(item.wallet);
            position.asset = std::move(item.asset_id);
            position.condition_id = std::move(item.condition_id);
            position.size = item.current_size;
            position.avg_price = item.avg_price;
            position.initial_value = item.entry_cost_usdc;
            position.current_value = item.current_value;
            position.cash_pnl = item.unrealized_pnl;
            position.percent_pnl = item.percent_pnl;
            position.total_bought = item.total_size;
            position.realized_pnl = item.realized_pnl;
            position.percent_realized_pnl = item.percent_realized_pnl;
            position.cur_price = item.current_price;
            position.redeemable = item.redeemable;
            position.mergeable = item.mergeable;
            position.title = std::move(item.title);
            position.slug = std::move(item.slug);
            position.icon = std::move(item.icon);
            position.event_slug = std::move(item.event_slug);
            position.outcome = std::move(item.outcome);
            position.outcome_index = item.outcome_index.value_or(unlabeled_outcome_index);
            position.opposite_outcome = std::move(item.opposite_outcome);
            position.opposite_asset = std::move(item.opposite_asset_id);
            position.end_date = std::move(item.end_date);
            position.negative_risk = item.negative_risk;
            return position;
        }

        Page<Position> parse_position_page(const std::string &body)
        {
            auto source = parse_data_position_page(body);
            if (source.items.size() > data_max_page_size)
                throw std::invalid_argument("positions page exceeds the requested limit");
            Page<Position> page;
            page.items.reserve(source.items.size());
            for (auto &item : source.items)
                page.items.push_back(to_position(std::move(item)));
            page.next_cursor = std::move(source.next_cursor);
            page.counted = source.counted;
            page.has_more = source.has_more;
            return page;
        }

        std::string status_for(PositionFilter filter)
        {
            switch (filter)
            {
            case PositionFilter::redeemable:
                return "REDEEMABLE";
            case PositionFilter::mergeable:
                return "MERGEABLE";
            case PositionFilter::all:
                return {};
            }
            throw std::invalid_argument("invalid position filter");
        }
    }

    Paginator<Position> position_paginator(const std::string &address, PositionFilter filter,
                                           PositionFetch fetch, const PageRequest &resume)
    {
        DataPositionFilter request;
        request.user = address;
        request.status = status_for(filter);
        std::string query;
        std::optional<SdkError> invalid;
        try
        {
            query = data_position_query(request);
        }
        catch (const std::invalid_argument &ex)
        {
            invalid = invalid_argument_error(ex.what(), positions_endpoint);
        }
        return keyset_pager<Position>(positions_endpoint, query, data_max_page_size, resume,
                                      std::move(invalid), "cursor", std::move(fetch),
                                      parse_position_page);
    }

    std::vector<Position> fetch_position_pages(const std::string &address,
                                               PositionFilter filter,
                                               const PositionFetch &fetch)
    {
        if (address.empty() || !fetch)
            return {};
        try
        {
            auto positions = position_paginator(address, filter, fetch).collect();
            return positions ? std::move(positions.value()) : std::vector<Position>{};
        }
        catch (...)
        {
            return {};
        }
    }
}

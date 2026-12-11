#include "polymarket/clob_client.hpp"
#include "clob_client_internal.hpp"
#include "clob_positions_internal.hpp"

namespace polymarket
{
    namespace
    {
        std::string position_address(const ClobClient &client,
                                     const std::string &requested)
        {
            if (!requested.empty())
                return requested;
            if (!client.get_funder_address().empty())
                return client.get_funder_address();
            return client.get_address();
        }
    }

    std::vector<ClobClient::Position> ClobClient::get_positions(
        const std::string &user_address)
    {
        return detail::fetch_position_pages(
            position_address(*this, user_address), detail::PositionFilter::all,
            [this](const std::string &path) { return read([&] { return data_http_.get(path); }); });
    }

    std::vector<ClobClient::Position> ClobClient::get_redeemable_positions(
        const std::string &user_address)
    {
        return detail::fetch_position_pages(
            position_address(*this, user_address), detail::PositionFilter::redeemable,
            [this](const std::string &path) { return read([&] { return data_http_.get(path); }); });
    }

    std::vector<ClobClient::Position> ClobClient::get_mergeable_positions(
        const std::string &user_address)
    {
        return detail::fetch_position_pages(
            position_address(*this, user_address), detail::PositionFilter::mergeable,
            [this](const std::string &path) { return read([&] { return data_http_.get(path); }); });
    }

    Paginator<ClobClient::Position> ClobClient::positions_pager(const std::string &user_address,
                                                                const PageRequest &resume)
    {
        return detail::position_paginator(
            position_address(*this, user_address), detail::PositionFilter::all,
            [this](const std::string &path) { return read([&] { return data_http_.get(path); }); },
            resume);
    }

    Paginator<ClobClient::Position>
    ClobClient::redeemable_positions_pager(const std::string &user_address,
                                           const PageRequest &resume)
    {
        return detail::position_paginator(
            position_address(*this, user_address), detail::PositionFilter::redeemable,
            [this](const std::string &path) { return read([&] { return data_http_.get(path); }); },
            resume);
    }

    Paginator<ClobClient::Position>
    ClobClient::mergeable_positions_pager(const std::string &user_address,
                                          const PageRequest &resume)
    {
        return detail::position_paginator(
            position_address(*this, user_address), detail::PositionFilter::mergeable,
            [this](const std::string &path) { return read([&] { return data_http_.get(path); }); },
            resume);
    }
}

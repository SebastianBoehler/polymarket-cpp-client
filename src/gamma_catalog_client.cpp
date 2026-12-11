#include "polymarket/gamma_client.hpp"

#include "gamma_client_internal.hpp"
#include "gamma_parsing.hpp"
#include "gamma_query.hpp"

#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace polymarket
{
    namespace
    {
        constexpr std::size_t unlimited_offset = std::numeric_limits<std::size_t>::max();
    } // namespace

    Result<GammaTag> GammaClient::get_tag_by_id(const std::string &id,
                                                const GammaTagLookupOptions &options)
    {
        return fetch<GammaTag>(
            [&]
            { return detail::gamma_id_path("tag", id) + detail::gamma_tag_lookup_query(options); },
            detail::parse_gamma_tag_response);
    }

    Result<GammaTag> GammaClient::get_tag_by_slug(const std::string &slug,
                                                  const GammaTagLookupOptions &options)
    {
        return fetch<GammaTag>(
            [&]
            {
                if (options.include_template)
                    throw std::invalid_argument(
                        "include_template is only supported for tag id lookup.");
                return detail::gamma_slug_path("tag", slug) +
                       detail::gamma_tag_lookup_query(options);
            },
            detail::parse_gamma_tag_response);
    }

    Result<std::vector<GammaRelatedTag>>
    GammaClient::get_related_tags_by_id(const std::string &id,
                                        const GammaRelatedTagOptions &options)
    {
        return fetch<std::vector<GammaRelatedTag>>(
            [&]
            {
                return detail::gamma_id_path("tag", id) + "/related-tags" +
                       detail::gamma_related_tag_query(options);
            },
            detail::parse_gamma_related_tags);
    }

    Result<std::vector<GammaRelatedTag>>
    GammaClient::get_related_tags_by_slug(const std::string &slug,
                                          const GammaRelatedTagOptions &options)
    {
        return fetch<std::vector<GammaRelatedTag>>(
            [&]
            {
                if (options.omit_empty || !options.status.empty())
                    throw std::invalid_argument(
                        "omit_empty and status are only supported for related tag id lookup.");
                return detail::gamma_slug_path("tag", slug) + "/related-tags";
            },
            detail::parse_gamma_related_tags);
    }

    Result<std::vector<GammaTag>>
    GammaClient::get_related_tag_resources_by_id(const std::string &id,
                                                 const GammaRelatedTagResourceOptions &options)
    {
        return fetch<std::vector<GammaTag>>(
            [&]
            {
                return detail::gamma_id_path("tag", id) + "/related-tags/tags" +
                       detail::gamma_related_tag_resource_query(options);
            },
            detail::parse_gamma_tag_references);
    }

    Result<std::vector<GammaTag>>
    GammaClient::get_related_tag_resources_by_slug(const std::string &slug,
                                                   const GammaRelatedTagResourceOptions &options)
    {
        return fetch<std::vector<GammaTag>>(
            [&]
            {
                return detail::gamma_slug_path("tag", slug) + "/related-tags/tags" +
                       detail::gamma_related_tag_resource_query(options);
            },
            detail::parse_gamma_tag_references);
    }

    Result<GammaSeries> GammaClient::get_series(const std::string &id, const std::string &locale)
    {
        return fetch<GammaSeries>(
            [&]
            {
                if (id.empty()) throw std::invalid_argument("id cannot be empty");
                detail::QueryBuilder query;
                query.add("locale", locale);
                return "/series/" + detail::percent_encode_query_value(id) + query.str();
            },
            detail::parse_gamma_series_response);
    }

    Result<std::vector<GammaSport>> GammaClient::get_sports()
    {
        return fetch<std::vector<GammaSport>>([] { return std::string("/sports"); },
                                              detail::parse_gamma_sports);
    }

    Result<std::vector<std::string>> GammaClient::get_sports_market_types()
    {
        return fetch<std::vector<std::string>>([] { return std::string("/sports/market-types"); },
                                               detail::parse_gamma_sports_market_types);
    }

    Paginator<GammaTag> GammaClient::tags_pager(const GammaTagFilter &filter, std::size_t page_size,
                                                const PageRequest &resume)
    {
        return offset_pager<GammaTag>(
            "/tags", page_size, 100, unlimited_offset, resume,
            [&] { return detail::gamma_tag_list_query(filter); },
            detail::list_page<GammaTag>(detail::parse_gamma_tag_references));
    }

    Paginator<GammaSeries> GammaClient::series_pager(const GammaSeriesFilter &filter,
                                                     std::size_t page_size,
                                                     const PageRequest &resume)
    {
        return offset_pager<GammaSeries>(
            "/series", page_size, 50, unlimited_offset, resume,
            [&] { return detail::gamma_series_list_query(filter); },
            detail::list_page<GammaSeries>(detail::parse_gamma_series_list));
    }

    Paginator<GammaTeam> GammaClient::teams_pager(const GammaTeamFilter &filter,
                                                  std::size_t page_size, const PageRequest &resume)
    {
        return offset_pager<GammaTeam>(
            "/teams", page_size, 100, unlimited_offset, resume,
            [&] { return detail::gamma_team_list_query(filter); },
            detail::list_page<GammaTeam>(detail::parse_gamma_teams));
    }

    Paginator<GammaMarketClarification>
    GammaClient::market_clarifications_pager(const GammaMarketClarificationFilter &filter,
                                             std::size_t page_size, const PageRequest &resume)
    {
        return offset_pager<GammaMarketClarification>(
            "/market-clarifications", page_size, 100, unlimited_offset, resume,
            [&] { return detail::gamma_market_clarification_query(filter); },
            detail::list_page<GammaMarketClarification>(detail::parse_gamma_market_clarifications));
    }
} // namespace polymarket

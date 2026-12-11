// Protocol V2 market selection: version parsing, the V2 position ID namespace,
// Gamma outcome ID selection, CLOB market versions and exchange routing.
// Namespace cases mirror py-sdk tests/unit/test_poly_v2.py (f4b42a0); Gamma
// shapes follow live gamma-api.polymarket.com responses from 2026-12-12.
#include "check_support.hpp"
#include "polymarket/market_fetcher.hpp"
#include "polymarket/market_protocol.hpp"
#include "polymarket/polymarket_contracts.hpp"

#include <stdexcept>
#include <string>

using namespace polymarket;
using check_support::check;
using check_support::expect_throws;

namespace
{
    // Live IDs: a v1 clobTokenId and the YES/NO positionIds of a v2 market.
    const std::string kCtfToken =
        "53135072462907880191400140706440867753044989936304433583131786753949599718775";
    const std::string kV2Yes =
        "476365678671567871946025567050152128434160970397380535881421965158374178816";
    const std::string kV2No =
        "476365678671567871946025567050152128434160970397380535881421965158374178817";

    void protocol_helpers()
    {
        check(market_protocol_from_version("v1") == MarketProtocol::Ctf, "v1 is CTF");
        check(market_protocol_from_version("v2") == MarketProtocol::V2, "v2 is Protocol V2");
        expect_throws<std::invalid_argument>("missing version", []
                                             { (void)market_protocol_from_version(""); });
        expect_throws<std::invalid_argument>("unsupported version", []
                                             { (void)market_protocol_from_version("v3"); });
        check(std::string(market_protocol_version(MarketProtocol::V2)) == "v2" &&
                  std::string(market_protocol_version(MarketProtocol::Ctf)) == "v1",
              "protocol version strings");
        check(std::string(order_domain_version(MarketProtocol::V2)) == "3" &&
                  std::string(order_domain_version(MarketProtocol::Ctf)) == "2",
              "order domain versions");
        check(std::string(conditional_asset_type(MarketProtocol::V2)) == "CONDITIONAL-V2" &&
                  std::string(conditional_asset_type(MarketProtocol::Ctf)) == "CONDITIONAL",
              "balance asset types");
        check(v2_resolution_status_from_string("inactive") == V2ResolutionStatus::Inactive &&
                  v2_resolution_status_from_string("active") == V2ResolutionStatus::Active &&
                  v2_resolution_status_from_string("resolved") == V2ResolutionStatus::Resolved,
              "resolution statuses");
        expect_throws<std::invalid_argument>("unknown resolution status", []
                                             { (void)v2_resolution_status_from_string("proposed"); });
    }

    void position_id_namespace()
    {
        check(is_v2_position_id(kV2Yes) && is_v2_position_id(kV2No), "live V2 positionIds");
        check(!is_v2_position_id(kCtfToken), "live CTF clobTokenId");
        // py-sdk: YES of condition 0x01 + 30 zero bytes; 1 << 40 is outside.
        check(is_v2_position_id("0x01" + std::string(60, '0') + "00"), "hex V2 position ID");
        check(!is_v2_position_id(std::to_string(1ULL << 40)), "bit 40 set");
        check(is_v2_position_id(std::to_string((1ULL << 40) - 1)), "bits below 40 are free");
        check(!is_v2_position_id("0x" + std::string(38, '0') + "80" + std::string(24, '0')),
              "bit 103 set");
        check(!is_v2_position_id("0x" + std::string(40, '0') + "ff" + std::string(22, '0')),
              "bits 88..95 set");
        check(!is_v2_position_id("not-an-id") && !is_v2_position_id("1_0") &&
                  !is_v2_position_id("") && !is_v2_position_id("-1"),
              "malformed IDs are not V2");
        check(!is_v2_position_id("1" + std::string(78, '0')), "IDs above uint256 are not V2");
    }

    std::string gamma_event(const std::string &market_fields)
    {
        return R"([{"slug":"evt","active":true,"closed":false,"markets":[{"question":"Q",
          "conditionId":"0xc0","active":true,"closed":false,"acceptingOrders":true,
          "outcomes":"[\"Yes\",\"No\"]",)" +
               market_fields + "}]}]";
    }

    void gamma_outcome_ids()
    {
        // Both fields present: version decides. Gamma also mirrors V2 IDs into clobTokenIds.
        const auto v2 = detail::parse_gamma_market_json(
            gamma_event(R"("version":"v2","positionIds":[")" + kV2Yes + R"(",")" + kV2No +
                        R"("],"clobTokenIds":"[\"1\",\"2\"]","resolutionStatus":"active")"),
            "btc");
        check(v2 && v2->protocol == MarketProtocol::V2 && v2->token_yes == kV2Yes &&
                  v2->token_no == kV2No,
              "v2 markets trade positionIds");

        const auto v1 = detail::parse_gamma_market_json(
            gamma_event(R"("version":"v1","clobTokenIds":"[\")" + kCtfToken +
                        R"(\",\"2\"]","positionIds":[")" + kV2Yes + R"(",")" + kV2No + R"("])"),
            "btc");
        check(v1 && v1->protocol == MarketProtocol::Ctf && v1->token_yes == kCtfToken &&
                  v1->token_no == "2",
              "v1 markets trade the decoded clobTokenIds");

        const char *rejected[] = {
            R"("clobTokenIds":"[\"1\",\"2\"]")",
            R"("version":"v3","positionIds":["1","2"])",
            R"("version":"v2","clobTokenIds":"[\"1\",\"2\"]")",
            R"("version":"v2","positionIds":["1","0x2"])",
            R"("version":"v2","positionIds":[1,2])",
            R"("version":"v1","clobTokenIds":"[\"yes-token\",\"2\"]")",
            R"("version":"v1","clobTokenIds":"[\"1\"]")",
        };
        for (const auto *fields : rejected)
            check(!detail::parse_gamma_market_json(gamma_event(fields), "btc"),
                  std::string("Gamma market must be rejected: ") + fields);

        const std::string ctf_as_v2 = R"("version":"v2","positionIds":[")" + kCtfToken +
                                      R"(",")" + kV2No + R"("])";
        check(!detail::parse_gamma_market_json(gamma_event(ctf_as_v2), "btc"),
              "v2 positionIds outside the V2 namespace are rejected");
    }

    void clob_market_versions()
    {
        const auto markets = detail::parse_clob_markets_json(
            R"({"data":[
              {"condition_id":"v2","version":"v2","tokens":[{"token_id":"1","outcome":"Yes"}]},
              {"condition_id":"v1","version":"v1","tokens":[{"token_id":"2","outcome":"Yes"}]},
              {"condition_id":"legacy","tokens":[{"token_id":"3","outcome":"Yes"}]},
              {"condition_id":"bad","version":"v9","tokens":[{"token_id":"4","outcome":"Yes"}]}]})");
        check(markets.size() == 3, "unsupported CLOB versions are not materialized");
        if (markets.size() != 3)
            return;
        check(markets[0].protocol == MarketProtocol::V2 && markets[1].protocol == MarketProtocol::Ctf &&
                  markets[2].protocol == MarketProtocol::Ctf,
              "CLOB market version maps to protocol");
        check(MarketFetcher::to_market_state(markets[0]).protocol == MarketProtocol::V2,
              "market state keeps the protocol");
        const LiveMarketState live(MarketFetcher::to_market_state(markets[0]));
        check(live.protocol == MarketProtocol::V2, "live market state keeps the protocol");
    }

    void exchange_routing()
    {
        const auto contracts = PolymarketContracts::polygon_mainnet();
        check(contracts.exchange_v3 == "0xe3333700cA9d93003F00f0F71f8515005F6c00Aa",
              "ExchangeV3 address");
        check(contracts.order_exchange(MarketProtocol::V2, false) == contracts.exchange_v3 &&
                  contracts.order_exchange(MarketProtocol::V2, true) == contracts.exchange_v3,
              "V2 orders route to ExchangeV3 regardless of neg risk");
        check(contracts.order_exchange(MarketProtocol::Ctf, false) == contracts.standard_exchange &&
                  contracts.order_exchange(MarketProtocol::Ctf, true) == contracts.neg_risk_exchange,
              "CTF orders keep their exchanges");
    }
} // namespace

int main()
{
    protocol_helpers();
    position_id_namespace();
    gamma_outcome_ids();
    clob_market_versions();
    exchange_routing();
    return check_support::finish("test_market_protocol");
}

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace polymarket
{
    // The position system a market lives on. Gamma and the CLOB report it as
    // the market `version`: "v1" for CTF markets and "v2" for Polymarket
    // Protocol V2 markets (created from 2026-12-01).
    enum class MarketProtocol : std::uint8_t
    {
        Ctf, // "v1": ConditionalTokens positions, CTF Exchange, order domain "2"
        V2   // "v2": PositionManager positions, ExchangeV3, order domain "3"
    };

    // Maps a Gamma or CLOB market `version` ("v1" or "v2") to its protocol.
    // Throws std::invalid_argument for missing (empty) or unsupported versions.
    MarketProtocol market_protocol_from_version(std::string_view version);

    // The `version` string Gamma and the CLOB use for the protocol.
    const char *market_protocol_version(MarketProtocol protocol);

    // True when asset_id (base-10 or 0x-hex uint256) lies in the Protocol V2
    // position ID namespace: bits 40..103 are all zero. This is the rule the
    // official SDKs use to route orders to ExchangeV3. Returns false for
    // malformed IDs. CTF token IDs are keccak hashes and fall outside it.
    bool is_v2_position_id(std::string_view asset_id);

    // EIP-712 domain version for orders on the protocol's exchange:
    // "2" for CTF Exchange orders and "3" for ExchangeV3 orders.
    const char *order_domain_version(MarketProtocol protocol);

    // `asset_type` for CLOB /balance-allowance reads of outcome positions:
    // "CONDITIONAL" for CTF positions and "CONDITIONAL-V2" for V2 positions.
    // pUSD collateral always uses "COLLATERAL".
    const char *conditional_asset_type(MarketProtocol protocol);

    // Resolution state of a Protocol V2 market, read from Gamma
    // `resolutionStatus`. CTF markets keep using `umaResolutionStatus`.
    enum class V2ResolutionStatus : std::uint8_t
    {
        Inactive,
        Active,
        Resolved
    };

    // Parses "inactive", "active" or "resolved". Throws std::invalid_argument
    // for any other value.
    V2ResolutionStatus v2_resolution_status_from_string(std::string_view status);

} // namespace polymarket

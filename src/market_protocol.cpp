#include "polymarket/market_protocol.hpp"
#include "evm_uint.hpp"

#include <stdexcept>
#include <string>

namespace polymarket
{
    MarketProtocol market_protocol_from_version(std::string_view version)
    {
        if (version == "v1")
            return MarketProtocol::Ctf;
        if (version == "v2")
            return MarketProtocol::V2;
        if (version.empty())
            throw std::invalid_argument("market version is missing");
        throw std::invalid_argument("unsupported market version \"" + std::string(version) + "\"");
    }

    const char *market_protocol_version(MarketProtocol protocol)
    {
        return protocol == MarketProtocol::V2 ? "v2" : "v1";
    }

    bool is_v2_position_id(std::string_view asset_id)
    {
        std::vector<uint8_t> word;
        try
        {
            word = detail::parse_uint256_word(std::string(asset_id));
        }
        catch (const std::invalid_argument &)
        {
            return false;
        }
        // Big-endian word: bit n lives in byte 31 - n / 8. Bits 40..103 are
        // bytes 19..26 (byte 26 holds bits 40..47, byte 19 holds 96..103).
        for (size_t index = 19; index <= 26; ++index)
        {
            if (word[index] != 0)
                return false;
        }
        return true;
    }

    const char *order_domain_version(MarketProtocol protocol)
    {
        return protocol == MarketProtocol::V2 ? "3" : "2";
    }

    const char *conditional_asset_type(MarketProtocol protocol)
    {
        return protocol == MarketProtocol::V2 ? "CONDITIONAL-V2" : "CONDITIONAL";
    }

    V2ResolutionStatus v2_resolution_status_from_string(std::string_view status)
    {
        if (status == "inactive")
            return V2ResolutionStatus::Inactive;
        if (status == "active")
            return V2ResolutionStatus::Active;
        if (status == "resolved")
            return V2ResolutionStatus::Resolved;
        throw std::invalid_argument("unsupported resolutionStatus \"" + std::string(status) + "\"");
    }
} // namespace polymarket

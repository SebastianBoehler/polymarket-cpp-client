#include "polymarket/order_signer.hpp"

#include <ethash/keccak.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace polymarket
{
    namespace
    {
        const std::string BYTES32_ZERO = "0x0000000000000000000000000000000000000000000000000000000000000000";
        const std::string ZERO_ADDRESS = "0x0000000000000000000000000000000000000000";
        const std::string V2_ORDER_TYPE =
            "Order(uint256 salt,address maker,address signer,uint256 tokenId,"
            "uint256 makerAmount,uint256 takerAmount,uint8 side,uint8 signatureType,"
            "uint256 timestamp,bytes32 metadata,bytes32 builder)";

        using Word = std::array<uint8_t, 32>;

        uint8_t hex_nibble(char character)
        {
            if (character >= '0' && character <= '9') return static_cast<uint8_t>(character - '0');
            if (character >= 'a' && character <= 'f')
                return static_cast<uint8_t>(character - 'a' + 10);
            if (character >= 'A' && character <= 'F')
                return static_cast<uint8_t>(character - 'A' + 10);
            throw std::invalid_argument("hex input contains a non-hexadecimal character");
        }

        // Decodes optionally 0x-prefixed hex into the last bytes of `output`
        // (left padding stays zero). Returns the decoded byte count.
        std::size_t decode_hex_right(std::string_view hex, uint8_t *output, std::size_t capacity)
        {
            if (hex.size() >= 2 && hex[0] == '0' && (hex[1] == 'x' || hex[1] == 'X'))
                hex.remove_prefix(2);
            if (hex.size() % 2 != 0)
                throw std::invalid_argument("hex input must contain complete bytes");
            const std::size_t bytes = hex.size() / 2;
            if (bytes > capacity) return bytes;
            uint8_t *target = output + (capacity - bytes);
            for (std::size_t index = 0; index < bytes; ++index)
                target[index] = static_cast<uint8_t>((hex_nibble(hex[2 * index]) << 4) |
                                                     hex_nibble(hex[2 * index + 1]));
            return bytes;
        }

        // ABI uint256 from a decimal string or a 0x-prefixed hex string.
        void write_uint256(const std::string &value, uint8_t *output)
        {
            std::memset(output, 0, 32);
            if (value.empty()) return;
            if (value.size() >= 2 && value[0] == '0' && value[1] == 'x')
            {
                if (decode_hex_right(value, output, 32) > 32)
                    throw std::invalid_argument("uint256 value exceeds 32 bytes");
                return;
            }
            if (!std::all_of(value.begin(), value.end(),
                             [](char digit) { return digit >= '0' && digit <= '9'; }))
                throw std::invalid_argument("uint256 value must be an unsigned decimal integer");
            // Eight little-endian 32-bit limbs, consuming up to nine digits per step.
            std::array<uint64_t, 8> limbs{};
            std::size_t at = 0;
            while (at < value.size())
            {
                const std::size_t take = std::min<std::size_t>(9, value.size() - at);
                uint64_t chunk = 0;
                uint64_t scale = 1;
                for (std::size_t index = 0; index < take; ++index)
                {
                    chunk = chunk * 10 + static_cast<uint64_t>(value[at + index] - '0');
                    scale *= 10;
                }
                at += take;
                uint64_t carry = chunk;
                for (auto &limb : limbs)
                {
                    const uint64_t next = limb * scale + carry;
                    limb = next & 0xffffffffULL;
                    carry = next >> 32;
                }
                if (carry != 0) throw std::invalid_argument("uint256 value exceeds 32 bytes");
            }
            for (std::size_t limb = 0; limb < limbs.size(); ++limb)
            {
                uint8_t *word = output + 28 - 4 * limb;
                word[0] = static_cast<uint8_t>(limbs[limb] >> 24);
                word[1] = static_cast<uint8_t>(limbs[limb] >> 16);
                word[2] = static_cast<uint8_t>(limbs[limb] >> 8);
                word[3] = static_cast<uint8_t>(limbs[limb]);
            }
        }

        void write_address(const std::string &address, uint8_t *output)
        {
            std::memset(output, 0, 32);
            uint8_t bytes[20];
            if (decode_hex_right(address, bytes, sizeof(bytes)) != sizeof(bytes))
                throw std::invalid_argument("order address must be exactly 20 bytes");
            std::memcpy(output + 12, bytes, sizeof(bytes));
        }

        void write_bytes32(const std::string &value, uint8_t *output)
        {
            if (value.empty())
            {
                std::memset(output, 0, 32);
                return;
            }
            if (decode_hex_right(value, output, 32) != 32)
                throw std::invalid_argument("bytes32 value must be exactly 32 bytes");
        }

        void write_small(unsigned value, uint8_t *output)
        {
            std::memset(output, 0, 32);
            output[31] = static_cast<uint8_t>(value);
        }

        std::string strip_0x(const std::string &hex)
        {
            if (hex.size() >= 2 && (hex.substr(0, 2) == "0x" || hex.substr(0, 2) == "0X"))
                return hex.substr(2);
            return hex;
        }

        std::string string_to_hex_no_prefix(const std::string &text)
        {
            std::ostringstream oss;
            for (unsigned char c : text)
                oss << std::hex << std::setfill('0') << std::setw(2) << static_cast<int>(c);
            return oss.str();
        }

        std::string current_time_millis()
        {
            auto now = std::chrono::system_clock::now().time_since_epoch();
            auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
            return std::to_string(millis);
        }

        void validate_order_enums(const OrderData &order)
        {
            if (order.side != OrderSide::BUY && order.side != OrderSide::SELL)
                throw std::invalid_argument("order side must be BUY or SELL");
            if (order.signature_type != SignatureType::EOA &&
                order.signature_type != SignatureType::POLY_PROXY &&
                order.signature_type != SignatureType::POLY_GNOSIS_SAFE &&
                order.signature_type != SignatureType::POLY_1271)
                throw std::invalid_argument("unsupported order signature type");
        }
    }

    std::array<uint8_t, 32> OrderSigner::hash_order_v2(const OrderData &order, const std::string &salt)
    {
        static const auto type_hash = keccak256(V2_ORDER_TYPE);
        std::array<uint8_t, 32 * 12> encoded;
        uint8_t *field = encoded.data();
        std::memcpy(field, type_hash.data(), 32);
        write_uint256(salt, field += 32);
        write_address(order.maker, field += 32);
        write_address(order.signer, field += 32);
        write_uint256(order.token_id, field += 32);
        write_uint256(order.maker_amount, field += 32);
        write_uint256(order.taker_amount, field += 32);
        write_small(static_cast<unsigned>(order.side), field += 32);
        write_small(static_cast<unsigned>(order.signature_type), field += 32);
        write_uint256(order.timestamp, field += 32);
        write_bytes32(order.metadata, field += 32);
        write_bytes32(order.builder, field += 32);
        const auto hash = ethash::keccak256(encoded.data(), encoded.size());
        std::array<uint8_t, 32> result;
        std::memcpy(result.data(), hash.bytes, result.size());
        return result;
    }

    SignedOrder OrderSigner::sign_order(const OrderData &order, const std::string &exchange_address)
    {
        return sign_order_with_salt(order, exchange_address, generate_salt(), MarketProtocol::Ctf);
    }

    SignedOrder OrderSigner::sign_order(const OrderData &order, const std::string &exchange_address,
                                        MarketProtocol protocol)
    {
        return sign_order_with_salt(order, exchange_address, generate_salt(), protocol);
    }

    SignedOrder OrderSigner::sign_order_with_salt(const OrderData &order, const std::string &exchange_address, const std::string &salt)
    {
        return sign_order_with_salt(order, exchange_address, salt, MarketProtocol::Ctf);
    }

    SignedOrder OrderSigner::sign_order_with_salt(const OrderData &order,
                                                  const std::string &exchange_address,
                                                  const std::string &salt, MarketProtocol protocol)
    {
        validate_order_enums(order);
        if (protocol == MarketProtocol::V2 && !is_v2_position_id(order.token_id))
            throw std::invalid_argument("Protocol V2 orders require a V2 position ID");
        OrderData resolved = order;
        if (resolved.taker.empty())
            resolved.taker = ZERO_ADDRESS;
        if (resolved.expiration.empty())
            resolved.expiration = "0";
        if (resolved.timestamp.empty())
            resolved.timestamp = current_time_millis();
        if (resolved.metadata.empty())
            resolved.metadata = BYTES32_ZERO;
        if (resolved.builder.empty())
            resolved.builder = BYTES32_ZERO;
        if (resolved.signer.empty())
            resolved.signer = resolved.maker;

        auto domain_hash = exchange_domain_hash(exchange_address, protocol);
        auto order_hash = hash_order_v2(resolved, salt);
        std::string signature;

        if (resolved.signature_type == SignatureType::POLY_1271)
        {
            signature = sign_poly_1271(domain_hash, order_hash, resolved.signer);
        }
        else
        {
            if (resolved.signer != address_)
                throw std::runtime_error("signer does not match private key address");
            signature = sign_hash(encode_eip712(domain_hash, order_hash));
        }

        SignedOrder signed_order;
        signed_order.salt = salt;
        signed_order.maker = std::move(resolved.maker);
        signed_order.signer = std::move(resolved.signer);
        signed_order.taker = std::move(resolved.taker);
        signed_order.token_id = std::move(resolved.token_id);
        signed_order.maker_amount = std::move(resolved.maker_amount);
        signed_order.taker_amount = std::move(resolved.taker_amount);
        signed_order.expiration = std::move(resolved.expiration);
        signed_order.nonce = std::move(resolved.nonce);
        signed_order.fee_rate_bps = std::move(resolved.fee_rate_bps);
        signed_order.side = static_cast<int>(resolved.side);
        signed_order.signature_type = static_cast<int>(resolved.signature_type);
        signed_order.timestamp = std::move(resolved.timestamp);
        signed_order.metadata = std::move(resolved.metadata);
        signed_order.builder = std::move(resolved.builder);
        signed_order.signature = std::move(signature);
        return signed_order;
    }

    std::string OrderSigner::sign_poly_1271(const std::array<uint8_t, 32> &domain_hash,
                                            const std::array<uint8_t, 32> &order_hash,
                                            const std::string &verifying_contract)
    {
        static const auto solady_type_hash =
            keccak256("TypedDataSign(Order contents,string name,string version,uint256 chainId,"
                      "address verifyingContract,bytes32 salt)" +
                      V2_ORDER_TYPE);
        static const auto name_hash = keccak256("DepositWallet");
        static const auto version_hash = keccak256("1");
        // ERC-7739 suffix: the hex-encoded type string and its uint16 length.
        static const auto type_suffix = []
        {
            std::ostringstream len_hex;
            len_hex << std::hex << std::setfill('0') << std::setw(4) << V2_ORDER_TYPE.size();
            return string_to_hex_no_prefix(V2_ORDER_TYPE) + len_hex.str();
        }();

        std::vector<uint8_t> encoded;
        encoded.reserve(32 * 7);
        encoded.insert(encoded.end(), solady_type_hash.begin(), solady_type_hash.end());
        encoded.insert(encoded.end(), order_hash.begin(), order_hash.end());
        encoded.insert(encoded.end(), name_hash.begin(), name_hash.end());
        encoded.insert(encoded.end(), version_hash.begin(), version_hash.end());

        Word chain_id_enc;
        Word verifying_contract_enc;
        Word salt_enc{};
        write_uint256(std::to_string(chain_id_), chain_id_enc.data());
        write_address(verifying_contract, verifying_contract_enc.data());
        encoded.insert(encoded.end(), chain_id_enc.begin(), chain_id_enc.end());
        encoded.insert(encoded.end(), verifying_contract_enc.begin(), verifying_contract_enc.end());
        encoded.insert(encoded.end(), salt_enc.begin(), salt_enc.end());

        auto solady_struct_hash = keccak256(encoded);
        auto inner_signature = sign_hash(encode_eip712(domain_hash, solady_struct_hash));

        return "0x" + strip_0x(inner_signature) + strip_0x(to_hex(domain_hash)) +
               strip_0x(to_hex(order_hash)) + type_suffix;
    }
}

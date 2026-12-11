// Direct serialization of POST /order and /orders bodies. Produces the same
// bytes as nlohmann::json::dump() of order_payload_json (sorted keys, same
// escaping) without building a DOM per order.

#include "json_scan.hpp"
#include "order_execution.hpp"

#include <charconv>
#include <string>
#include <string_view>

namespace polymarket::detail
{
    namespace
    {
        void append_json_string(std::string &output, std::string_view text)
        {
            static constexpr char hex[] = "0123456789abcdef";
            output.push_back('"');
            const auto *bytes = reinterpret_cast<const unsigned char *>(text.data());
            const auto *end = bytes + text.size();
            while (bytes != end)
            {
                // Copy runs of printable ASCII that need no escaping at once.
                const auto *run = bytes;
                while (run != end && *run >= 0x20 && *run < 0x80 && *run != '"' && *run != '\\')
                    ++run;
                if (run != bytes)
                {
                    output.append(reinterpret_cast<const char *>(bytes),
                                  static_cast<std::size_t>(run - bytes));
                    bytes = run;
                    continue;
                }
                const unsigned char character = *bytes;
                if (character >= 0x80)
                {
                    const auto length = json_scan::utf8_sequence_length(bytes, end);
                    output.append(reinterpret_cast<const char *>(bytes), length);
                    bytes += length;
                    continue;
                }
                ++bytes;
                switch (character)
                {
                case '"':
                    output += "\\\"";
                    break;
                case '\\':
                    output += "\\\\";
                    break;
                case '\b':
                    output += "\\b";
                    break;
                case '\f':
                    output += "\\f";
                    break;
                case '\n':
                    output += "\\n";
                    break;
                case '\r':
                    output += "\\r";
                    break;
                case '\t':
                    output += "\\t";
                    break;
                default:
                    if (character < 0x20)
                    {
                        output += "\\u00";
                        output.push_back(hex[character >> 4]);
                        output.push_back(hex[character & 0x0f]);
                    }
                    else
                    {
                        output.push_back(static_cast<char>(character));
                    }
                }
            }
            output.push_back('"');
        }

        template <typename Integer> void append_integer(std::string &output, Integer value)
        {
            char digits[24];
            const auto result = std::to_chars(digits, digits + sizeof(digits), value);
            output.append(digits, result.ptr);
        }

        void append_member(std::string &output, std::string_view key, std::string_view value)
        {
            output.push_back('"');
            output.append(key);
            output += "\":";
            append_json_string(output, value);
        }

        void append_order_payload(std::string &output, const SignedOrder &order,
                                  const std::string &owner, const std::string &order_type,
                                  bool post_only, bool defer_exec)
        {
            // Same salt conversion as signed_order_json.
            const long long salt = std::stoll(order.salt);
            output +=
                defer_exec ? R"({"deferExec":true,"order":{)" : R"({"deferExec":false,"order":{)";
            append_member(output, "builder", order.builder);
            output.push_back(',');
            append_member(output, "expiration", order.expiration);
            output.push_back(',');
            append_member(output, "maker", order.maker);
            output.push_back(',');
            append_member(output, "makerAmount", order.maker_amount);
            output.push_back(',');
            append_member(output, "metadata", order.metadata);
            output += R"(,"salt":)";
            append_integer(output, salt);
            output += order.side == 0 ? R"(,"side":"BUY",)" : R"(,"side":"SELL",)";
            append_member(output, "signature", order.signature);
            output += R"(,"signatureType":)";
            append_integer(output, order.signature_type);
            output.push_back(',');
            append_member(output, "signer", order.signer);
            output.push_back(',');
            append_member(output, "takerAmount", order.taker_amount);
            output.push_back(',');
            append_member(output, "timestamp", order.timestamp);
            output.push_back(',');
            append_member(output, "tokenId", order.token_id);
            output += "},";
            append_member(output, "orderType", order_type);
            output.push_back(',');
            append_member(output, "owner", owner);
            output += post_only ? R"(,"postOnly":true})" : R"(,"postOnly":false})";
        }
    } // namespace

    std::string order_payload_body(const SignedOrder &order, const std::string &owner,
                                   const std::string &order_type, bool post_only, bool defer_exec)
    {
        std::string output;
        output.reserve(768);
        append_order_payload(output, order, owner, order_type, post_only, defer_exec);
        return output;
    }

    std::string
    batch_order_payload_body(const BatchOrderEntry *orders, std::size_t count,
                             const std::string &owner,
                             const std::function<std::string(OrderType)> &order_type_to_string)
    {
        std::string output;
        output.reserve(2 + count * 769);
        output.push_back('[');
        for (std::size_t index = 0; index < count; ++index)
        {
            if (index != 0) output.push_back(',');
            append_order_payload(output, orders[index].order, owner,
                                 order_type_to_string(orders[index].order_type), false, false);
        }
        output.push_back(']');
        return output;
    }

    std::string
    batch_order_payload_body(const std::vector<BatchOrderEntry> &orders, const std::string &owner,
                             const std::function<std::string(OrderType)> &order_type_to_string)
    {
        return batch_order_payload_body(orders.data(), orders.size(), owner, order_type_to_string);
    }
} // namespace polymarket::detail

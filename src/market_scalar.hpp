#pragma once

// Scalar capture and numeric conversion shared by the market-channel frame
// parser and the typed market event parser.

#include "json_scan.hpp"

#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>

namespace polymarket::detail::market_scalar
{
    // A member captured during the scan and interpreted once the enclosing
    // object is complete, so member order does not matter.
    struct Scalar
    {
        enum class Kind : unsigned char
        {
            Missing,
            String,
            Number,
            Other
        };
        Kind kind{Kind::Missing};
        json_scan::String text;
    };

    inline void read_once(Scalar &slot, json_scan::Cursor &cursor)
    {
        if (slot.kind != Scalar::Kind::Missing)
            throw std::invalid_argument("market message repeats a field");
        const char next = cursor.peek();
        if (next == '"')
        {
            slot.kind = Scalar::Kind::String;
            slot.text = cursor.string();
        }
        else if (next == '-' || (next >= '0' && next <= '9'))
        {
            slot.kind = Scalar::Kind::Number;
            slot.text = {cursor.number(), false};
        }
        else
        {
            cursor.skip();
            slot.kind = Scalar::Kind::Other;
        }
    }

    // Plain decimals ("0.48", "1250.5") with a mantissa of at most 2^53 and
    // at most 22 fraction digits: mantissa / 10^k is then one correctly
    // rounded IEEE division of exact operands, so the result is bit-identical
    // to strtod. Anything else returns false.
    inline bool fast_decimal(std::string_view text, double &number)
    {
        static constexpr double powers[] = {1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,
                                            1e8,  1e9,  1e10, 1e11, 1e12, 1e13, 1e14, 1e15,
                                            1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
        std::size_t index = 0;
        const bool negative = !text.empty() && text[0] == '-';
        if (negative) ++index;
        uint64_t mantissa = 0;
        int digits = 0;
        int fraction_digits = 0;
        bool fraction = false;
        for (; index < text.size(); ++index)
        {
            const char character = text[index];
            if (character >= '0' && character <= '9')
            {
                if (++digits > 19) return false;
                mantissa = mantissa * 10 + static_cast<uint64_t>(character - '0');
                if (fraction) ++fraction_digits;
            }
            else if (character == '.' && !fraction && digits > 0)
            {
                fraction = true;
            }
            else
            {
                return false;
            }
        }
        if (digits == 0 || (fraction && fraction_digits == 0) || mantissa > (uint64_t{1} << 53) ||
            fraction_digits > 22)
            return false;
        const double value = static_cast<double>(mantissa) / powers[fraction_digits];
        number = negative ? -value : value;
        return true;
    }

    inline double to_number(const Scalar &value)
    {
        if (value.kind == Scalar::Kind::Missing)
            throw std::invalid_argument("orderbook level requires price and size");
        if (value.kind == Scalar::Kind::Other)
            throw std::invalid_argument("orderbook number must be a string or number");
        std::string decoded;
        const char *begin = value.text.raw.data();
        std::size_t size = value.text.raw.size();
        if (value.text.escaped)
        {
            decoded = json_scan::decode(value.text);
            begin = decoded.c_str();
            size = decoded.size();
        }
        double number = 0.0;
        if (fast_decimal({begin, size}, number)) return number;
        // A raw token is followed by its closing quote or a JSON delimiter,
        // so strtod stops inside the frame buffer.
        char *end = nullptr;
        errno = 0;
        number = std::strtod(begin, &end);
        if (end == begin) throw std::invalid_argument("orderbook number is not numeric");
        if (errno == ERANGE) throw std::out_of_range("orderbook number is out of range");
        if (end != begin + size) throw std::invalid_argument("orderbook number has trailing data");
        if (!std::isfinite(number)) throw std::invalid_argument("orderbook number must be finite");
        return number;
    }
} // namespace polymarket::detail::market_scalar

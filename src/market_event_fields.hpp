#pragma once

// Field readers shared by the typed market event parsers. Each takes the
// event type name so errors say which event was malformed.

#include "polymarket/market_events.hpp"
#include "json_scan.hpp"
#include "market_scalar.hpp"

#include <charconv>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace polymarket::detail::market_event_fields
{
    using json_scan::Cursor;
    using market_scalar::read_once;
    using market_scalar::Scalar;

    [[noreturn]] inline void reject(const char *type, const char *reason)
    {
        throw std::invalid_argument(std::string(type) + ' ' + reason);
    }

    inline std::string text(const Scalar &value)
    {
        std::string scratch;
        return std::string(json_scan::text_of(value.text, scratch));
    }

    inline std::string required_text(const Scalar &value, const char *type, const char *reason)
    {
        if (value.kind != Scalar::Kind::String) reject(type, reason);
        return text(value);
    }

    inline std::string required_id(const Scalar &value, const char *type, const char *reason)
    {
        auto id = required_text(value, type, reason);
        if (id.empty()) reject(type, reason);
        return id;
    }

    // Optional members may be absent or null.
    inline void read_optional_text(Cursor &cursor, std::string &output, bool &seen,
                                   const char *type, const char *reason)
    {
        if (seen) reject(type, "repeats a field");
        seen = true;
        if (cursor.peek() == 'n') return cursor.skip();
        if (cursor.peek() != '"') reject(type, reason);
        std::string scratch;
        output = std::string(json_scan::text_of(cursor.string(), scratch));
    }

    inline void read_text_array(Cursor &cursor, std::vector<std::string> &output, bool &seen,
                                bool optional, const char *type, const char *reason)
    {
        if (seen) reject(type, "repeats a field");
        seen = true;
        if (optional && cursor.peek() == 'n') return cursor.skip();
        if (cursor.peek() != '[') reject(type, reason);
        json_scan::array(cursor,
                         [&](Cursor &element)
                         {
                             if (element.peek() != '"') reject(type, reason);
                             std::string scratch;
                             output.emplace_back(json_scan::text_of(element.string(), scratch));
                         });
    }

    inline void read_group(Cursor &cursor, std::optional<MarketEventGroup> &output,
                           const char *type)
    {
        if (output) reject(type, "repeats a field");
        if (cursor.peek() == 'n') return cursor.skip();
        if (cursor.peek() != '{') reject(type, "event_message must be an object");
        MarketEventGroup group;
        bool id = false, ticker = false, slug = false, title = false, description = false;
        constexpr const char *invalid = "event_message fields must be strings";
        json_scan::object(cursor,
                          [&](const json_scan::String &key, Cursor &value)
                          {
                              std::string scratch;
                              const auto name = json_scan::text_of(key, scratch);
                              if (name == "id")
                                  read_optional_text(value, group.id, id, type, invalid);
                              else if (name == "ticker")
                                  read_optional_text(value, group.ticker, ticker, type, invalid);
                              else if (name == "slug")
                                  read_optional_text(value, group.slug, slug, type, invalid);
                              else if (name == "title")
                                  read_optional_text(value, group.title, title, type, invalid);
                              else if (name == "description")
                                  read_optional_text(value, group.description, description, type,
                                                     invalid);
                              else
                                  value.skip();
                          });
        output = std::move(group);
    }

    inline uint64_t to_timestamp(const Scalar &value, const char *type)
    {
        if (value.kind != Scalar::Kind::String && value.kind != Scalar::Kind::Number)
            reject(type, "requires a timestamp");
        std::string scratch;
        const auto digits = json_scan::text_of(value.text, scratch);
        uint64_t result = 0;
        const auto [end, error] =
            std::from_chars(digits.data(), digits.data() + digits.size(), result);
        if (digits.empty() || error != std::errc{} || end != digits.data() + digits.size())
            reject(type, "timestamp must be a non-negative integer");
        return result;
    }

    // Prices are probabilities: (0, 1) for trades, [0, 1] for the top of
    // book, where 0 and 1 stand for an empty side.
    inline double to_price(const Scalar &value, bool closed, const char *type, const char *reason)
    {
        if (value.kind == Scalar::Kind::Missing) reject(type, reason);
        const double price = market_scalar::to_number(value);
        if (closed ? (price < 0.0 || price > 1.0) : (price <= 0.0 || price >= 1.0))
            reject(type, reason);
        return price;
    }

    inline void expect_type(const Scalar &event_type, const char *type)
    {
        if (event_type.kind != Scalar::Kind::String || text(event_type) != type)
            reject(type, "has a different event_type");
    }

    template <typename Member> void scan(std::string_view json, const char *type, Member &&member)
    {
        Cursor cursor(json.data(), json.data() + json.size());
        if (cursor.peek() != '{') reject(type, "must be an object");
        json_scan::object(cursor,
                          [&](const json_scan::String &key, Cursor &value)
                          {
                              std::string scratch;
                              member(json_scan::text_of(key, scratch), value);
                          });
        if (!cursor.at_end()) reject(type, "has trailing data");
    }
} // namespace polymarket::detail::market_event_fields

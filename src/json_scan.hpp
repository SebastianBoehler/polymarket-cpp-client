#pragma once

// Strict, allocation-free JSON scanner for hot-path wire formats.
//
// The cursor validates RFC 8259 syntax (including UTF-8 and escapes) while the
// caller reads only the members it needs, so a frame is scanned once without
// building a DOM. Every syntax error throws std::invalid_argument.

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>

namespace polymarket::detail::json_scan
{
    [[noreturn]] inline void fail(const char *reason)
    {
        throw std::invalid_argument(std::string("invalid JSON: ") + reason);
    }

    // Length of the well-formed UTF-8 sequence at `text` (lead byte >= 0x80),
    // following Unicode Table 3-7.
    inline std::size_t utf8_sequence_length(const unsigned char *text, const unsigned char *end)
    {
        const unsigned char lead = *text;
        std::size_t length = 0;
        unsigned char low = 0x80;
        unsigned char high = 0xBF;
        if (lead >= 0xC2 && lead <= 0xDF)
            length = 2;
        else if (lead == 0xE0)
            length = 3, low = 0xA0;
        else if ((lead >= 0xE1 && lead <= 0xEC) || lead == 0xEE || lead == 0xEF)
            length = 3;
        else if (lead == 0xED)
            length = 3, high = 0x9F;
        else if (lead == 0xF0)
            length = 4, low = 0x90;
        else if (lead >= 0xF1 && lead <= 0xF3)
            length = 4;
        else if (lead == 0xF4)
            length = 4, high = 0x8F;
        else
            fail("invalid UTF-8");
        if (static_cast<std::size_t>(end - text) < length) fail("truncated UTF-8");
        if (text[1] < low || text[1] > high) fail("invalid UTF-8");
        for (std::size_t index = 2; index < length; ++index)
        {
            if (text[index] < 0x80 || text[index] > 0xBF) fail("invalid UTF-8");
        }
        return length;
    }

    struct String
    {
        std::string_view raw; // between the quotes, escapes not decoded
        bool escaped{false};
    };

    std::string decode(const String &text);

    // Decoded text of `text`; borrows `raw` unless it contains escapes.
    inline std::string_view text_of(const String &text, std::string &scratch)
    {
        if (!text.escaped) return text.raw;
        scratch = decode(text);
        return scratch;
    }

    class Cursor
    {
      public:
        Cursor(const char *begin, const char *end)
            : at_(reinterpret_cast<const unsigned char *>(begin)),
              end_(reinterpret_cast<const unsigned char *>(end))
        {
        }

        const char *position() const { return reinterpret_cast<const char *>(at_); }

        // Next significant character, or '\0' at the end of input.
        char peek()
        {
            while (at_ != end_ && (*at_ == ' ' || *at_ == '\n' || *at_ == '\r' || *at_ == '\t'))
                ++at_;
            return at_ == end_ ? '\0' : static_cast<char>(*at_);
        }

        void expect(char expected)
        {
            if (peek() != expected) fail("unexpected character");
            ++at_;
        }

        bool consume(char expected)
        {
            if (peek() != expected) return false;
            ++at_;
            return true;
        }

        String string()
        {
            expect('"');
            const auto *start = at_;
            bool escaped = false;
            while (true)
            {
                skip_plain_words();
                if (at_ == end_) fail("unterminated string");
                const unsigned char character = *at_;
                if (character == '"') break;
                if (character == '\\')
                {
                    escaped = true;
                    escape();
                }
                else if (character < 0x20)
                {
                    fail("control character in string");
                }
                else if (character < 0x80)
                {
                    ++at_;
                }
                else
                {
                    at_ += utf8_sequence_length(at_, end_);
                }
            }
            const std::string_view raw(reinterpret_cast<const char *>(start),
                                       static_cast<std::size_t>(at_ - start));
            ++at_;
            return {raw, escaped};
        }

        std::string_view number()
        {
            peek();
            const auto *start = at_;
            if (at_ != end_ && *at_ == '-') ++at_;
            if (at_ == end_) fail("invalid number");
            if (*at_ == '0')
                ++at_;
            else if (*at_ >= '1' && *at_ <= '9')
                digits();
            else
                fail("invalid number");
            if (at_ != end_ && *at_ == '.')
            {
                ++at_;
                if (!digits()) fail("invalid number fraction");
            }
            if (at_ != end_ && (*at_ == 'e' || *at_ == 'E'))
            {
                ++at_;
                if (at_ != end_ && (*at_ == '+' || *at_ == '-')) ++at_;
                if (!digits()) fail("invalid number exponent");
            }
            return {reinterpret_cast<const char *>(start), static_cast<std::size_t>(at_ - start)};
        }

        // Skips and validates any value.
        void skip(int depth = 0)
        {
            if (depth > max_depth) fail("nesting too deep");
            switch (peek())
            {
            case '"':
                string();
                return;
            case '{':
                ++at_;
                if (consume('}')) return;
                do
                {
                    string();
                    expect(':');
                    skip(depth + 1);
                } while (consume(','));
                expect('}');
                return;
            case '[':
                ++at_;
                if (consume(']')) return;
                do
                {
                    skip(depth + 1);
                } while (consume(','));
                expect(']');
                return;
            case 't':
                return literal("true");
            case 'f':
                return literal("false");
            case 'n':
                return literal("null");
            default:
                number();
            }
        }

        bool at_end() { return peek() == '\0' && at_ == end_; }

      private:
        static constexpr int max_depth = 256;

        // Skips printable ASCII without '"' or '\\' a word at a time.
        void skip_plain_words()
        {
            constexpr uint64_t ones = 0x0101010101010101ULL;
            constexpr uint64_t highs = 0x8080808080808080ULL;
            while (end_ - at_ >= 8)
            {
                uint64_t word;
                std::memcpy(&word, at_, sizeof(word));
                const uint64_t quote = word ^ (ones * '"');
                const uint64_t backslash = word ^ (ones * '\\');
                // Exact "any byte" tests: < 0x20, == '"', == '\\', >= 0x80.
                const uint64_t special =
                    (((word - ones * 0x20) & ~word) | ((quote - ones) & ~quote) |
                     ((backslash - ones) & ~backslash) | word) &
                    highs;
                if (special != 0)
                {
                    // Borrows only reach later bytes, so the lowest flagged
                    // byte is the first special one.
                    if constexpr (std::endian::native == std::endian::little)
                        at_ += std::countr_zero(special) >> 3;
                    return;
                }
                at_ += 8;
            }
        }

        bool digits()
        {
            const auto *start = at_;
            while (at_ != end_ && *at_ >= '0' && *at_ <= '9')
                ++at_;
            return at_ != start;
        }

        void literal(std::string_view word)
        {
            if (static_cast<std::size_t>(end_ - at_) < word.size() ||
                std::string_view(reinterpret_cast<const char *>(at_), word.size()) != word)
                fail("invalid literal");
            at_ += word.size();
        }

        unsigned hex4()
        {
            if (end_ - at_ < 4) fail("truncated unicode escape");
            unsigned value = 0;
            for (int index = 0; index < 4; ++index, ++at_)
            {
                const unsigned char digit = *at_;
                value <<= 4;
                if (digit >= '0' && digit <= '9')
                    value |= digit - '0';
                else if (digit >= 'a' && digit <= 'f')
                    value |= digit - 'a' + 10;
                else if (digit >= 'A' && digit <= 'F')
                    value |= digit - 'A' + 10;
                else
                    fail("invalid unicode escape");
            }
            return value;
        }

        // Validates the escape at `at_` (a backslash) and moves past it.
        void escape()
        {
            ++at_;
            if (at_ == end_) fail("unterminated escape");
            switch (*at_++)
            {
            case '"':
            case '\\':
            case '/':
            case 'b':
            case 'f':
            case 'n':
            case 'r':
            case 't':
                return;
            case 'u':
                break;
            default:
                fail("invalid escape");
            }
            const unsigned unit = hex4();
            if (unit >= 0xDC00 && unit <= 0xDFFF) fail("unpaired low surrogate");
            if (unit < 0xD800 || unit > 0xDBFF) return;
            if (end_ - at_ < 2 || at_[0] != '\\' || at_[1] != 'u') fail("unpaired high surrogate");
            at_ += 2;
            const unsigned low = hex4();
            if (low < 0xDC00 || low > 0xDFFF) fail("unpaired high surrogate");
        }

        const unsigned char *at_;
        const unsigned char *end_;
    };

    // Calls member(key, cursor) for each member; member must consume the value.
    template <typename Member> void object(Cursor &cursor, Member &&member)
    {
        cursor.expect('{');
        if (cursor.consume('}')) return;
        do
        {
            const auto key = cursor.string();
            cursor.expect(':');
            member(key, cursor);
        } while (cursor.consume(','));
        cursor.expect('}');
    }

    // Calls element(cursor) for each element; element must consume the value.
    template <typename Element> void array(Cursor &cursor, Element &&element)
    {
        cursor.expect('[');
        if (cursor.consume(']')) return;
        do
        {
            element(cursor);
        } while (cursor.consume(','));
        cursor.expect(']');
    }
} // namespace polymarket::detail::json_scan

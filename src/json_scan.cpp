#include "json_scan.hpp"

namespace polymarket::detail::json_scan
{
    namespace
    {
        unsigned hex_value(const char *digits)
        {
            unsigned value = 0;
            for (int index = 0; index < 4; ++index)
            {
                const char digit = digits[index];
                value <<= 4;
                if (digit >= '0' && digit <= '9')
                    value |= static_cast<unsigned>(digit - '0');
                else if (digit >= 'a' && digit <= 'f')
                    value |= static_cast<unsigned>(digit - 'a' + 10);
                else
                    value |= static_cast<unsigned>(digit - 'A' + 10);
            }
            return value;
        }

        void append_utf8(std::string &output, unsigned code_point)
        {
            if (code_point < 0x80)
            {
                output.push_back(static_cast<char>(code_point));
            }
            else if (code_point < 0x800)
            {
                output.push_back(static_cast<char>(0xC0 | (code_point >> 6)));
                output.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
            }
            else if (code_point < 0x10000)
            {
                output.push_back(static_cast<char>(0xE0 | (code_point >> 12)));
                output.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3F)));
                output.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
            }
            else
            {
                output.push_back(static_cast<char>(0xF0 | (code_point >> 18)));
                output.push_back(static_cast<char>(0x80 | ((code_point >> 12) & 0x3F)));
                output.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3F)));
                output.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
            }
        }
    } // namespace

    // `text` was validated by Cursor::string, so escapes are well formed.
    std::string decode(const String &text)
    {
        std::string output;
        output.reserve(text.raw.size());
        const auto &raw = text.raw;
        for (std::size_t index = 0; index < raw.size(); ++index)
        {
            const char character = raw[index];
            if (character != '\\')
            {
                output.push_back(character);
                continue;
            }
            const char kind = raw[++index];
            switch (kind)
            {
            case 'b':
                output.push_back('\b');
                break;
            case 'f':
                output.push_back('\f');
                break;
            case 'n':
                output.push_back('\n');
                break;
            case 'r':
                output.push_back('\r');
                break;
            case 't':
                output.push_back('\t');
                break;
            case 'u':
            {
                unsigned code_point = hex_value(raw.data() + index + 1);
                index += 4;
                if (code_point >= 0xD800 && code_point <= 0xDBFF)
                {
                    const unsigned low = hex_value(raw.data() + index + 3);
                    index += 6;
                    code_point = 0x10000 + ((code_point - 0xD800) << 10) + (low - 0xDC00);
                }
                append_utf8(output, code_point);
                break;
            }
            default:
                output.push_back(kind);
                break; // '"', '\\', '/'
            }
        }
        return output;
    }
} // namespace polymarket::detail::json_scan

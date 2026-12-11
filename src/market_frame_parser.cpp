// Market-channel frame parser. Scans each frame once with json_scan instead
// of building a DOM, writing levels straight into the returned events.

#include "json_scan.hpp"
#include "websocket_resilience.hpp"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <stdexcept>

namespace polymarket::detail
{
    namespace
    {
        using json_scan::Cursor;
        using json_scan::text_of;

        // A member captured during the scan and interpreted once the
        // enclosing object is complete, so member order does not matter.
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

        void read_once(Scalar &slot, Cursor &cursor)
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

        // Plain decimals ("0.48", "1250.5") with a mantissa of at most 2^53
        // and at most 22 fraction digits: mantissa / 10^k is then one
        // correctly rounded IEEE division of exact operands, so the result is
        // bit-identical to strtod. Anything else returns false.
        bool fast_decimal(std::string_view text, double &number)
        {
            static constexpr double powers[] = {
                1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
                1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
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
            if (digits == 0 || (fraction && fraction_digits == 0) ||
                mantissa > (uint64_t{1} << 53) || fraction_digits > 22)
                return false;
            const double value = static_cast<double>(mantissa) / powers[fraction_digits];
            number = negative ? -value : value;
            return true;
        }

        double to_number(const Scalar &value)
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
            // A raw token is followed by its closing quote or a JSON
            // delimiter, so strtod stops inside the frame buffer.
            char *end = nullptr;
            errno = 0;
            number = std::strtod(begin, &end);
            if (end == begin) throw std::invalid_argument("orderbook number is not numeric");
            if (errno == ERANGE) throw std::out_of_range("orderbook number is out of range");
            if (end != begin + size) throw std::invalid_argument("orderbook number has trailing data");
            if (!std::isfinite(number)) throw std::invalid_argument("orderbook number must be finite");
            return number;
        }

        PriceLevel to_level(const Scalar &price, const Scalar &size)
        {
            const PriceLevel level{to_number(price), to_number(size)};
            if (level.price <= 0.0 || level.price >= 1.0 || level.size < 0.0)
                throw std::invalid_argument("orderbook level is outside the market range");
            return level;
        }

        uint64_t epoch_id(std::string_view epoch)
        {
            uint64_t hash = 14695981039346656037ULL; // FNV-1a
            for (const char character : epoch)
            {
                hash ^= static_cast<unsigned char>(character);
                hash *= 1099511628211ULL;
            }
            return hash;
        }

        // Messages without an epoch (or with "") are unsequenced.
        StreamSequence to_sequence(const Scalar &epoch, const Scalar &seq)
        {
            if (epoch.kind == Scalar::Kind::Missing) return {};
            if (epoch.kind != Scalar::Kind::String)
                throw std::invalid_argument("market epoch must be a string");
            std::string epoch_scratch;
            const auto epoch_text = text_of(epoch.text, epoch_scratch);
            if (epoch_text.empty()) return {};
            if (seq.kind != Scalar::Kind::Number && seq.kind != Scalar::Kind::String)
                throw std::invalid_argument("sequenced market data requires seq");
            std::string seq_scratch;
            const auto digits = text_of(seq.text, seq_scratch);
            uint64_t value = 0;
            const auto [end, error] =
                std::from_chars(digits.data(), digits.data() + digits.size(), value);
            if (digits.empty() || error != std::errc{} || end != digits.data() + digits.size())
                throw std::invalid_argument("market seq must be a non-negative integer");
            return {true, epoch_id(epoch_text), value};
        }

        void read_side(Cursor &cursor, std::vector<PriceLevel> &output, bool bids)
        {
            if (cursor.peek() != '[')
                throw std::invalid_argument("book snapshot requires bids and asks arrays");
            output.clear();
            output.reserve(32);
            json_scan::array(cursor, [&output](Cursor &element)
            {
                if (element.peek() != '{')
                    throw std::invalid_argument("orderbook level must be an object");
                Scalar price;
                Scalar size;
                json_scan::object(element, [&](const json_scan::String &key, Cursor &value)
                {
                    std::string scratch;
                    const auto name = text_of(key, scratch);
                    if (name == "price") read_once(price, value);
                    else if (name == "size") read_once(size, value);
                    else value.skip();
                });
                output.push_back(to_level(price, size));
            });
            // Emit book order (bids descending, asks ascending) so applying
            // the snapshot needs no second sort.
            const auto ordered = [bids](const PriceLevel &left, const PriceLevel &right)
            { return bids ? left.price > right.price : left.price < right.price; };
            if (!std::is_sorted(output.begin(), output.end(), ordered))
                std::sort(output.begin(), output.end(), ordered);
            if (std::adjacent_find(output.begin(), output.end(),
                                   [](const PriceLevel &left, const PriceLevel &right)
                                   { return left.price == right.price; }) != output.end())
                throw std::invalid_argument("book snapshot contains a duplicate price");
        }

        MarketBookEvent &delta_event(std::vector<MarketBookEvent> &events,
                                     std::string_view asset_id)
        {
            const auto found = std::find_if(events.begin(), events.end(),
                                            [asset_id](const MarketBookEvent &event)
                                            { return !event.snapshot && event.asset_id == asset_id; });
            if (found != events.end()) return *found;
            events.push_back({std::string(asset_id)});
            return events.back();
        }

        void read_price_changes(Cursor &cursor, std::vector<MarketBookEvent> &events)
        {
            const char next = cursor.peek();
            if (next == 'n')
            {
                cursor.skip(); // null carries no changes
                return;
            }
            if (next != '[') throw std::invalid_argument("price_changes must be an array");
            json_scan::array(cursor, [&events](Cursor &element)
            {
                if (element.peek() != '{')
                    throw std::invalid_argument("price change must be an object");
                Scalar asset, side, price, size, epoch, seq;
                json_scan::object(element, [&](const json_scan::String &key, Cursor &value)
                {
                    std::string scratch;
                    const auto name = text_of(key, scratch);
                    if (name == "asset_id") read_once(asset, value);
                    else if (name == "side") read_once(side, value);
                    else if (name == "price") read_once(price, value);
                    else if (name == "size") read_once(size, value);
                    else if (name == "epoch") read_once(epoch, value);
                    else if (name == "seq") read_once(seq, value);
                    else value.skip();
                });
                if (asset.kind == Scalar::Kind::Missing) return;
                if (asset.kind != Scalar::Kind::String)
                    throw std::invalid_argument("price change asset_id must be a string");
                std::string asset_scratch;
                const auto asset_id = text_of(asset.text, asset_scratch);
                if (asset_id.empty()) return;
                std::string side_scratch;
                const auto side_text = side.kind == Scalar::Kind::String
                                           ? text_of(side.text, side_scratch)
                                           : std::string_view{};
                const bool buy = side_text == "BUY";
                if (!buy && side_text != "SELL")
                    throw std::invalid_argument("price change side must be BUY or SELL");
                const auto level = to_level(price, size);
                const auto sequence = to_sequence(epoch, seq);
                delta_event(events, asset_id).changes.push_back({buy, level, sequence});
            });
        }

        // Parses a member whose meaning depends on event_type, which may come
        // later in the object. A content error is kept and raised only if the
        // event type turns out to need the member; syntax errors propagate.
        template <typename Parse>
        void read_deferred(Cursor &cursor, bool wanted, std::exception_ptr &error, Parse &&parse)
        {
            if (!wanted)
            {
                cursor.skip();
                return;
            }
            Cursor probe = cursor;
            try
            {
                parse(probe);
                cursor = probe;
            }
            catch (const std::logic_error &)
            {
                error = std::current_exception();
                cursor.skip();
            }
        }

        void read_item(Cursor &cursor, std::vector<MarketBookEvent> &events)
        {
            if (cursor.peek() != '{')
                throw std::invalid_argument("market message must be an object");
            Scalar event_type, asset, epoch, seq;
            std::string type_scratch;
            std::string_view type;
            MarketBookEvent book;
            std::vector<MarketBookEvent> deltas;
            bool has_bids = false, has_asks = false, has_changes = false;
            std::exception_ptr bids_error, asks_error, changes_error;
            const auto wants = [&event_type, &type](std::string_view expected)
            { return event_type.kind == Scalar::Kind::Missing || type == expected; };

            json_scan::object(cursor, [&](const json_scan::String &key, Cursor &value)
            {
                std::string scratch;
                const auto name = text_of(key, scratch);
                if (name == "event_type")
                {
                    read_once(event_type, value);
                    if (event_type.kind != Scalar::Kind::String)
                        throw std::invalid_argument("market event_type must be a string");
                    type = text_of(event_type.text, type_scratch);
                }
                else if (name == "asset_id") read_once(asset, value);
                else if (name == "epoch") read_once(epoch, value);
                else if (name == "seq") read_once(seq, value);
                else if (name == "bids" || name == "asks" || name == "price_changes")
                {
                    const bool bids = name == "bids";
                    const bool changes = name == "price_changes";
                    bool &seen = bids ? has_bids : changes ? has_changes : has_asks;
                    if (seen) throw std::invalid_argument("market message repeats a field");
                    seen = true;
                    auto &error = bids ? bids_error : changes ? changes_error : asks_error;
                    read_deferred(value, wants(changes ? "price_change" : "book"), error,
                                  [&](Cursor &probe)
                                  {
                                      if (changes) read_price_changes(probe, deltas);
                                      else read_side(probe, bids ? book.bids : book.asks, bids);
                                  });
                }
                else value.skip();
            });

            if (type == "book")
            {
                if (asset.kind != Scalar::Kind::String)
                    throw std::invalid_argument("book snapshot requires a string asset_id");
                std::string asset_scratch;
                book.asset_id = text_of(asset.text, asset_scratch);
                if (book.asset_id.empty())
                    throw std::invalid_argument("book snapshot asset_id must not be empty");
                if (!has_bids || !has_asks)
                    throw std::invalid_argument("book snapshot requires bids and asks arrays");
                if (bids_error) std::rethrow_exception(bids_error);
                if (asks_error) std::rethrow_exception(asks_error);
                book.snapshot = true;
                book.sequence = to_sequence(epoch, seq);
                events.push_back(std::move(book));
            }
            else if (type == "price_change" && has_changes)
            {
                if (changes_error) std::rethrow_exception(changes_error);
                for (auto &delta : deltas)
                {
                    const auto found = std::find_if(
                        events.begin(), events.end(), [&delta](const MarketBookEvent &event)
                        { return !event.snapshot && event.asset_id == delta.asset_id; });
                    if (found == events.end()) events.push_back(std::move(delta));
                    else found->changes.insert(found->changes.end(), delta.changes.begin(),
                                               delta.changes.end());
                }
            }
        }
    }

    std::vector<MarketBookEvent> parse_market_book_events(const std::string &message)
    {
        const char *begin = message.data();
        const char *end = begin + message.size();
        if (message.size() >= 3 && message.compare(0, 3, "\xEF\xBB\xBF") == 0) begin += 3;
        Cursor cursor(begin, end);
        std::vector<MarketBookEvent> events;
        if (cursor.peek() == '[')
            json_scan::array(cursor, [&events](Cursor &item) { read_item(item, events); });
        else
            read_item(cursor, events);
        if (!cursor.at_end()) json_scan::fail("trailing data after market message");
        return events;
    }
}

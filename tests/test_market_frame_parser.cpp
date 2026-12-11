// Differential and contract tests for the market-channel frame parser.

#include "market_frame_reference.hpp"
#include "orderbook_stream.hpp"
#include "websocket_resilience.hpp"

#include <cstdint>
#include <iostream>
#include <optional>
#include <random>
#include <string>
#include <vector>

using namespace polymarket;

namespace
{
    int failures = 0;

    void check(bool value, const std::string &name)
    {
        if (!value)
        {
            ++failures;
            std::cerr << "FAIL: " << name << '\n';
        }
    }

    struct Outcome
    {
        std::optional<std::vector<detail::MarketBookEvent>> events;
        std::string error;
    };

    template <typename Parse> Outcome run(Parse parse, const std::string &message)
    {
        try
        {
            return {parse(message), ""};
        }
        catch (const std::exception &error)
        {
            return {std::nullopt, error.what()};
        }
    }

    bool same_levels(const std::vector<PriceLevel> &left, const std::vector<PriceLevel> &right)
    {
        if (left.size() != right.size()) return false;
        for (std::size_t index = 0; index < left.size(); ++index)
        {
            // Bit-identical doubles: the fast decimal path must match strtod.
            if (left[index].price != right[index].price || left[index].size != right[index].size)
                return false;
        }
        return true;
    }

    bool same_events(const std::vector<detail::MarketBookEvent> &left,
                     const std::vector<detail::MarketBookEvent> &right)
    {
        if (left.size() != right.size()) return false;
        for (std::size_t index = 0; index < left.size(); ++index)
        {
            const auto &a = left[index];
            const auto &b = right[index];
            if (a.asset_id != b.asset_id || a.snapshot != b.snapshot ||
                !same_levels(a.bids, b.bids) || !same_levels(a.asks, b.asks) ||
                a.changes.size() != b.changes.size())
                return false;
            for (std::size_t change = 0; change < a.changes.size(); ++change)
            {
                if (a.changes[change].bid != b.changes[change].bid ||
                    !same_levels({a.changes[change].level}, {b.changes[change].level}))
                    return false;
            }
        }
        return true;
    }

    // The scanner is intentionally stricter than the v3.0.0 DOM parser for
    // repeated fields and sequencing fields; it never accepts more.
    bool allowed_divergence(const Outcome &scanner)
    {
        return !scanner.events && (scanner.error.find("repeats a field") != std::string::npos ||
                                   scanner.error.find("epoch") != std::string::npos ||
                                   scanner.error.find("seq") != std::string::npos);
    }

    void compare(const std::string &message, const std::string &label)
    {
        const auto expected = run(detail::reference::parse_market_book_events_reference, message);
        const auto actual = run(detail::parse_market_book_events, message);
        if (expected.events && actual.events)
        {
            check(same_events(*expected.events, *actual.events), label + ": same events");
        }
        else if (expected.events.has_value() != actual.events.has_value() &&
                 !allowed_divergence(actual))
        {
            check(false, label + ": reference " +
                             (expected.events ? "accepted" : "rejected (" + expected.error + ")") +
                             ", scanner " +
                             (actual.events ? "accepted" : "rejected (" + actual.error + ")") +
                             "\n  input: " + message);
        }
    }

    const std::vector<std::string> seeds{
        R"([{"event_type":"book","market":"0x13c6","asset_id":"8378","timestamp":"1782753357257","hash":"0xabc","bids":[{"price":"0.48","size":"100.25"},{"price":"0.47","size":"3"}],"asks":[{"price":"0.52","size":"90.5"},{"price":"0.51","size":"1e2"}]}])",
        R"({"market":"0x311d","price_changes":[{"asset_id":"7604","price":"0.50","size":"150","side":"BUY","hash":"9c83","best_bid":"0.50","best_ask":"0.51","epoch":"019b1a6e-4c2f","seq":42},{"asset_id":"3169","price":"0.50","size":"0","side":"SELL","hash":"3cd5","epoch":"019b1a6e-4c2f","seq":42}],"timestamp":"1797250001450","event_type":"price_change"})",
        R"({"bids":[{"size":"8","price":"0.40"}],"asset_id":"yes","asks":[],"event_type":"book","epoch":"e","seq":"7"})",
        "{\"event_type\":\"price_change\",\"price_changes\":[{\"asset_id\":\"y\\u00e9s\",\"price\":"
        "\"0.4\\u0035\",\"size\":12.5,\"side\":\"S\\u0045LL\"},{\"asset_id\":\"\",\"price\":"
        "\"bad\"},{\"price\":\"bad\"}],\"extra\":{\"nested\":[1,2.5e-3,true,false,null,"
        "\"\\ud83d\\ude00\"]}}",
        " \t\r\n[ {\"event_type\" : \"book\" , \"asset_id\" : \"\xC3\xA9\" , \"bids\" : [ ] , "
        "\"asks\" : [ { \"price\" : 0.25 , \"size\" : 0 } ] } ] ",
        R"({"event_type":"last_trade_price","asset_id":"x","price":"0.5","bids":"ignored"})",
        R"({"event_type":"price_change","price_changes":null})",
        R"([{"event_type":"book","asset_id":"a","bids":[],"asks":[]},{"event_type":"price_change","price_changes":[{"asset_id":"b","price":"0.1","size":"1","side":"BUY"}]}])",
        R"({"event_type":"book","asset_id":"a","bids":[{"price":"0.123456789012345678","size":"0.1"},{"price":"5e-1","size":"00.5"}],"asks":[]})",
    };

    std::string mutate(std::string text, std::mt19937 &random)
    {
        static const std::string alphabet = "\"\\{}[],:0123456789eE+-. ntfu\x80\xC3\xED\xF4\x01";
        const int edits = 1 + static_cast<int>(random() % 3);
        for (int edit = 0; edit < edits && !text.empty(); ++edit)
        {
            const std::size_t at = random() % text.size();
            switch (random() % 4)
            {
            case 0:
                text[at] = alphabet[random() % alphabet.size()];
                break;
            case 1:
                text.insert(at, 1, alphabet[random() % alphabet.size()]);
                break;
            case 2:
                text.erase(at, 1);
                break;
            default:
                text.resize(at);
                break;
            }
        }
        return text;
    }

    detail::MarketBookEvent single(const std::string &message)
    {
        const auto events = detail::parse_market_book_events(message);
        check(events.size() == 1, "exactly one event: " + message);
        return events.empty() ? detail::MarketBookEvent{} : events.front();
    }
} // namespace

int main()
{
    for (std::size_t index = 0; index < seeds.size(); ++index)
    {
        compare(seeds[index], "seed " + std::to_string(index));
        check(run(detail::parse_market_book_events, seeds[index]).events.has_value(),
              "seed " + std::to_string(index) + " parses");
    }

    std::mt19937 random(20261212);
    for (int round = 0; round < 40000 && failures < 10; ++round)
        compare(mutate(seeds[random() % seeds.size()], random),
                "mutation " + std::to_string(round));

    // Field order does not matter: event_type arrives last on the live feed.
    const auto late = detail::parse_market_book_events(seeds[1]);
    check(late.size() == 2 && late[0].asset_id == "7604" && late[1].asset_id == "3169" &&
              late[0].changes.size() == 1,
          "late event_type groups by asset");
    check(late.size() == 2 && late[0].changes[0].sequence.sequenced &&
              late[0].changes[0].sequence.seq == 42 &&
              late[0].changes[0].sequence.epoch == late[1].changes[0].sequence.epoch,
          "price change carries epoch and seq");
    const auto book = single(seeds[2]);
    check(book.snapshot && book.sequence.sequenced && book.sequence.seq == 7,
          "book carries epoch and string seq");
    check(!single(R"({"event_type":"book","asset_id":"a","bids":[],"asks":[],"epoch":"","seq":3})")
               .sequence.sequenced,
          "empty epoch is unsequenced");
    for (const char *invalid :
         {R"({"event_type":"book","asset_id":"a","bids":[],"asks":[],"epoch":"e"})",
          R"({"event_type":"book","asset_id":"a","bids":[],"asks":[],"epoch":"e","seq":-1})",
          R"({"event_type":"book","asset_id":"a","bids":[],"asks":[],"epoch":"e","seq":1.5})",
          R"({"event_type":"book","asset_id":"a","asset_id":"b","bids":[],"asks":[]})",
          R"({"event_type":"book","asset_id":"a","bids":[{"price":true,"size":"1"}],"asks":[]})",
          R"({"event_type":"book","asset_id":"a","bids":[],"asks":[]} x)"})
        check(!run(detail::parse_market_book_events, invalid).events,
              std::string("rejects ") + invalid);

    return failures == 0 ? 0 : 1;
}

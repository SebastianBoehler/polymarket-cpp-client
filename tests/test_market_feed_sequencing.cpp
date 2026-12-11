// Market-feed sequencing rules (docs.polymarket.com/nex/market-feed-sequencing):
// stale snapshots and duplicate deltas are dropped, gaps and epoch changes
// drop the book and request a resync.

#include "orderbook_stream.hpp"
#include "websocket_resilience.hpp"

#include <iostream>
#include <string>
#include <unordered_map>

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

    std::string sequence_fields(const std::string &epoch, int seq)
    {
        return epoch.empty() ? "" : R"(,"epoch":")" + epoch + R"(","seq":)" + std::to_string(seq);
    }

    detail::MarketBookEvent book(const std::string &epoch = "", int seq = 0,
                                 const char *ask = "0.50")
    {
        return detail::parse_market_book_events(
                   R"({"event_type":"book","asset_id":"yes","bids":[{"price":"0.40","size":"5"}],"asks":[{"price":")" +
                   std::string(ask) + R"(","size":"10"}])" + sequence_fields(epoch, seq) + "}")
            .front();
    }

    // One ask change per seq at a unique price, so each applied change is visible.
    detail::MarketBookEvent delta(const std::string &epoch, std::initializer_list<int> seqs)
    {
        std::string changes;
        for (const int seq : seqs)
        {
            if (!changes.empty()) changes += ",";
            changes += R"({"asset_id":"yes","side":"SELL","size":"1","price":"0.)" +
                       std::to_string(300 + seq) + "\"" + sequence_fields(epoch, seq) + "}";
        }
        const auto events = detail::parse_market_book_events(R"({"price_changes":[)" + changes +
                                                             R"(],"event_type":"price_change"})");
        return events.empty() ? detail::MarketBookEvent{"yes"} : events.front();
    }

    using Status = detail::StreamApply;
} // namespace

int main()
{
    std::unordered_map<std::string, Orderbook> books;
    detail::StreamCursors cursors;
    const auto apply = [&](const detail::MarketBookEvent &event)
    { return detail::apply_stream_book_event(books, cursors, event, 1).status; };
    const auto asks = [&] { return books.count("yes") ? books["yes"].asks.size() : 0U; };

    check(apply(delta("", {})) == Status::Ignored, "delta before a book is dropped");
    check(apply(book()) == Status::Applied, "unsequenced snapshot");
    check(apply(delta("", {1})) == Status::Applied && asks() == 2,
          "unsequenced delta applies to an unsequenced cursor");
    check(apply(delta("E", {10})) == Status::Applied && asks() == 3,
          "first sequenced delta adopts the cursor");
    check(apply(delta("E", {11, 12})) == Status::Applied && asks() == 5, "contiguous deltas apply");
    check(apply(delta("E", {12})) == Status::Ignored && asks() == 5, "duplicate seq is dropped");
    check(apply(delta("E", {9})) == Status::Ignored && asks() == 5, "older seq is dropped");
    check(apply(delta("E", {12, 13})) == Status::Applied && asks() == 6,
          "duplicate prefix is skipped and the rest applies");
    check(apply(delta("E", {15})) == Status::Resync, "seq gap requests a resync");
    check(books.count("yes") == 0 && cursors.count("yes") == 0, "resync drops the book and cursor");
    check(apply(delta("E", {16})) == Status::Ignored, "deltas are dropped until the next book");

    check(apply(book("E", 20)) == Status::Applied && asks() == 1,
          "sequenced snapshot resets the book");
    check(apply(book("E", 15, "0.60")) == Status::Ignored && books["yes"].asks[0].price == 0.50,
          "older snapshot of the same epoch is ignored");
    check(apply(book("E", 20, "0.55")) == Status::Applied, "same-seq snapshot replaces the book");
    check(apply(delta("E", {21, 23})) == Status::Resync,
          "gap inside one message requests a resync");

    check(apply(book("E", 30)) == Status::Applied, "snapshot after resync");
    check(apply(book("F", 1)) == Status::Applied, "new epoch snapshot replaces the cursor");
    check(apply(delta("E", {2})) == Status::Resync, "delta from another epoch requests a resync");

    check(apply(book("F", 5)) == Status::Applied, "snapshot after epoch resync");
    check(apply(delta("", {})) == Status::Ignored, "empty delta changes nothing");
    check(apply(delta("", {1})) == Status::Resync,
          "unsequenced delta on a sequenced cursor requests a resync");

    detail::invalidate_stream_books(books, cursors);
    check(books.empty() && cursors.empty(), "reconnect clears books and cursors");
    return failures == 0 ? 0 : 1;
}

// Order-safety heartbeats: POST /v1/heartbeats with a rotating heartbeat ID,
// sent once or from a background loop.

#include "polymarket/clob_client.hpp"
#include "order_heartbeats.hpp"

#include <nlohmann/json.hpp>

#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

using json = nlohmann::json;

namespace polymarket
{
    namespace
    {
        constexpr const char *heartbeats_endpoint = "/v1/heartbeats";

        // An ID mismatch is HTTP 400 {"error_msg":"Invalid Heartbeat ID",
        // "heartbeat_id":"<expected>"}; the expected ID may be empty after a
        // legacy /heartbeats send.
        std::optional<std::string> expected_heartbeat_id(const HttpResponse &response)
        {
            if (response.status_code != 400) return std::nullopt;
            try
            {
                const auto body = json::parse(response.body);
                if (!body.is_object()) return std::nullopt;
                const auto message = body.find("error_msg");
                const auto id = body.find("heartbeat_id");
                if (message == body.end() || id == body.end() || !id->is_string() ||
                    *message != detail::OrderHeartbeats::mismatch_message)
                    return std::nullopt;
                return id->get<std::string>();
            }
            catch (const json::exception &)
            {
                return std::nullopt;
            }
        }

        std::string accepted_heartbeat_id(const std::string &body)
        {
            const auto parsed = json::parse(body);
            if (!parsed.is_object())
                throw std::invalid_argument("heartbeat response must be an object");
            const auto id = parsed.find("heartbeat_id");
            if (id == parsed.end() || !id->is_string() ||
                id->get_ref<const std::string &>().empty())
                throw std::invalid_argument("heartbeat response requires a non-empty heartbeat_id");
            return id->get<std::string>();
        }
    } // namespace

    Result<OrderHeartbeat> ClobClient::send_order_heartbeat()
    {
        if (!order_signer_ || !api_creds_)
            return Result<OrderHeartbeat>::failure(
                make_auth_error("Client not authenticated", heartbeats_endpoint));

        auto &heartbeats = *order_heartbeats_;
        std::lock_guard send_lock(heartbeats.send_mutex);
        const std::string body = json{{"heartbeat_id", heartbeats.heartbeat_id()}}.dump();
        // The dedicated order connection: with reserved order lanes it is
        // otherwise idle, so a heartbeat never holds a lane an order needs.
        const auto response = order_http_.post(heartbeats_endpoint, body,
                                               get_l2_headers("POST", heartbeats_endpoint, body));

        if (!response.ok())
        {
            auto error = make_sdk_error(response, heartbeats_endpoint);
            if (const auto expected = expected_heartbeat_id(response))
            {
                // The next send carries the ID the server now expects.
                heartbeats.set_heartbeat_id(*expected);
                error.message = detail::OrderHeartbeats::mismatch_message;
                error.retryable = true;
            }
            return Result<OrderHeartbeat>::failure(std::move(error));
        }

        OrderHeartbeat heartbeat;
        try
        {
            heartbeat.heartbeat_id = accepted_heartbeat_id(response.body);
        }
        catch (const std::exception &ex)
        {
            // The server may have rotated the ID; the next send then
            // mismatches and learns the expected one.
            return Result<OrderHeartbeat>::failure(
                make_parse_error(ex.what(), heartbeats_endpoint, response.body));
        }
        heartbeats.set_heartbeat_id(heartbeat.heartbeat_id);
        return Result<OrderHeartbeat>::success(std::move(heartbeat));
    }

    std::string ClobClient::order_heartbeat_id() const
    {
        return order_heartbeats_->heartbeat_id();
    }

    bool ClobClient::start_order_heartbeats(std::chrono::milliseconds interval,
                                            std::function<void(const SdkError &)> on_error)
    {
        if (interval <= std::chrono::milliseconds::zero())
            throw std::invalid_argument("order heartbeat interval must be positive");
        if (!is_authenticated()) return false;
        order_heartbeats_->start(
            interval, [this] { return send_order_heartbeat(); }, std::move(on_error));
        return true;
    }

    void ClobClient::stop_order_heartbeats()
    {
        order_heartbeats_->stop();
    }

    bool ClobClient::order_heartbeats_running() const
    {
        return order_heartbeats_->running();
    }
} // namespace polymarket

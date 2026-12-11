// Order-safety heartbeats against a local server: POST /v1/heartbeats with
// L2 auth, heartbeat ID chaining, mismatch recovery, errors, and the loop.

#include "../src/clob_client_test_fixture.hpp"

#include <atomic>
#include <chrono>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace clob_test
{
    namespace
    {
        using namespace std::chrono_literals;

        std::string accepted(const std::string &id)
        {
            return R"({"heartbeat_id":")" + id + R"("})";
        }

        std::string mismatch(const std::string &expected)
        {
            return R"({"error_msg":"Invalid Heartbeat ID","heartbeat_id":")" + expected + R"("})";
        }

        std::string body_for(const std::string &id)
        {
            return R"({"heartbeat_id":")" + id + R"("})";
        }

        template <typename Predicate>
        bool wait_for(Predicate predicate, std::chrono::milliseconds timeout = 3s)
        {
            const auto deadline = std::chrono::steady_clock::now() + timeout;
            while (std::chrono::steady_clock::now() < deadline)
            {
                if (predicate()) return true;
                std::this_thread::sleep_for(5ms);
            }
            return predicate();
        }

        bool test_send_signs_and_chains_ids()
        {
            LocalServer server;
            auto client = authenticated_client(server.url());
            server.enqueue(accepted("hb-1"));
            server.enqueue(accepted("hb-2"));
            const auto first = client.send_order_heartbeat();
            const auto second = client.send_order_heartbeat();
            const auto requests = server.requests();
            const bool shape = requests.size() == 2 && requests[0].method == "POST" &&
                               requests[0].target == "/v1/heartbeats" &&
                               requests[0].body == body_for("") &&
                               requests[1].body == body_for("hb-1");
            return check(first && first.value().heartbeat_id == "hb-1" && second &&
                             second.value().heartbeat_id == "hb-2",
                         "each accepted heartbeat must return its new ID") &&
                   check(shape, "heartbeats must start empty and carry the previous ID") &&
                   check(
                       requests[0].headers.at("poly_api_key") == "test-key" &&
                           requests[0].headers.at("poly_passphrase") == "test-pass" &&
                           !requests[0].headers.at("poly_address").empty() &&
                           requests[0].headers.at("poly_signature") ==
                               expected_signature(requests[0], "/v1/heartbeats",
                                                  requests[0].body) &&
                           requests[1].headers.at("poly_signature") ==
                               expected_signature(requests[1], "/v1/heartbeats", requests[1].body),
                       "heartbeats must sign the exact body with L2 headers") &&
                   check(client.order_heartbeat_id() == "hb-2",
                         "the client must keep the latest ID");
        }

        bool test_mismatch_adopts_expected_id()
        {
            LocalServer server;
            auto client = authenticated_client(server.url());
            server.enqueue(mismatch("expected-1"), 400);
            server.enqueue(accepted("hb-3"));
            const auto rejected = client.send_order_heartbeat();
            const auto adopted = client.order_heartbeat_id();
            const auto retried = client.send_order_heartbeat();
            const auto requests = server.requests();
            return check(!rejected && rejected.error().code == SdkErrorCode::ApiResponse &&
                             rejected.error().http_status == 400 &&
                             rejected.error().message == "Invalid Heartbeat ID" &&
                             rejected.error().retryable,
                         "a mismatch must fail as a retryable Invalid Heartbeat ID") &&
                   check(adopted == "expected-1", "a mismatch must adopt the expected ID") &&
                   check(retried && requests.size() == 2 &&
                             requests[1].body == body_for("expected-1"),
                         "the next send must carry the expected ID");
        }

        bool test_errors_keep_the_chain()
        {
            LocalServer server;
            auto client = authenticated_client(server.url());
            server.enqueue(accepted("hb-1"));
            server.enqueue(R"({"error":"Invalid payload"})", 400);
            server.enqueue(R"({"error":"Invalid API key"})", 401);
            server.enqueue(R"({"error":"slow down","retry_after_seconds":7})", 429);
            server.enqueue(R"({"heartbeat_id":""})");
            (void)client.send_order_heartbeat();
            const auto payload = client.send_order_heartbeat();
            const auto auth = client.send_order_heartbeat();
            const auto limited = client.send_order_heartbeat();
            const auto malformed = client.send_order_heartbeat();

            ClobClient public_client(server.url(), 137);
            const auto unauthenticated = public_client.send_order_heartbeat();
            return check(!payload && payload.error().message == "Invalid payload" &&
                             !payload.error().retryable,
                         "a plain 400 must not be treated as a mismatch") &&
                   check(!auth && auth.error().code == SdkErrorCode::Auth,
                         "a 401 must fail with Auth") &&
                   check(!limited && limited.error().code == SdkErrorCode::RateLimit &&
                             limited.error().retry_after_seconds == 7.0,
                         "a rate limit must carry retry_after_seconds") &&
                   check(!malformed && malformed.error().code == SdkErrorCode::Parse,
                         "an empty heartbeat_id must fail to parse") &&
                   check(client.order_heartbeat_id() == "hb-1",
                         "failed sends must keep the last accepted ID") &&
                   check(!unauthenticated && unauthenticated.error().code == SdkErrorCode::Auth &&
                             server.requests().size() == 5,
                         "an unauthenticated client must fail without a request");
        }

        bool test_loop_chains_recovers_and_restarts()
        {
            LocalServer server;
            auto client = authenticated_client(server.url());
            server.enqueue(accepted("hb-1"));
            server.enqueue(mismatch("expected-1"), 400);
            server.enqueue(accepted("hb-2"));
            server.enqueue(accepted("hb-3"));
            std::atomic<int> errors{0};
            const bool started =
                client.start_order_heartbeats(40ms, [&](const SdkError &) { ++errors; });
            const bool sent = wait_for([&] { return server.requests().size() >= 4; });
            client.stop_order_heartbeats();
            const auto stopped_count = server.requests().size();
            std::this_thread::sleep_for(150ms);
            const auto requests = server.requests();

            server.enqueue(accepted("hb-4"));
            const bool restarted = client.start_order_heartbeats(1s);
            const bool resent =
                wait_for([&] { return server.requests().size() == stopped_count + 1; });
            const bool running = client.order_heartbeats_running();
            client.stop_order_heartbeats();
            const auto all = server.requests();
            return check(started && sent, "the loop must keep sending") &&
                   check(requests[1].body == body_for("hb-1") &&
                             requests[2].body == body_for("expected-1") &&
                             requests[3].body == body_for("hb-2"),
                         "the loop must chain IDs and retry a mismatch at once") &&
                   check(errors.load() == 0, "a recovered mismatch must not report an error") &&
                   check(requests.size() == stopped_count && !client.order_heartbeats_running(),
                         "no heartbeat may follow stop") &&
                   check(restarted && resent && running &&
                             all[stopped_count].body == body_for("hb-3"),
                         "a restarted loop must send at once with the kept ID");
        }

        bool test_loop_reports_errors_and_waits_retry_after()
        {
            LocalServer server;
            auto client = authenticated_client(server.url());
            std::vector<std::chrono::steady_clock::time_point> sent_at;
            std::mutex sent_mutex;
            const auto record = [&](const std::string &body)
            {
                return [&, body](const Request &)
                {
                    std::lock_guard lock(sent_mutex);
                    sent_at.push_back(std::chrono::steady_clock::now());
                    return body;
                };
            };
            server.enqueue(record(R"({"error":"slow down","retry_after_seconds":1})"), 429);
            server.enqueue(record(accepted("hb-1")));
            std::atomic<int> errors{0};
            std::atomic<bool> retry_after_seen{false};
            client.start_order_heartbeats(20ms,
                                          [&](const SdkError &error)
                                          {
                                              retry_after_seen = error.retry_after_seconds == 1.0;
                                              ++errors;
                                              throw std::runtime_error(
                                                  "callback failures must be contained");
                                          });
            const bool resumed = wait_for([&] { return server.requests().size() >= 2; });
            client.stop_order_heartbeats();
            std::lock_guard lock(sent_mutex);
            return check(errors.load() == 1 && retry_after_seen.load(),
                         "the loop must report the failure with retry_after_seconds") &&
                   check(resumed && sent_at.size() >= 2 && sent_at[1] - sent_at[0] >= 900ms,
                         "the loop must wait the server's retry_after_seconds");
        }

        bool test_stop_from_callback_and_destruction()
        {
            LocalServer server;
            std::atomic<int> errors{0};
            {
                auto client = authenticated_client(server.url());
                client.start_order_heartbeats(10ms,
                                              [&](const SdkError &)
                                              {
                                                  ++errors;
                                                  client.stop_order_heartbeats();
                                              });
                wait_for([&] { return errors.load() > 0; });
                std::this_thread::sleep_for(100ms);
                if (!check(errors.load() == 1 && server.requests().size() == 1 &&
                               !client.order_heartbeats_running(),
                           "stop from on_error must end the loop"))
                    return false;
                client.start_order_heartbeats(10ms);
                wait_for([&] { return server.requests().size() >= 2; });
            }
            // The destructor must stop the loop it left running.
            const auto after_destruction = server.requests().size();
            std::this_thread::sleep_for(100ms);
            return check(server.requests().size() == after_destruction,
                         "destroying the client must stop its heartbeats");
        }

        bool test_start_validation()
        {
            LocalServer server;
            auto client = authenticated_client(server.url());
            ClobClient public_client(server.url(), 137);
            bool threw = false;
            try
            {
                client.start_order_heartbeats(0ms);
            }
            catch (const std::invalid_argument &)
            {
                threw = true;
            }
            return check(threw, "a non-positive interval must throw") &&
                   check(!public_client.start_order_heartbeats() &&
                             !public_client.order_heartbeats_running(),
                         "an unauthenticated client must not start heartbeats") &&
                   check(server.requests().empty(), "rejected starts must not send");
        }
    } // namespace
} // namespace clob_test

int main()
{
    using namespace clob_test;
    const bool passed = test_send_signs_and_chains_ids() && test_mismatch_adopts_expected_id() &&
                        test_errors_keep_the_chain() && test_loop_chains_recovers_and_restarts() &&
                        test_loop_reports_errors_and_waits_retry_after() &&
                        test_stop_from_callback_and_destruction() && test_start_validation();
    if (!passed) return 1;
    std::cout << "test_clob_order_heartbeats passed\n";
    return 0;
}

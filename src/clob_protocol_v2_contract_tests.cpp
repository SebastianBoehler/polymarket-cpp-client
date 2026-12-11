#include "clob_client_test_fixture.hpp"

namespace clob_test
{
    namespace
    {
        constexpr const char *test_private_key =
            "0x0000000000000000000000000000000000000000000000000000000000000001";

        // Re-signs the exact order fields with an explicit exchange and protocol;
        // ECDSA signing is deterministic, so equal signatures prove the domain used.
        std::string resign(const SignedOrder &order, const std::string &exchange,
                           MarketProtocol protocol)
        {
            OrderSigner signer(test_private_key, 137);
            OrderData data;
            data.maker = order.maker;
            data.signer = order.signer;
            data.taker = order.taker;
            data.token_id = order.token_id;
            data.maker_amount = order.maker_amount;
            data.taker_amount = order.taker_amount;
            data.side = static_cast<OrderSide>(order.side);
            data.expiration = order.expiration;
            data.timestamp = order.timestamp;
            data.metadata = order.metadata;
            data.builder = order.builder;
            data.signature_type = static_cast<SignatureType>(order.signature_type);
            return signer.sign_order_with_salt(data, exchange, order.salt, protocol).signature;
        }

        bool is_invalid_argument(const SdkError &error)
        {
            return error.code == SdkErrorCode::InvalidArgument;
        }
    } // namespace

    bool test_protocol_v2_order_routing()
    {
        LocalServer server;
        auto client = authenticated_client(server.url());
        const auto exchange_v3 = client.get_exchange_v3_address();

        CreateOrderParams v2_limit;
        v2_limit.token_id = v2_position_id;
        v2_limit.price = 0.5;
        v2_limit.size = 10.0;
        v2_limit.side = OrderSide::BUY;
        server.enqueue(R"({"minimum_tick_size":"0.01"})");
        const auto inferred = client.create_order_result(v2_limit);

        CreateMarketOrderParams v2_market;
        v2_market.token_id = v2_position_id;
        v2_market.amount = 5.0;
        v2_market.side = OrderSide::SELL;
        v2_market.price = 0.4;
        v2_market.neg_risk = true; // ignored: every V2 order settles on ExchangeV3
        v2_market.protocol = MarketProtocol::V2;
        const auto market = client.create_market_order_result(v2_market, OrderType::FOK);

        CreateOrderParams ctf_limit;
        ctf_limit.token_id = ctf_token_id;
        ctf_limit.price = 0.5;
        ctf_limit.size = 10.0;
        ctf_limit.protocol = MarketProtocol::Ctf;
        server.enqueue(R"({"minimum_tick_size":"0.01"})");
        server.enqueue(R"({"neg_risk":true})");
        const auto ctf = client.create_order_result(ctf_limit);
        const auto requests = server.requests();

        if (!check(inferred && market && ctf, "V2 and CTF orders must sign")) return false;
        return check(inferred.value().signature ==
                             resign(inferred.value(), exchange_v3, MarketProtocol::V2) &&
                         inferred.value().signature !=
                             resign(inferred.value(), exchange_v3, MarketProtocol::Ctf),
                     "a V2 position ID must sign for ExchangeV3 with domain version 3") &&
               check(market.value().order.signature ==
                         resign(market.value().order, exchange_v3, MarketProtocol::V2),
                     "V2 market orders must ignore neg_risk and sign for ExchangeV3") &&
               check(ctf.value().signature == resign(ctf.value(),
                                                     client.get_neg_risk_exchange_address(),
                                                     MarketProtocol::Ctf),
                     "CTF neg-risk orders keep the Neg Risk CTF Exchange and domain version 2") &&
               check(requests.size() == 3 &&
                         requests[0].target == "/tick-size?token_id=" + v2_position_id &&
                         requests[1].target == "/tick-size?token_id=" + ctf_token_id &&
                         requests[2].target == "/neg-risk?token_id=" + ctf_token_id,
                     "V2 orders must skip the neg-risk lookup");
    }

    bool test_protocol_mismatch_fails_before_network()
    {
        LocalServer server;
        auto client = authenticated_client(server.url());

        CreateOrderParams v2_on_ctf;
        v2_on_ctf.token_id = ctf_token_id;
        v2_on_ctf.price = 0.5;
        v2_on_ctf.size = 10.0;
        v2_on_ctf.protocol = MarketProtocol::V2;
        const auto limit_mismatch = client.create_order_result(v2_on_ctf);

        CreateMarketOrderParams ctf_on_v2;
        ctf_on_v2.token_id = v2_position_id;
        ctf_on_v2.amount = 5.0;
        ctf_on_v2.price = 0.5;
        ctf_on_v2.protocol = MarketProtocol::Ctf;
        const auto market_mismatch = client.create_market_order_result(ctf_on_v2);

        CreateOrderParams malformed;
        malformed.token_id = "not-a-position";
        malformed.price = 0.5;
        malformed.size = 10.0;
        malformed.protocol = MarketProtocol::V2;
        const auto malformed_v2 = client.create_order_result(malformed);

        return check(!limit_mismatch && is_invalid_argument(limit_mismatch.error()),
                     "a CTF token ID must not sign as Protocol V2") &&
               check(!market_mismatch && is_invalid_argument(market_mismatch.error()),
                     "a V2 position ID must not sign as CTF") &&
               check(!malformed_v2 && is_invalid_argument(malformed_v2.error()),
                     "a malformed ID must not sign as Protocol V2") &&
               check(server.requests().empty(), "protocol mismatches must fail before network I/O");
    }

    bool test_protocol_v2_balance_asset_type()
    {
        LocalServer server;
        auto client = authenticated_client(server.url());
        const std::string asset_type = conditional_asset_type(MarketProtocol::V2);
        server.enqueue(
            R"({"balance":"7","allowances":{"0xe3333700cA9d93003F00f0F71f8515005F6c00Aa":"0"}})");
        const auto balance = client.get_balance_allowance(asset_type, v2_position_id);
        server.enqueue("OK");
        const bool updated = client.update_balance_allowance(asset_type, v2_position_id);
        const auto requests = server.requests();
        return check(balance && balance->balance == "7" && updated,
                     "V2 balance methods parse responses") &&
               check(requests.size() == 2 &&
                         requests[0].target == "/balance-allowance?asset_type=CONDITIONAL-V2"
                                               "&signature_type=0&token_id=" +
                                                   v2_position_id &&
                         requests[1].target == "/balance-allowance/update?asset_type=CONDITIONAL-V2"
                                               "&signature_type=0&token_id=" +
                                                   v2_position_id,
                     "V2 positions must query asset_type=CONDITIONAL-V2");
    }
} // namespace clob_test

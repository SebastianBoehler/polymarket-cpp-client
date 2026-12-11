// Protocol V2 order signing: ExchangeV3 with EIP-712 domain version "3".
// Vectors were generated with the official py-sdk (Polymarket/py-sdk f4b42a0)
// build_order_typed_data + build_order_signature and eth_account, private key
// 0x..01, salt 123456789, timestamp 1713398400000, makerAmount 1000000 and
// takerAmount 2000000. The same script reproduces the domain "2" vectors in
// tests/test_order_signer_v2.cpp.
#include "polymarket/order_signer.hpp"

#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace polymarket;

namespace
{
    constexpr const char *test_private_key =
        "0x0000000000000000000000000000000000000000000000000000000000000001";
    constexpr const char *test_signer = "0x7E5F4552091A69125d5DfCb7b8C2659029395Bdf";
    constexpr const char *v2_exchange_address = "0xE111180000d2663C0091e4f400237545B87B996B";
    constexpr const char *v3_exchange_address = "0xe3333700cA9d93003F00f0F71f8515005F6c00Aa";
    constexpr const char *zero_bytes32 =
        "0x0000000000000000000000000000000000000000000000000000000000000000";
    constexpr const char *test_salt = "123456789";
    // YES positionId of live Gamma market 7484945 (version "v2").
    constexpr const char *v2_position_id =
        "476365678671567871946025567050152128434160970397380535881421965158374178816";
    constexpr const char *ctf_token_id =
        "53135072462907880191400140706440867753044989936304433583131786753949599718775";

    int failures = 0;

    void expect_equal(const std::string &name, const std::string &actual,
                      const std::string &expected)
    {
        if (actual == expected) return;
        ++failures;
        std::cerr << name << " mismatch\n  expected: " << expected << "\n  actual:   " << actual
                  << "\n";
    }

    void expect_invalid_argument(const std::string &name, const std::function<void()> &action)
    {
        try
        {
            action();
        }
        catch (const std::invalid_argument &)
        {
            return;
        }
        catch (const std::exception &error)
        {
            ++failures;
            std::cerr << name << " threw the wrong exception: " << error.what() << "\n";
            return;
        }
        ++failures;
        std::cerr << name << " accepted invalid input\n";
    }

    OrderData order(SignatureType signature_type, const std::string &token_id, OrderSide side)
    {
        OrderData data;
        data.maker = signature_type == SignatureType::POLY_1271
                         ? "0x1111111111111111111111111111111111111111"
                         : test_signer;
        data.signer = data.maker;
        data.token_id = token_id;
        data.maker_amount = "1000000";
        data.taker_amount = "2000000";
        data.side = side;
        data.expiration = "0";
        data.timestamp = "1713398400000";
        data.metadata = zero_bytes32;
        data.builder = zero_bytes32;
        data.signature_type = signature_type;
        return data;
    }
} // namespace

int main()
{
    OrderSigner signer(test_private_key, 137);
    const auto v2_order = [&](SignatureType type, OrderSide side)
    {
        return signer
            .sign_order_with_salt(order(type, v2_position_id, side), v3_exchange_address, test_salt,
                                  MarketProtocol::V2)
            .signature;
    };

    const std::string eoa_buy =
        "0xbbb53eabbfa012ee086b44452e0ac70af9b21a1d1e115b57ae0fa1dc7598fe211a867723131d22021c573f7e"
        "ee92ac694c7642a39715f1851e3b219e2c91f7ab1c";
    expect_equal("EOA V2 BUY signature", v2_order(SignatureType::EOA, OrderSide::BUY), eoa_buy);
    expect_equal("POLY_PROXY V2 BUY signature", v2_order(SignatureType::POLY_PROXY, OrderSide::BUY),
                 "0xd90a76c0526d6e4e420255384be69d696b154651f4f908628470603c8f717530688de7d92a42261"
                 "69db61fda9bd3a022a2e936d1fb9db4845aea3b72319b87991b");
    expect_equal("POLY_1271 V2 BUY signature", v2_order(SignatureType::POLY_1271, OrderSide::BUY),
                 "0x105c5fc457bd176c4060f668b84110d4919c5a8c248ad478a98b407864ef268643badeaaf43da12"
                 "377387bd64e833b5a60c7d1ecc5bcf489f28334a663701b561b466c63910185bbd55e8679264200c4"
                 "e0abdcbb0c6264eb3d41d13326022e095b4b72d66426e32a01e7aafca2e5a651aa12fe10830b48491"
                 "899ed54c0dcac71f04f726465722875696e743235362073616c742c61646472657373206d616b6572"
                 "2c61646472657373207369676e65722c75696e7432353620746f6b656e49642c75696e74323536206"
                 "d616b6572416d6f756e742c75696e743235362074616b6572416d6f756e742c75696e743820736964"
                 "652c75696e7438207369676e6174757265547970652c75696e743235362074696d657374616d702c6"
                 "2797465733332206d657461646174612c62797465733332206275696c6465722900ba");
    expect_equal("EOA V2 SELL signature", v2_order(SignatureType::EOA, OrderSide::SELL),
                 "0x24afd7698d35ace1810d1ccbfaa849a096720e0cfd862c3813822ca65b1ff46e32e03a598c16a1f"
                 "603eadb19d816752a17f7a6404c48bb375d532eb631ba91f51b");

    // The domain cache is per protocol: a CTF signature over the same exchange
    // address must not reuse the domain "3" hash, and vice versa.
    const auto ctf_on_v3_address =
        signer
            .sign_order_with_salt(order(SignatureType::EOA, v2_position_id, OrderSide::BUY),
                                  v3_exchange_address, test_salt, MarketProtocol::Ctf)
            .signature;
    if (ctf_on_v3_address == eoa_buy)
    {
        ++failures;
        std::cerr << "domain version 2 and 3 signatures must differ\n";
    }
    expect_equal("V2 signature after a CTF signature", v2_order(SignatureType::EOA, OrderSide::BUY),
                 eoa_buy);

    // Existing overloads and MarketProtocol::Ctf keep domain version "2".
    const std::string ctf_eoa =
        "0x92daffe6e8b80fb13506e91647e066ff58d3f7050021043fac41a24990b279e33f3624578b7f0fc5a59b225d"
        "2d96f063c09147308e936d5a42527e369aff3d4a1c";
    const auto ctf_order = order(SignatureType::EOA, "1234567890", OrderSide::BUY);
    expect_equal("default overload keeps domain 2",
                 signer.sign_order_with_salt(ctf_order, v2_exchange_address, test_salt).signature,
                 ctf_eoa);
    expect_equal(
        "explicit CTF protocol keeps domain 2",
        signer.sign_order_with_salt(ctf_order, v2_exchange_address, test_salt, MarketProtocol::Ctf)
            .signature,
        ctf_eoa);

    expect_invalid_argument("CTF token ID signed as V2",
                            [&]
                            {
                                signer.sign_order_with_salt(
                                    order(SignatureType::EOA, ctf_token_id, OrderSide::BUY),
                                    v3_exchange_address, test_salt, MarketProtocol::V2);
                            });
    expect_invalid_argument("malformed token ID signed as V2",
                            [&]
                            {
                                signer.sign_order(order(SignatureType::EOA, "12x", OrderSide::BUY),
                                                  v3_exchange_address, MarketProtocol::V2);
                            });

    // A rejected verifying contract must not leave a cached domain behind.
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        expect_invalid_argument("short exchange address attempt " + std::to_string(attempt),
                                [&]
                                {
                                    signer.sign_order_with_salt(
                                        order(SignatureType::EOA, v2_position_id, OrderSide::BUY),
                                        "0x01", test_salt, MarketProtocol::V2);
                                });
    }

    if (failures != 0)
    {
        std::cerr << failures << " test_order_signer_protocol_v2 check(s) failed\n";
        return 1;
    }
    std::cout << "test_order_signer_protocol_v2 passed\n";
    return 0;
}

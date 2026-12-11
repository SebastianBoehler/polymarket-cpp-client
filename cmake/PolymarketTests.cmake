if(POLYMARKET_CLIENT_BUILD_TESTS)
    enable_testing()
    if(NOT TARGET polymarket_arb)
        add_executable(polymarket_arb src/main.cpp)
        target_link_libraries(polymarket_arb PRIVATE polymarket::client)
    endif()
    add_test(
        NAME test_arb_live_disabled
        COMMAND ${CMAKE_COMMAND}
            -DARB_EXECUTABLE=$<TARGET_FILE:polymarket_arb>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_arb_live_disabled.cmake
    )

    add_executable(test_utils tests/test_utils.cpp)
    target_link_libraries(test_utils PRIVATE polymarket::client)
    add_test(NAME test_utils COMMAND test_utils)

    add_executable(test_evm_abi tests/test_evm_abi.cpp)
    target_link_libraries(test_evm_abi PRIVATE polymarket::client)
    add_test(NAME test_evm_abi COMMAND test_evm_abi)

    add_executable(test_evm_abi_shapes tests/test_evm_abi_shapes.cpp)
    target_link_libraries(test_evm_abi_shapes PRIVATE polymarket::client)
    add_test(NAME test_evm_abi_shapes COMMAND test_evm_abi_shapes)

    add_executable(test_evm_transaction tests/test_evm_transaction.cpp)
    target_include_directories(test_evm_transaction PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_evm_transaction PRIVATE polymarket::client)
    add_test(NAME test_evm_transaction COMMAND test_evm_transaction)

    add_executable(test_polymarket_contracts tests/test_polymarket_contracts.cpp)
    target_link_libraries(test_polymarket_contracts PRIVATE polymarket::client)
    add_test(NAME test_polymarket_contracts COMMAND test_polymarket_contracts)

    add_executable(test_environment tests/test_environment.cpp)
    target_link_libraries(test_environment PRIVATE polymarket::client)
    add_test(NAME test_environment COMMAND test_environment)
    add_executable(test_market_protocol tests/test_market_protocol.cpp)
    target_link_libraries(test_market_protocol PRIVATE polymarket::client)
    add_test(NAME test_market_protocol COMMAND test_market_protocol)

    add_executable(test_position_client tests/test_position_client.cpp)
    target_include_directories(test_position_client PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_position_client PRIVATE polymarket::client)
    add_test(NAME test_position_client COMMAND test_position_client)

    add_executable(test_position_calls tests/test_position_calls.cpp)
    target_include_directories(test_position_calls PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_position_calls PRIVATE polymarket::client)
    add_test(NAME test_position_calls COMMAND test_position_calls)

    add_executable(test_approval_calls tests/test_approval_calls.cpp)
    target_include_directories(test_approval_calls PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_approval_calls PRIVATE polymarket::client)
    add_test(NAME test_approval_calls COMMAND test_approval_calls)

    add_executable(test_trading_approvals tests/test_trading_approvals.cpp)
    target_include_directories(test_trading_approvals PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_trading_approvals PRIVATE polymarket::client)
    add_test(NAME test_trading_approvals COMMAND test_trading_approvals)

    add_executable(test_trading_approvals_failures tests/test_trading_approvals_failures.cpp)
    target_include_directories(test_trading_approvals_failures PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_trading_approvals_failures PRIVATE polymarket::client)
    add_test(NAME test_trading_approvals_failures COMMAND test_trading_approvals_failures)

    add_executable(test_transaction_waiters tests/test_transaction_waiters.cpp)
    target_include_directories(test_transaction_waiters PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_transaction_waiters PRIVATE polymarket::client)
    add_test(NAME test_transaction_waiters COMMAND test_transaction_waiters)

    add_executable(test_safe_relayer tests/test_safe_relayer.cpp)
    target_include_directories(test_safe_relayer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_safe_relayer PRIVATE polymarket::client)
    add_test(NAME test_safe_relayer COMMAND test_safe_relayer)

    add_executable(test_safe_relayer_flows tests/test_safe_relayer_flows.cpp)
    target_include_directories(test_safe_relayer_flows PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_safe_relayer_flows PRIVATE polymarket::client)
    add_test(NAME test_safe_relayer_flows COMMAND test_safe_relayer_flows)

    add_executable(test_evm_events tests/test_evm_events.cpp)
    target_link_libraries(test_evm_events PRIVATE polymarket::client)
    add_test(NAME test_evm_events COMMAND test_evm_events)

    add_executable(test_evm_event_indexer tests/test_evm_event_indexer.cpp)
    target_link_libraries(test_evm_event_indexer PRIVATE polymarket::client)
    add_test(NAME test_evm_event_indexer COMMAND test_evm_event_indexer)

    add_executable(test_json_rpc_http_concurrency tests/test_json_rpc_http_concurrency.cpp)
    target_link_libraries(test_json_rpc_http_concurrency PRIVATE polymarket::client)
    add_test(NAME test_json_rpc_http_concurrency COMMAND test_json_rpc_http_concurrency)

    add_executable(test_json_rpc_http_integrity tests/test_json_rpc_http_integrity.cpp)
    target_link_libraries(test_json_rpc_http_integrity PRIVATE polymarket::client)
    add_test(NAME test_json_rpc_http_integrity COMMAND test_json_rpc_http_integrity)

    add_executable(test_json_rpc_transactions tests/test_json_rpc_transactions.cpp)
    target_link_libraries(test_json_rpc_transactions PRIVATE polymarket::client)
    add_test(NAME test_json_rpc_transactions COMMAND test_json_rpc_transactions)

    add_executable(test_clob_environment tests/test_clob_environment.cpp)
    target_link_libraries(test_clob_environment PRIVATE polymarket::client)
    add_test(NAME test_clob_environment COMMAND test_clob_environment)

    add_executable(test_json_rpc_ws_owner_reset tests/test_json_rpc_ws_owner_reset.cpp)
    target_include_directories(test_json_rpc_ws_owner_reset PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_link_libraries(test_json_rpc_ws_owner_reset PRIVATE polymarket::client)
    foreach(scenario log pending head error reset-throw setter-dispatch)
        add_test(
            NAME test_json_rpc_ws_owner_reset_${scenario}
            COMMAND test_json_rpc_ws_owner_reset ${scenario}
        )
    endforeach()

    add_executable(test_order_signer_v2 tests/test_order_signer_v2.cpp)
    target_link_libraries(test_order_signer_v2 PRIVATE polymarket::client)
    add_test(NAME test_order_signer_v2 COMMAND test_order_signer_v2)

    add_executable(test_order_signer_protocol_v2 tests/test_order_signer_protocol_v2.cpp)
    target_link_libraries(test_order_signer_protocol_v2 PRIVATE polymarket::client)
    add_test(NAME test_order_signer_protocol_v2 COMMAND test_order_signer_protocol_v2)

    add_executable(test_http_client_transport tests/test_http_client_transport.cpp)
    target_link_libraries(test_http_client_transport PRIVATE polymarket::client)
    add_test(NAME test_http_client_transport COMMAND test_http_client_transport)

    add_executable(test_http_global_lifetime tests/test_http_global_lifetime.cpp)
    target_include_directories(test_http_global_lifetime PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_http_global_lifetime PRIVATE polymarket::client)
    add_test(NAME test_http_global_lifetime COMMAND test_http_global_lifetime)

    add_executable(test_clob_client_contracts
        src/clob_activity_contract_tests.cpp
        src/clob_auth_contract_tests.cpp
        src/clob_client_test.cpp
        src/clob_credentials_contract_tests.cpp
        src/clob_mutation_contract_tests.cpp
        src/clob_order_contract_tests.cpp
        src/clob_order_numeric_contract_tests.cpp
        src/clob_pagination_contract_tests.cpp
        src/clob_protocol_v2_contract_tests.cpp
    )
    target_link_libraries(test_clob_client_contracts PRIVATE polymarket::client)
    add_test(NAME test_clob_client_contracts COMMAND test_clob_client_contracts)

    add_executable(test_clob_trade_contracts src/clob_trade_contract_tests.cpp)
    target_link_libraries(test_clob_trade_contracts PRIVATE polymarket::client)
    add_test(NAME test_clob_trade_contracts COMMAND test_clob_trade_contracts)

    add_executable(test_order_execution tests/test_order_execution.cpp)
    target_include_directories(test_order_execution PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_order_execution PRIVATE polymarket::client)
    add_test(NAME test_order_execution COMMAND test_order_execution)

    add_executable(test_market_price tests/test_market_price.cpp)
    target_include_directories(test_market_price PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_market_price PRIVATE polymarket::client)
    add_test(NAME test_market_price COMMAND test_market_price)

    add_executable(test_order_placement tests/test_order_placement.cpp)
    target_link_libraries(test_order_placement PRIVATE polymarket::client)
    add_test(NAME test_order_placement COMMAND test_order_placement)

    add_executable(test_market_order_placement tests/test_market_order_placement.cpp)
    target_link_libraries(test_market_order_placement PRIVATE polymarket::client)
    add_test(NAME test_market_order_placement COMMAND test_market_order_placement)

    add_executable(test_order_settlement tests/test_order_settlement.cpp)
    target_link_libraries(test_order_settlement PRIVATE polymarket::client)
    add_test(NAME test_order_settlement COMMAND test_order_settlement)

    add_executable(test_stream_settlement tests/test_stream_settlement.cpp)
    target_link_libraries(test_stream_settlement PRIVATE polymarket::client)
    add_test(NAME test_stream_settlement COMMAND test_stream_settlement)

    add_executable(test_order_type_serialization tests/test_order_type_serialization.cpp)
    target_link_libraries(test_order_type_serialization PRIVATE polymarket::client)
    add_test(NAME test_order_type_serialization COMMAND test_order_type_serialization)

    add_executable(test_prepared_order tests/test_prepared_order.cpp)
    target_link_libraries(test_prepared_order PRIVATE polymarket::client)
    add_test(NAME test_prepared_order COMMAND test_prepared_order)

    add_executable(test_pagination tests/test_pagination.cpp)
    target_link_libraries(test_pagination PRIVATE polymarket::client)
    add_test(NAME test_pagination COMMAND test_pagination)

    add_executable(test_pagination_strategies tests/test_pagination_strategies.cpp)
    target_link_libraries(test_pagination_strategies PRIVATE polymarket::client)
    add_test(NAME test_pagination_strategies COMMAND test_pagination_strategies)

    add_executable(test_gamma_parsing tests/test_gamma_parsing.cpp)
    target_include_directories(test_gamma_parsing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_gamma_parsing PRIVATE polymarket::client)
    add_test(NAME test_gamma_parsing COMMAND test_gamma_parsing)

    add_executable(test_gamma_client tests/test_gamma_client.cpp)
    target_link_libraries(test_gamma_client PRIVATE polymarket::client)
    add_test(NAME test_gamma_client COMMAND test_gamma_client)

    add_executable(test_gamma_catalog tests/test_gamma_catalog.cpp)
    target_include_directories(test_gamma_catalog PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_gamma_catalog PRIVATE polymarket::client)
    add_test(NAME test_gamma_catalog COMMAND test_gamma_catalog)

    add_executable(test_gamma_clarifications tests/test_gamma_clarifications.cpp)
    target_include_directories(test_gamma_clarifications PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_gamma_clarifications PRIVATE polymarket::client)
    add_test(NAME test_gamma_clarifications COMMAND test_gamma_clarifications)

    add_executable(test_gamma_social tests/test_gamma_social.cpp)
    target_include_directories(test_gamma_social PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_gamma_social PRIVATE polymarket::client)
    add_test(NAME test_gamma_social COMMAND test_gamma_social)

    add_executable(test_data_parsing tests/test_data_parsing.cpp)
    target_include_directories(test_data_parsing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_data_parsing PRIVATE polymarket::client)
    add_test(NAME test_data_parsing COMMAND test_data_parsing)

    add_executable(test_data_client tests/test_data_client.cpp)
    target_link_libraries(test_data_client PRIVATE polymarket::client)
    add_test(NAME test_data_client COMMAND test_data_client)

    add_executable(test_data_portfolio_parsing tests/test_data_portfolio_parsing.cpp)
    target_include_directories(test_data_portfolio_parsing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_data_portfolio_parsing PRIVATE polymarket::client)
    add_test(NAME test_data_portfolio_parsing COMMAND test_data_portfolio_parsing)

    add_executable(test_data_portfolio_client tests/test_data_portfolio_client.cpp)
    target_link_libraries(test_data_portfolio_client PRIVATE polymarket::client)
    add_test(NAME test_data_portfolio_client COMMAND test_data_portfolio_client)

    add_executable(test_data_positions_snapshot tests/test_data_positions_snapshot.cpp)
    target_include_directories(test_data_positions_snapshot PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_data_positions_snapshot PRIVATE polymarket::client)
    add_test(NAME test_data_positions_snapshot COMMAND test_data_positions_snapshot)

    add_executable(test_data_analytics_parsing tests/test_data_analytics_parsing.cpp)
    target_include_directories(test_data_analytics_parsing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_data_analytics_parsing PRIVATE polymarket::client)
    add_test(NAME test_data_analytics_parsing COMMAND test_data_analytics_parsing)

    add_executable(test_data_analytics_client tests/test_data_analytics_client.cpp)
    target_link_libraries(test_data_analytics_client PRIVATE polymarket::client)
    add_test(NAME test_data_analytics_client COMMAND test_data_analytics_client)

    add_executable(test_data_leaderboard_parsing tests/test_data_leaderboard_parsing.cpp)
    target_include_directories(test_data_leaderboard_parsing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_data_leaderboard_parsing PRIVATE polymarket::client)
    add_test(NAME test_data_leaderboard_parsing COMMAND test_data_leaderboard_parsing)

    add_executable(test_data_leaderboard_client tests/test_data_leaderboard_client.cpp)
    target_link_libraries(test_data_leaderboard_client PRIVATE polymarket::client)
    add_test(NAME test_data_leaderboard_client COMMAND test_data_leaderboard_client)

    add_executable(test_clob_pagers tests/test_clob_pagers.cpp)
    target_link_libraries(test_clob_pagers PRIVATE polymarket::client)
    add_test(NAME test_clob_pagers COMMAND test_clob_pagers)

    add_executable(test_clob_open_order_filter tests/test_clob_open_order_filter.cpp)
    target_link_libraries(test_clob_open_order_filter PRIVATE polymarket::client)
    add_test(NAME test_clob_open_order_filter COMMAND test_clob_open_order_filter)

    add_executable(test_sdk_error tests/test_sdk_error.cpp)
    target_link_libraries(test_sdk_error PRIVATE polymarket::client)
    add_test(NAME test_sdk_error COMMAND test_sdk_error)

    add_executable(test_rate_limit tests/test_rate_limit.cpp)
    target_include_directories(test_rate_limit PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_rate_limit PRIVATE polymarket::client)
    add_test(NAME test_rate_limit COMMAND test_rate_limit)

    add_executable(test_clob_rate_limit tests/test_clob_rate_limit.cpp)
    target_link_libraries(test_clob_rate_limit PRIVATE polymarket::client)
    add_test(NAME test_clob_rate_limit COMMAND test_clob_rate_limit)

    add_executable(test_position_rate_limit tests/test_position_rate_limit.cpp)
    target_include_directories(test_position_rate_limit PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_position_rate_limit PRIVATE polymarket::client)
    add_test(NAME test_position_rate_limit COMMAND test_position_rate_limit)

    add_executable(test_websocket_resilience tests/test_websocket_resilience.cpp)
    target_include_directories(test_websocket_resilience PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_websocket_resilience PRIVATE polymarket::client)
    add_test(NAME test_websocket_resilience COMMAND test_websocket_resilience)

    add_executable(test_websocket_heartbeat tests/test_websocket_heartbeat.cpp)
    target_include_directories(test_websocket_heartbeat PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_websocket_heartbeat PRIVATE polymarket::client)
    add_test(NAME test_websocket_heartbeat COMMAND test_websocket_heartbeat)

    add_executable(test_websocket_connection_age tests/test_websocket_connection_age.cpp)
    target_include_directories(test_websocket_connection_age PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_websocket_connection_age PRIVATE polymarket::client)
    add_test(NAME test_websocket_connection_age COMMAND test_websocket_connection_age)

    add_executable(test_sports_parsing tests/test_sports_parsing.cpp)
    target_include_directories(test_sports_parsing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_sports_parsing PRIVATE polymarket::client)
    add_test(NAME test_sports_parsing COMMAND test_sports_parsing)

    add_executable(test_sports_stream tests/test_sports_stream.cpp)
    target_link_libraries(test_sports_stream PRIVATE polymarket::client)
    add_test(NAME test_sports_stream COMMAND test_sports_stream)

    add_executable(test_rtds_parsing tests/test_rtds_parsing.cpp)
    target_include_directories(test_rtds_parsing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_rtds_parsing PRIVATE polymarket::client)
    add_test(NAME test_rtds_parsing COMMAND test_rtds_parsing)

    add_executable(test_rtds_stream tests/test_rtds_stream.cpp)
    target_link_libraries(test_rtds_stream PRIVATE polymarket::client)
    add_test(NAME test_rtds_stream COMMAND test_rtds_stream)

    add_executable(test_rtds_price_parsing tests/test_rtds_price_parsing.cpp)
    target_include_directories(test_rtds_price_parsing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_rtds_price_parsing PRIVATE polymarket::client)
    add_test(NAME test_rtds_price_parsing COMMAND test_rtds_price_parsing)

    add_executable(test_network_routing tests/test_network_routing.cpp)
    target_link_libraries(test_network_routing PRIVATE polymarket::client)
    add_test(NAME test_network_routing COMMAND test_network_routing)

    add_executable(test_oracle_watcher tests/test_oracle_watcher.cpp)
    target_link_libraries(test_oracle_watcher PRIVATE polymarket::client)
    add_test(NAME test_oracle_watcher COMMAND test_oracle_watcher)

    add_executable(test_oracle_watcher_historical tests/test_oracle_watcher_historical.cpp)
    target_link_libraries(test_oracle_watcher_historical PRIVATE polymarket::client)
    add_test(NAME test_oracle_watcher_historical COMMAND test_oracle_watcher_historical)
    set_tests_properties(test_oracle_watcher_historical PROPERTIES LABELS live)

    add_executable(test_preproduction_live tests/test_preproduction_live.cpp)
    target_link_libraries(test_preproduction_live PRIVATE polymarket::client)
    add_test(NAME test_preproduction_live COMMAND test_preproduction_live)
    set_tests_properties(test_preproduction_live PROPERTIES LABELS live)

    add_executable(test_arb_sizing tests/test_arb_sizing.cpp)
    target_include_directories(test_arb_sizing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_arb_sizing PRIVATE polymarket::client)
    add_test(NAME test_arb_sizing COMMAND test_arb_sizing)

    add_executable(test_orderbook_stream tests/test_orderbook_stream.cpp)
    target_include_directories(test_orderbook_stream PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_orderbook_stream PRIVATE polymarket::client)
    add_test(NAME test_orderbook_stream COMMAND test_orderbook_stream)

    add_executable(test_market_frame_parser tests/test_market_frame_parser.cpp)
    target_include_directories(test_market_frame_parser PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_market_frame_parser PRIVATE polymarket::client nlohmann_json::nlohmann_json)
    add_test(NAME test_market_frame_parser COMMAND test_market_frame_parser)

    add_executable(test_market_events tests/test_market_events.cpp)
    target_include_directories(test_market_events PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_market_events PRIVATE polymarket::client)
    add_test(NAME test_market_events COMMAND test_market_events)

    add_executable(test_clob_order_concurrency tests/test_clob_order_concurrency.cpp)
    target_link_libraries(test_clob_order_concurrency PRIVATE polymarket::client nlohmann_json::nlohmann_json)
    add_test(NAME test_clob_order_concurrency COMMAND test_clob_order_concurrency)

    add_executable(test_clob_order_heartbeats tests/test_clob_order_heartbeats.cpp)
    target_link_libraries(test_clob_order_heartbeats PRIVATE polymarket::client)
    add_test(NAME test_clob_order_heartbeats COMMAND test_clob_order_heartbeats)

    add_executable(test_market_feed_sequencing tests/test_market_feed_sequencing.cpp)
    target_include_directories(test_market_feed_sequencing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_market_feed_sequencing PRIVATE polymarket::client)
    add_test(NAME test_market_feed_sequencing COMMAND test_market_feed_sequencing)

    add_executable(test_user_stream
        tests/test_user_stream.cpp
        tests/test_user_stream_connection.cpp
        tests/test_user_stream_failures.cpp)
    target_include_directories(test_user_stream PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_link_libraries(test_user_stream PRIVATE polymarket::client)
    add_test(NAME test_user_stream COMMAND test_user_stream)

    add_executable(test_orderbook_owner_reset tests/test_orderbook_owner_reset.cpp)
    target_include_directories(test_orderbook_owner_reset PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_link_libraries(test_orderbook_owner_reset PRIVATE polymarket::client)
    foreach(scenario update arb-legacy arb-snapshot arb-permit stop-update setter-dispatch)
        add_test(
            NAME test_orderbook_owner_reset_${scenario}
            COMMAND test_orderbook_owner_reset ${scenario}
        )
    endforeach()

    add_executable(test_orderbook_market_events tests/test_orderbook_market_events.cpp)
    target_include_directories(test_orderbook_market_events PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_link_libraries(test_orderbook_market_events PRIVATE polymarket::client)
    add_test(NAME test_orderbook_market_events COMMAND test_orderbook_market_events)

    add_executable(test_arb_stream_admission tests/test_arb_stream_admission.cpp)
    target_include_directories(test_arb_stream_admission PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_link_libraries(test_arb_stream_admission PRIVATE polymarket::client)
    add_test(NAME test_arb_stream_admission COMMAND test_arb_stream_admission)

    add_executable(test_market_discovery tests/test_market_discovery.cpp)
    target_include_directories(test_market_discovery PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_market_discovery PRIVATE polymarket::client)
    add_test(NAME test_market_discovery COMMAND test_market_discovery)

    add_executable(test_market_data_numeric_contracts tests/test_market_data_numeric_contracts.cpp)
    target_include_directories(test_market_data_numeric_contracts PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_market_data_numeric_contracts PRIVATE polymarket::client)
    add_test(NAME test_market_data_numeric_contracts COMMAND test_market_data_numeric_contracts)

    add_executable(test_clob_positions tests/test_clob_positions.cpp)
    target_include_directories(test_clob_positions PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_clob_positions PRIVATE polymarket::client)
    add_test(NAME test_clob_positions COMMAND test_clob_positions)

    add_executable(test_clob_price_history tests/test_clob_price_history.cpp)
    target_include_directories(test_clob_price_history PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(test_clob_price_history PRIVATE polymarket::client)
    add_test(NAME test_clob_price_history COMMAND test_clob_price_history)

    add_test(
        NAME test_package_consumer
        COMMAND ${CMAKE_COMMAND}
            -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
            -DSUBPROJECT_JSON_SOURCE_DIR=${json_SOURCE_DIR}
            -DSUBPROJECT_IXWEBSOCKET_SOURCE_DIR=${ixwebsocket_SOURCE_DIR}
            -DSUBPROJECT_SECP256K1_SOURCE_DIR=${secp256k1_SOURCE_DIR}
            -DSUBPROJECT_ETHASH_SOURCE_DIR=${ethash_SOURCE_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_package_consumer.cmake
    )
endif()

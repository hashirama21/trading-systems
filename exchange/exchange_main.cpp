#include <csignal>

#include "common/logger.h"
#include "matcher/matching_engine.h"
#include "market_data/market_data_publisher.h"
#include "order_server/order_server.h"

Exchange::MatchingEngine    *matching_engine       = nullptr;
Exchange::MarketDataPublisher *market_data_publisher = nullptr;
Exchange::OrderServer       *order_server          = nullptr;

void signal_handler(int) {
    delete matching_engine;      matching_engine       = nullptr;
    delete market_data_publisher; market_data_publisher = nullptr;
    delete order_server;         order_server          = nullptr;
    exit(EXIT_SUCCESS);
}

int main(int, char **) {
    Common::startLoggingBackend();
    auto *logger = Common::createLogger("ExchangeMain", "exchange_main.log");

    std::signal(SIGINT, signal_handler);

    Exchange::ClientRequestLFQueue  client_requests(Common::ME_MAX_CLIENT_UPDATES);
    Exchange::ClientResponseLFQueue client_responses(Common::ME_MAX_CLIENT_UPDATES);
    Exchange::MEMarketUpdateLFQueue market_updates(Common::ME_MAX_MARKET_UPDATES);

    LOG_INFO(logger, "Starting Matching Engine...");
    matching_engine = new Exchange::MatchingEngine(&client_requests, &client_responses, &market_updates);
    matching_engine->start();

    const std::string mkt_pub_iface  = "lo";
    const std::string snap_pub_ip    = "233.252.14.1";
    const std::string inc_pub_ip     = "233.252.14.3";
    const int         snap_pub_port  = 20000;
    const int         inc_pub_port   = 20001;

    LOG_INFO(logger, "Starting Market Data Publisher...");
    market_data_publisher = new Exchange::MarketDataPublisher(&market_updates, mkt_pub_iface,
                                                              snap_pub_ip, snap_pub_port,
                                                              inc_pub_ip,  inc_pub_port);
    market_data_publisher->start();

    const std::string order_gw_iface = "lo";
    const int         order_gw_port  = 12345;

    LOG_INFO(logger, "Starting Order Server...");
    order_server = new Exchange::OrderServer(&client_requests, &client_responses, order_gw_iface, order_gw_port);
    order_server->start();

    while (true) {
        LOG_DEBUG(logger, "Sleeping...");
        usleep(100 * 1000 * 1000);
    }
}

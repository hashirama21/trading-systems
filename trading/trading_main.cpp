#include <csignal>

#include "common/logger.h"
#include "strategy/trade_engine.h"
#include "order_gw/order_gateway.h"
#include "market_data/market_data_consumer.h"

Trading::TradeEngine       *trade_engine        = nullptr;
Trading::MarketDataConsumer *market_data_consumer= nullptr;
Trading::OrderGateway      *order_gateway       = nullptr;

/// ./trading_main CLIENT_ID ALGO_TYPE [CLIP THRESH MAX_ORDER_SIZE MAX_POS MAX_LOSS] ...
int main(int argc, char **argv) {
    if (argc < 3)
        FATAL("USAGE: trading_main CLIENT_ID ALGO_TYPE [CLIP THRESH MAX_ORDER MAX_POS MAX_LOSS] ...");

    Common::startLoggingBackend();

    const Common::ClientId client_id = atoi(argv[1]);
    srand(client_id);

    const auto algo_type = Common::stringToAlgoType(argv[2]);

    auto *logger = Common::createLogger("TradingMain_" + std::to_string(client_id),
                                        "trading_main_" + std::to_string(client_id) + ".log");

    Exchange::ClientRequestLFQueue  client_requests(Common::ME_MAX_CLIENT_UPDATES);
    Exchange::ClientResponseLFQueue client_responses(Common::ME_MAX_CLIENT_UPDATES);
    Exchange::MEMarketUpdateLFQueue market_updates(Common::ME_MAX_MARKET_UPDATES);

    Common::TradeEngineCfgHashMap ticker_cfg;
    size_t next_ticker_id = 0;
    for (int i = 3; i < argc; i += 5, ++next_ticker_id) {
        ticker_cfg.at(next_ticker_id) = {
            static_cast<Common::Qty>(std::atoi(argv[i])),
            std::atof(argv[i + 1]),
            {static_cast<Common::Qty>(std::atoi(argv[i + 2])),
             static_cast<Common::Qty>(std::atoi(argv[i + 3])),
             std::atof(argv[i + 4])}
        };
    }

    LOG_INFO(logger, "Starting Trade Engine...");
    trade_engine = new Trading::TradeEngine(client_id, algo_type, ticker_cfg,
                                            &client_requests, &client_responses, &market_updates);
    trade_engine->start();

    const std::string order_gw_ip   = "127.0.0.1";
    const std::string order_gw_iface= "lo";
    const int         order_gw_port = 12345;

    LOG_INFO(logger, "Starting Order Gateway...");
    order_gateway = new Trading::OrderGateway(client_id, &client_requests, &client_responses,
                                              order_gw_ip, order_gw_iface, order_gw_port);
    order_gateway->start();

    const std::string mkt_data_iface   = "lo";
    const std::string snapshot_ip      = "233.252.14.1";
    const int         snapshot_port    = 20000;
    const std::string incremental_ip   = "233.252.14.3";
    const int         incremental_port = 20001;

    LOG_INFO(logger, "Starting Market Data Consumer...");
    market_data_consumer = new Trading::MarketDataConsumer(client_id, &market_updates, mkt_data_iface,
                                                           snapshot_ip, snapshot_port,
                                                           incremental_ip, incremental_port);
    market_data_consumer->start();

    usleep(10 * 1000 * 1000);
    trade_engine->initLastEventTime();

    if (algo_type == Common::AlgoType::RANDOM) {
        Common::OrderId order_id = client_id * 1000;
        std::vector<Exchange::MEClientRequest> requests_vec;
        std::array<Common::Price, Common::ME_MAX_TICKERS> ticker_base_price;
        for (size_t i = 0; i < Common::ME_MAX_TICKERS; ++i)
            ticker_base_price[i] = (rand() % 100) + 100;

        for (size_t i = 0; i < 10000; ++i) {
            const Common::TickerId ticker_id = rand() % Common::ME_MAX_TICKERS;
            const Common::Price price = ticker_base_price[ticker_id] + (rand() % 10) + 1;
            const Common::Qty qty = 1 + (rand() % 100) + 1;
            const Common::Side side = (rand() % 2 ? Common::Side::BUY : Common::Side::SELL);

            Exchange::MEClientRequest new_req{Exchange::ClientRequestType::NEW, client_id, ticker_id, order_id++, side, price, qty};
            trade_engine->sendClientRequest(&new_req);
            usleep(20 * 1000);

            requests_vec.push_back(new_req);
            auto cxl = requests_vec[rand() % requests_vec.size()];
            cxl.type_ = Exchange::ClientRequestType::CANCEL;
            trade_engine->sendClientRequest(&cxl);
            usleep(20 * 1000);

            if (trade_engine->silentSeconds() >= 60) {
                LOG_INFO(logger, "Stopping early — silent for {} seconds.", trade_engine->silentSeconds());
                break;
            }
        }
    }

    while (trade_engine->silentSeconds() < 60) {
        LOG_INFO(logger, "Waiting — silent for {} seconds.", trade_engine->silentSeconds());
        using namespace std::literals::chrono_literals;
        std::this_thread::sleep_for(30s);
    }

    trade_engine->stop();
    market_data_consumer->stop();
    order_gateway->stop();

    using namespace std::literals::chrono_literals;
    std::this_thread::sleep_for(5s);

    delete trade_engine;        trade_engine         = nullptr;
    delete market_data_consumer; market_data_consumer = nullptr;
    delete order_gateway;       order_gateway        = nullptr;

    exit(EXIT_SUCCESS);
}

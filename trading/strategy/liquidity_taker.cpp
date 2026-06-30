#include "liquidity_taker.h"
#include "trade_engine.h"

namespace Trading {
    LiquidityTaker::LiquidityTaker(quill::Logger *logger, TradeEngine *trade_engine,
                                   const FeatureEngine *feature_engine,
                                   OrderManager *order_manager,
                                   const Common::TradeEngineCfgHashMap &ticker_cfg)
        : feature_engine_(feature_engine), order_manager_(order_manager),
          logger_(logger), ticker_cfg_(ticker_cfg) {
        trade_engine->algoOnOrderBookUpdate_ = [this](auto tid, auto price, auto side, auto book) {
            onOrderBookUpdate(tid, price, side, book);
        };
        trade_engine->algoOnTradeUpdate_ = [this](auto mu, auto book) { onTradeUpdate(mu, book); };
        trade_engine->algoOnOrderUpdate_ = [this](auto cr) { onOrderUpdate(cr); };
    }
}

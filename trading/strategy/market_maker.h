#pragma once

#include "common/macros.h"
#include "common/logger.h"
#include "common/perf_utils.h"

#include "order_manager.h"
#include "feature_engine.h"

namespace Trading {
    class MarketMaker {
    public:
        MarketMaker(quill::Logger *logger, TradeEngine *trade_engine, const FeatureEngine *feature_engine,
                    OrderManager *order_manager, const Common::TradeEngineCfgHashMap &ticker_cfg);

        auto onOrderBookUpdate(Common::TickerId ticker_id, Common::Price price, Common::Side side,
                               const MarketOrderBook *book) noexcept -> void {
            LOG_DEBUG(logger_, "ticker:{} price:{} side:{}", ticker_id,
                      Common::priceToString(price), Common::sideToString(side));

            const auto bbo        = book->getBBO();
            const auto fair_price = feature_engine_->getMktPrice();

            if (LIKELY(bbo->bid_price_ != Common::Price_INVALID &&
                       bbo->ask_price_ != Common::Price_INVALID &&
                       fair_price != Feature_INVALID)) {
                LOG_DEBUG(logger_, "{} fair-price:{}", bbo->toString(), fair_price);

                const auto clip      = ticker_cfg_.at(ticker_id).clip_;
                const auto threshold = ticker_cfg_.at(ticker_id).threshold_;
                const auto bid_price = bbo->bid_price_ - (fair_price - bbo->bid_price_ >= threshold ? 0 : 1);
                const auto ask_price = bbo->ask_price_ + (bbo->ask_price_ - fair_price >= threshold ? 0 : 1);

                START_MEASURE(Trading_OrderManager_moveOrders);
                order_manager_->moveOrders(ticker_id, bid_price, ask_price, clip);
                END_MEASURE(Trading_OrderManager_moveOrders, logger_);
            }
        }

        auto onTradeUpdate(const Exchange::MEMarketUpdate *mu, MarketOrderBook*) noexcept -> void {
            LOG_DEBUG(logger_, "{}", mu->toString());
        }

        auto onOrderUpdate(const Exchange::MEClientResponse *cr) noexcept -> void {
            LOG_DEBUG(logger_, "{}", cr->toString());
            START_MEASURE(Trading_OrderManager_onOrderUpdate);
            order_manager_->onOrderUpdate(cr);
            END_MEASURE(Trading_OrderManager_onOrderUpdate, logger_);
        }

        MarketMaker()                                  = delete;
        MarketMaker(const MarketMaker&)                = delete;
        MarketMaker(MarketMaker&&)                     = delete;
        MarketMaker& operator=(const MarketMaker&)     = delete;
        MarketMaker& operator=(MarketMaker&&)          = delete;

    private:
        const FeatureEngine              *feature_engine_ = nullptr;
        OrderManager                     *order_manager_  = nullptr;
        quill::Logger                    *logger_         = nullptr;
        const Common::TradeEngineCfgHashMap ticker_cfg_;
    };
}

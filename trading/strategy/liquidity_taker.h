#pragma once

#include "common/macros.h"
#include "common/logger.h"
#include "common/perf_utils.h"

#include "order_manager.h"
#include "feature_engine.h"

namespace Trading {
    class LiquidityTaker {
    public:
        LiquidityTaker(quill::Logger *logger, TradeEngine *trade_engine, const FeatureEngine *feature_engine,
                       OrderManager *order_manager, const Common::TradeEngineCfgHashMap &ticker_cfg);

        auto onOrderBookUpdate(Common::TickerId ticker_id, Common::Price price, Common::Side side,
                               MarketOrderBook*) noexcept -> void {
            LOG_DEBUG(logger_, "ticker:{} price:{} side:{}", ticker_id,
                      Common::priceToString(price), Common::sideToString(side));
        }

        auto onTradeUpdate(const Exchange::MEMarketUpdate *mu, MarketOrderBook *book) noexcept -> void {
            LOG_DEBUG(logger_, "{}", mu->toString());

            const auto bbo           = book->getBBO();
            const auto agg_qty_ratio = feature_engine_->getAggTradeQtyRatio();

            if (LIKELY(bbo->bid_price_ != Common::Price_INVALID &&
                       bbo->ask_price_ != Common::Price_INVALID &&
                       agg_qty_ratio != Feature_INVALID)) {
                LOG_DEBUG(logger_, "{} agg-qty-ratio:{}", bbo->toString(), agg_qty_ratio);

                const auto clip      = ticker_cfg_.at(mu->ticker_id_).clip_;
                const auto threshold = ticker_cfg_.at(mu->ticker_id_).threshold_;

                if (agg_qty_ratio >= threshold) {
                    START_MEASURE(Trading_OrderManager_moveOrders);
                    if (mu->side_ == Common::Side::BUY)
                        order_manager_->moveOrders(mu->ticker_id_, bbo->ask_price_, Common::Price_INVALID, clip);
                    else
                        order_manager_->moveOrders(mu->ticker_id_, Common::Price_INVALID, bbo->bid_price_, clip);
                    END_MEASURE(Trading_OrderManager_moveOrders, logger_);
                }
            }
        }

        auto onOrderUpdate(const Exchange::MEClientResponse *cr) noexcept -> void {
            LOG_DEBUG(logger_, "{}", cr->toString());
            START_MEASURE(Trading_OrderManager_onOrderUpdate);
            order_manager_->onOrderUpdate(cr);
            END_MEASURE(Trading_OrderManager_onOrderUpdate, logger_);
        }

        LiquidityTaker()                                       = delete;
        LiquidityTaker(const LiquidityTaker&)                  = delete;
        LiquidityTaker(LiquidityTaker&&)                       = delete;
        LiquidityTaker& operator=(const LiquidityTaker&)       = delete;
        LiquidityTaker& operator=(LiquidityTaker&&)            = delete;

    private:
        const FeatureEngine              *feature_engine_ = nullptr;
        OrderManager                     *order_manager_  = nullptr;
        quill::Logger                    *logger_         = nullptr;
        const Common::TradeEngineCfgHashMap ticker_cfg_;
    };
}

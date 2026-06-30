#pragma once

#include "common/macros.h"
#include "common/logger.h"

#include "market_order_book.h"
#include "exchange/market_data/market_update.h"

namespace Trading {
    constexpr auto Feature_INVALID = std::numeric_limits<double>::quiet_NaN();

    class FeatureEngine {
    public:
        explicit FeatureEngine(quill::Logger *logger) : logger_(logger) {}

        auto onOrderBookUpdate(Common::TickerId ticker_id, Common::Price price, Common::Side side,
                               MarketOrderBook *book) noexcept -> void {
            const auto bbo = book->getBBO();
            if (LIKELY(bbo->bid_price_ != Common::Price_INVALID && bbo->ask_price_ != Common::Price_INVALID)) {
                mkt_price_ = (bbo->bid_price_ * bbo->ask_qty_ + bbo->ask_price_ * bbo->bid_qty_)
                             / static_cast<double>(bbo->bid_qty_ + bbo->ask_qty_);
            }
            LOG_DEBUG(logger_, "ticker:{} price:{} side:{} mkt-price:{} agg-ratio:{}",
                      ticker_id, Common::priceToString(price), Common::sideToString(side),
                      mkt_price_, agg_trade_qty_ratio_);
        }

        auto onTradeUpdate(const Exchange::MEMarketUpdate *mu, MarketOrderBook *book) noexcept -> void {
            const auto bbo = book->getBBO();
            if (LIKELY(bbo->bid_price_ != Common::Price_INVALID && bbo->ask_price_ != Common::Price_INVALID)) {
                agg_trade_qty_ratio_ = static_cast<double>(mu->qty_) /
                    (mu->side_ == Common::Side::BUY ? bbo->ask_qty_ : bbo->bid_qty_);
            }
            LOG_DEBUG(logger_, "{} mkt-price:{} agg-ratio:{}", mu->toString(), mkt_price_, agg_trade_qty_ratio_);
        }

        auto getMktPrice() const noexcept        { return mkt_price_; }
        auto getAggTradeQtyRatio() const noexcept { return agg_trade_qty_ratio_; }

        FeatureEngine()                                    = delete;
        FeatureEngine(const FeatureEngine&)                = delete;
        FeatureEngine(FeatureEngine&&)                     = delete;
        FeatureEngine& operator=(const FeatureEngine&)     = delete;
        FeatureEngine& operator=(FeatureEngine&&)          = delete;

    private:
        quill::Logger *logger_ = nullptr;
        double mkt_price_           = Feature_INVALID;
        double agg_trade_qty_ratio_ = Feature_INVALID;
    };
}

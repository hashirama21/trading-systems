#pragma once

#include <atomic>
#include <thread>
#include <functional>

#include "common/thread_utils.h"
#include "common/time_utils.h"
#include "common/lf_queue.h"
#include "common/macros.h"
#include "common/logger.h"
#include "common/perf_utils.h"

#include "exchange/order_server/client_request.h"
#include "exchange/order_server/client_response.h"
#include "exchange/market_data/market_update.h"

#include "market_order_book.h"
#include "feature_engine.h"
#include "position_keeper.h"
#include "order_manager.h"
#include "risk_manager.h"
#include "market_maker.h"
#include "liquidity_taker.h"

namespace Trading {
    class TradeEngine {
    public:
        TradeEngine(Common::ClientId client_id, Common::AlgoType algo_type,
                    const Common::TradeEngineCfgHashMap &ticker_cfg,
                    Exchange::ClientRequestLFQueue  *client_requests,
                    Exchange::ClientResponseLFQueue *client_responses,
                    Exchange::MEMarketUpdateLFQueue *market_updates);

        ~TradeEngine();

        auto start() -> void {
            run_ = true;
            engine_thread_ = Common::createAndStartThread(-1, "Trading/TradeEngine", [this] { run(); });
            ASSERT(engine_thread_ != nullptr, "Failed to start TradeEngine thread.");
        }

        auto stop() -> void {
            while (incoming_ogw_responses_->size() || incoming_md_updates_->size()) {
                LOG_DEBUG(logger_, "Draining queues ogw:{} md:{}", incoming_ogw_responses_->size(), incoming_md_updates_->size());
                using namespace std::literals::chrono_literals;
                std::this_thread::sleep_for(10ms);
            }
            LOG_INFO(logger_, "POSITIONS\n{}", position_keeper_.toString());
            run_ = false;
        }

        auto run() noexcept -> void;
        auto sendClientRequest(const Exchange::MEClientRequest *cr) noexcept -> void;
        auto onOrderBookUpdate(Common::TickerId ticker_id, Common::Price price, Common::Side side, MarketOrderBook *book) noexcept -> void;
        auto onTradeUpdate(const Exchange::MEMarketUpdate *mu, MarketOrderBook *book) noexcept -> void;
        auto onOrderUpdate(const Exchange::MEClientResponse *cr) noexcept -> void;

        std::function<void(Common::TickerId, Common::Price, Common::Side, MarketOrderBook*)> algoOnOrderBookUpdate_;
        std::function<void(const Exchange::MEMarketUpdate*, MarketOrderBook*)>               algoOnTradeUpdate_;
        std::function<void(const Exchange::MEClientResponse*)>                               algoOnOrderUpdate_;

        auto initLastEventTime() { last_event_time_ = Common::getCurrentNanos(); }
        auto silentSeconds()     { return (Common::getCurrentNanos() - last_event_time_) / Common::NANOS_TO_SECS; }
        auto clientId() const    { return client_id_; }

        TradeEngine()                                    = delete;
        TradeEngine(const TradeEngine&)                  = delete;
        TradeEngine(TradeEngine&&)                       = delete;
        TradeEngine& operator=(const TradeEngine&)       = delete;
        TradeEngine& operator=(TradeEngine&&)            = delete;

    private:
        const Common::ClientId client_id_;

        MarketOrderBookHashMap ticker_order_book_;

        Exchange::ClientRequestLFQueue  *outgoing_ogw_requests_  = nullptr;
        Exchange::ClientResponseLFQueue *incoming_ogw_responses_  = nullptr;
        Exchange::MEMarketUpdateLFQueue *incoming_md_updates_     = nullptr;

        Common::Nanos     last_event_time_ = 0;
        std::atomic<bool> run_{false};
        std::thread*      engine_thread_ = nullptr;
        quill::Logger*    logger_        = nullptr;

        FeatureEngine  feature_engine_;
        PositionKeeper position_keeper_;
        OrderManager   order_manager_;
        RiskManager    risk_manager_;

        MarketMaker    *mm_algo_    = nullptr;
        LiquidityTaker *taker_algo_ = nullptr;

        auto defaultAlgoOnOrderBookUpdate(Common::TickerId tid, Common::Price price, Common::Side side, MarketOrderBook*) noexcept {
            LOG_DEBUG(logger_, "ticker:{} price:{} side:{}", tid, Common::priceToString(price), Common::sideToString(side));
        }
        auto defaultAlgoOnTradeUpdate(const Exchange::MEMarketUpdate *mu, MarketOrderBook*) noexcept {
            LOG_DEBUG(logger_, "{}", mu->toString());
        }
        auto defaultAlgoOnOrderUpdate(const Exchange::MEClientResponse *cr) noexcept {
            LOG_DEBUG(logger_, "{}", cr->toString());
        }
    };
}

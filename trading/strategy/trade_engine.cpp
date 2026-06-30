#include "trade_engine.h"

using namespace Common;

namespace Trading {
    TradeEngine::TradeEngine(ClientId client_id, AlgoType algo_type,
                             const TradeEngineCfgHashMap &ticker_cfg,
                             Exchange::ClientRequestLFQueue  *client_requests,
                             Exchange::ClientResponseLFQueue *client_responses,
                             Exchange::MEMarketUpdateLFQueue *market_updates)
        : client_id_(client_id),
          outgoing_ogw_requests_(client_requests),
          incoming_ogw_responses_(client_responses),
          incoming_md_updates_(market_updates),
          logger_(Common::createLogger("TradeEngine_" + std::to_string(client_id),
                                       "trading_engine_" + std::to_string(client_id) + ".log")),
          feature_engine_(logger_),
          position_keeper_(logger_),
          order_manager_(logger_, this, risk_manager_),
          risk_manager_(logger_, &position_keeper_, ticker_cfg) {
        for (size_t i = 0; i < ticker_order_book_.size(); ++i) {
            ticker_order_book_[i] = new MarketOrderBook(i, logger_);
            ticker_order_book_[i]->setTradeEngine(this);
        }

        algoOnOrderBookUpdate_ = [this](auto tid, auto price, auto side, auto book) {
            defaultAlgoOnOrderBookUpdate(tid, price, side, book);
        };
        algoOnTradeUpdate_ = [this](auto mu, auto book) { defaultAlgoOnTradeUpdate(mu, book); };
        algoOnOrderUpdate_ = [this](auto cr) { defaultAlgoOnOrderUpdate(cr); };

        if (algo_type == AlgoType::MAKER)
            mm_algo_ = new MarketMaker(logger_, this, &feature_engine_, &order_manager_, ticker_cfg);
        else if (algo_type == AlgoType::TAKER)
            taker_algo_ = new LiquidityTaker(logger_, this, &feature_engine_, &order_manager_, ticker_cfg);

        for (TickerId i = 0; i < ticker_cfg.size(); ++i)
            LOG_INFO(logger_, "Initialized {} Ticker:{} {}", algoTypeToString(algo_type), i, ticker_cfg.at(i).toString());
    }

    TradeEngine::~TradeEngine() {
        run_ = false;
        if (engine_thread_) {
            engine_thread_->join();
            delete engine_thread_;
            engine_thread_ = nullptr;
        }
        delete mm_algo_;    mm_algo_    = nullptr;
        delete taker_algo_; taker_algo_ = nullptr;
        for (auto &ob : ticker_order_book_) { delete ob; ob = nullptr; }
        outgoing_ogw_requests_  = nullptr;
        incoming_ogw_responses_ = nullptr;
        incoming_md_updates_    = nullptr;
    }

    auto TradeEngine::sendClientRequest(const Exchange::MEClientRequest *cr) noexcept -> void {
        LOG_DEBUG(logger_, "Sending {}", cr->toString());
        auto next_write = outgoing_ogw_requests_->getNextToWriteTo();
        *next_write = *cr;
        outgoing_ogw_requests_->updateWriteIndex();
        TTT_MEASURE(T10_TradeEngine_LFQueue_write, logger_);
    }

    auto TradeEngine::run() noexcept -> void {
        LOG_INFO(logger_, "TradeEngine running");
        while (run_) {
            for (auto cr = incoming_ogw_responses_->getNextToRead(); cr; cr = incoming_ogw_responses_->getNextToRead()) {
                TTT_MEASURE(T9t_TradeEngine_LFQueue_read, logger_);
                LOG_DEBUG(logger_, "Processing {}", cr->toString());
                onOrderUpdate(cr);
                incoming_ogw_responses_->updateReadIndex();
                last_event_time_ = getCurrentNanos();
            }
            for (auto mu = incoming_md_updates_->getNextToRead(); mu; mu = incoming_md_updates_->getNextToRead()) {
                TTT_MEASURE(T9_TradeEngine_LFQueue_read, logger_);
                LOG_DEBUG(logger_, "Processing {}", mu->toString());
                ASSERT(mu->ticker_id_ < ticker_order_book_.size(),
                       "Unknown ticker-id:" + mu->toString());
                ticker_order_book_[mu->ticker_id_]->onMarketUpdate(mu);
                incoming_md_updates_->updateReadIndex();
                last_event_time_ = getCurrentNanos();
            }
        }
    }

    auto TradeEngine::onOrderBookUpdate(TickerId ticker_id, Price price, Side side, MarketOrderBook *book) noexcept -> void {
        LOG_DEBUG(logger_, "ticker:{} price:{} side:{}", ticker_id, priceToString(price), sideToString(side));
        auto bbo = book->getBBO();
        START_MEASURE(Trading_PositionKeeper_updateBBO);
        position_keeper_.updateBBO(ticker_id, bbo);
        END_MEASURE(Trading_PositionKeeper_updateBBO, logger_);
        START_MEASURE(Trading_FeatureEngine_onOrderBookUpdate);
        feature_engine_.onOrderBookUpdate(ticker_id, price, side, book);
        END_MEASURE(Trading_FeatureEngine_onOrderBookUpdate, logger_);
        START_MEASURE(Trading_TradeEngine_algoOnOrderBookUpdate_);
        algoOnOrderBookUpdate_(ticker_id, price, side, book);
        END_MEASURE(Trading_TradeEngine_algoOnOrderBookUpdate_, logger_);
    }

    auto TradeEngine::onTradeUpdate(const Exchange::MEMarketUpdate *mu, MarketOrderBook *book) noexcept -> void {
        LOG_DEBUG(logger_, "{}", mu->toString());
        START_MEASURE(Trading_FeatureEngine_onTradeUpdate);
        feature_engine_.onTradeUpdate(mu, book);
        END_MEASURE(Trading_FeatureEngine_onTradeUpdate, logger_);
        START_MEASURE(Trading_TradeEngine_algoOnTradeUpdate_);
        algoOnTradeUpdate_(mu, book);
        END_MEASURE(Trading_TradeEngine_algoOnTradeUpdate_, logger_);
    }

    auto TradeEngine::onOrderUpdate(const Exchange::MEClientResponse *cr) noexcept -> void {
        LOG_DEBUG(logger_, "{}", cr->toString());
        if (UNLIKELY(cr->type_ == Exchange::ClientResponseType::FILLED)) {
            START_MEASURE(Trading_PositionKeeper_addFill);
            position_keeper_.addFill(cr);
            END_MEASURE(Trading_PositionKeeper_addFill, logger_);
        }
        START_MEASURE(Trading_TradeEngine_algoOnOrderUpdate_);
        algoOnOrderUpdate_(cr);
        END_MEASURE(Trading_TradeEngine_algoOnOrderUpdate_, logger_);
    }
}

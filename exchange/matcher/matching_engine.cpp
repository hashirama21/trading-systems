#include "matching_engine.h"

namespace Exchange {
    MatchingEngine::MatchingEngine(ClientRequestLFQueue *client_requests,
                                   ClientResponseLFQueue *client_responses,
                                   MEMarketUpdateLFQueue *market_updates)
        : incoming_requests_(client_requests),
          outgoing_ogw_responses_(client_responses),
          outgoing_md_updates_(market_updates),
          logger_(Common::createLogger("MatchingEngine", "exchange_matching_engine.log")) {
        for (size_t i = 0; i < ticker_order_book_.size(); ++i)
            ticker_order_book_[i] = new MEOrderBook(i, logger_, this);
    }

    MatchingEngine::~MatchingEngine() {
        stop();
        if (engine_thread_) {
            engine_thread_->join();
            delete engine_thread_;
            engine_thread_ = nullptr;
        }
        for (auto &ob : ticker_order_book_) {
            delete ob;
            ob = nullptr;
        }
        incoming_requests_      = nullptr;
        outgoing_ogw_responses_ = nullptr;
        outgoing_md_updates_    = nullptr;
    }

    auto MatchingEngine::start() -> void {
        run_ = true;
        engine_thread_ = Common::createAndStartThread(-1, "Exchange/MatchingEngine", [this]() { run(); });
        ASSERT(engine_thread_ != nullptr, "Failed to start MatchingEngine thread.");
    }

    auto MatchingEngine::stop() -> void {
        run_ = false;
    }
}

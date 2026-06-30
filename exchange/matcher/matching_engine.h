#pragma once

#include <atomic>
#include <thread>

#include "common/thread_utils.h"
#include "common/lf_queue.h"
#include "common/macros.h"
#include "common/logger.h"
#include "common/perf_utils.h"

#include "order_server/client_request.h"
#include "order_server/client_response.h"
#include "market_data/market_update.h"

#include "me_order_book.h"

namespace Exchange {
    class MatchingEngine final {
    public:
        MatchingEngine(ClientRequestLFQueue *client_requests,
                       ClientResponseLFQueue *client_responses,
                       MEMarketUpdateLFQueue *market_updates);

        ~MatchingEngine();

        auto start() -> void;
        auto stop() -> void;

        auto processClientRequest(const MEClientRequest *client_request) noexcept {
            auto order_book = ticker_order_book_[client_request->ticker_id_];
            switch (client_request->type_) {
                case ClientRequestType::NEW: {
                    START_MEASURE(Exchange_MEOrderBook_add);
                    order_book->add(client_request->client_id_, client_request->order_id_,
                                    client_request->ticker_id_, client_request->side_,
                                    client_request->price_, client_request->qty_);
                    END_MEASURE(Exchange_MEOrderBook_add, logger_);
                    break;
                }
                case ClientRequestType::CANCEL: {
                    START_MEASURE(Exchange_MEOrderBook_cancel);
                    order_book->cancel(client_request->client_id_, client_request->order_id_,
                                       client_request->ticker_id_);
                    END_MEASURE(Exchange_MEOrderBook_cancel, logger_);
                    break;
                }
                default:
                    FATAL("Received invalid client-request-type:" + clientRequestTypeToString(client_request->type_));
            }
        }

        auto sendClientResponse(const MEClientResponse *client_response) noexcept {
            LOG_DEBUG(logger_, "Sending {}", client_response->toString());
            auto next_write = outgoing_ogw_responses_->getNextToWriteTo();
            *next_write = *client_response;
            outgoing_ogw_responses_->updateWriteIndex();
            TTT_MEASURE(T4t_MatchingEngine_LFQueue_write, logger_);
        }

        auto sendMarketUpdate(const MEMarketUpdate *market_update) noexcept {
            LOG_DEBUG(logger_, "Sending {}", market_update->toString());
            auto next_write = outgoing_md_updates_->getNextToWriteTo();
            *next_write = *market_update;
            outgoing_md_updates_->updateWriteIndex();
            TTT_MEASURE(T4_MatchingEngine_LFQueue_write, logger_);
        }

        auto run() noexcept {
            LOG_INFO(logger_, "MatchingEngine running");
            while (run_) {
                const auto me_client_request = incoming_requests_->getNextToRead();
                if (LIKELY(me_client_request)) {
                    TTT_MEASURE(T3_MatchingEngine_LFQueue_read, logger_);
                    LOG_DEBUG(logger_, "Processing {}", me_client_request->toString());
                    START_MEASURE(Exchange_MatchingEngine_processClientRequest);
                    processClientRequest(me_client_request);
                    END_MEASURE(Exchange_MatchingEngine_processClientRequest, logger_);
                    incoming_requests_->updateReadIndex();
                }
            }
        }

        MatchingEngine()                                   = delete;
        MatchingEngine(const MatchingEngine&)              = delete;
        MatchingEngine(MatchingEngine&&)                   = delete;
        MatchingEngine& operator=(const MatchingEngine&)   = delete;
        MatchingEngine& operator=(MatchingEngine&&)        = delete;

    private:
        OrderBookHashMap ticker_order_book_;

        ClientRequestLFQueue  *incoming_requests_     = nullptr;
        ClientResponseLFQueue *outgoing_ogw_responses_= nullptr;
        MEMarketUpdateLFQueue *outgoing_md_updates_   = nullptr;

        std::atomic<bool> run_{false};
        std::thread*      engine_thread_ = nullptr;
        quill::Logger*    logger_ = nullptr;
    };
}

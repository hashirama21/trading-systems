#pragma once

#include "common/thread_utils.h"
#include "common/macros.h"
#include "common/logger.h"
#include "common/perf_utils.h"

#include "order_server/client_request.h"

namespace Exchange {
    constexpr size_t ME_MAX_PENDING_REQUESTS = 1024;

    class FIFOSequencer {
    public:
        FIFOSequencer(ClientRequestLFQueue *client_requests, quill::Logger *logger)
            : incoming_requests_(client_requests), logger_(logger) {}

        auto addClientRequest(Common::Nanos rx_time, const MEClientRequest &request) {
            if (pending_size_ >= pending_client_requests_.size())
                FATAL("Too many pending requests");

            const RecvTimeClientRequest entry{rx_time, request};
            size_t i = pending_size_;
            while (i > 0 && pending_client_requests_.at(i - 1).recv_time_ > rx_time) {
                pending_client_requests_.at(i) = pending_client_requests_.at(i - 1);
                --i;
            }
            pending_client_requests_.at(i) = entry;
            ++pending_size_;
        }

        auto sequenceAndPublish() {
            if (UNLIKELY(!pending_size_)) return;

            LOG_DEBUG(logger_, "Processing {} requests.", pending_size_);

            for (size_t i = 0; i < pending_size_; ++i) {
                const auto &entry = pending_client_requests_.at(i);
                LOG_DEBUG(logger_, "Writing RX:{} Req:{} to FIFO.", entry.recv_time_, entry.request_.toString());

                auto next_write = incoming_requests_->getNextToWriteTo();
                *next_write = entry.request_;
                incoming_requests_->updateWriteIndex();
                TTT_MEASURE(T2_OrderServer_LFQueue_write, logger_);
            }
            pending_size_ = 0;
        }

        FIFOSequencer()                                    = delete;
        FIFOSequencer(const FIFOSequencer&)                = delete;
        FIFOSequencer(FIFOSequencer&&)                     = delete;
        FIFOSequencer& operator=(const FIFOSequencer&)     = delete;
        FIFOSequencer& operator=(FIFOSequencer&&)          = delete;

    private:
        ClientRequestLFQueue *incoming_requests_ = nullptr;
        quill::Logger        *logger_            = nullptr;

        struct RecvTimeClientRequest {
            Common::Nanos   recv_time_ = 0;
            MEClientRequest request_;

            auto operator<(const RecvTimeClientRequest &rhs) const {
                return recv_time_ < rhs.recv_time_;
            }
        };

        std::array<RecvTimeClientRequest, ME_MAX_PENDING_REQUESTS> pending_client_requests_;
        size_t pending_size_ = 0;
    };
}

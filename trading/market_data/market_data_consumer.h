#pragma once

#include <functional>
#include <map>
#include <atomic>
#include <thread>

#include "common/thread_utils.h"
#include "common/lf_queue.h"
#include "common/macros.h"
#include "common/mcast_socket.h"
#include "common/logger.h"
#include "common/perf_utils.h"

#include "exchange/market_data/market_update.h"

namespace Trading {
    class MarketDataConsumer {
    public:
        MarketDataConsumer(Common::ClientId client_id, Exchange::MEMarketUpdateLFQueue *market_updates,
                           const std::string &iface, const std::string &snapshot_ip, int snapshot_port,
                           const std::string &incremental_ip, int incremental_port);

        ~MarketDataConsumer() {
            stop();
            if (consumer_thread_) {
                consumer_thread_->join();
                delete consumer_thread_;
                consumer_thread_ = nullptr;
            }
        }

        auto start() {
            run_ = true;
            consumer_thread_ = Common::createAndStartThread(-1, "Trading/MarketDataConsumer",
                                                            [this]() { run(); });
            ASSERT(consumer_thread_ != nullptr, "Failed to start MarketData thread.");
        }

        auto stop() -> void { run_ = false; }

        MarketDataConsumer()                                       = delete;
        MarketDataConsumer(const MarketDataConsumer&)              = delete;
        MarketDataConsumer(MarketDataConsumer&&)                   = delete;
        MarketDataConsumer& operator=(const MarketDataConsumer&)   = delete;
        MarketDataConsumer& operator=(MarketDataConsumer&&)        = delete;

    private:
        size_t next_exp_inc_seq_num_ = 1;

        Exchange::MEMarketUpdateLFQueue *incoming_md_updates_ = nullptr;

        std::atomic<bool> run_{false};
        std::thread*      consumer_thread_ = nullptr;
        quill::Logger*    logger_          = nullptr;

        Common::McastSocket incremental_mcast_socket_, snapshot_mcast_socket_;

        bool in_recovery_ = false;

        const std::string iface_, snapshot_ip_;
        const int         snapshot_port_;

        using QueuedMarketUpdates = std::map<size_t, Exchange::MEMarketUpdate>;
        QueuedMarketUpdates snapshot_queued_msgs_, incremental_queued_msgs_;

        auto run() noexcept -> void;
        auto recvCallback(Common::McastSocket *socket) noexcept -> void;
        auto queueMessage(bool is_snapshot, const Exchange::MDPMarketUpdate *request);
        auto startSnapshotSync() -> void;
        auto checkSnapshotSync() -> void;
    };
}

#pragma once

#include <atomic>
#include <thread>

#include "common/logger.h"
#include "common/perf_utils.h"

#include "market_data/snapshot_synthesizer.h"

namespace Exchange {
    class MarketDataPublisher {
    public:
        MarketDataPublisher(MEMarketUpdateLFQueue *market_updates, const std::string &iface,
                            const std::string &snapshot_ip, int snapshot_port,
                            const std::string &incremental_ip, int incremental_port);

        ~MarketDataPublisher() {
            stop();
            if (publisher_thread_) {
                publisher_thread_->join();
                delete publisher_thread_;
                publisher_thread_ = nullptr;
            }
            delete snapshot_synthesizer_;
            snapshot_synthesizer_ = nullptr;
        }

        auto start() {
            run_ = true;
            publisher_thread_ = Common::createAndStartThread(-1, "Exchange/MarketDataPublisher",
                                                             [this]() { run(); });
            ASSERT(publisher_thread_ != nullptr, "Failed to start MarketData thread.");
            snapshot_synthesizer_->start();
        }

        auto stop() -> void {
            run_ = false;
            if (snapshot_synthesizer_) snapshot_synthesizer_->stop();
        }

        auto run() noexcept -> void;

        MarketDataPublisher()                                        = delete;
        MarketDataPublisher(const MarketDataPublisher&)              = delete;
        MarketDataPublisher(MarketDataPublisher&&)                   = delete;
        MarketDataPublisher& operator=(const MarketDataPublisher&)   = delete;
        MarketDataPublisher& operator=(MarketDataPublisher&&)        = delete;

    private:
        size_t next_inc_seq_num_ = 1;

        MEMarketUpdateLFQueue  *outgoing_md_updates_ = nullptr;
        MDPMarketUpdateLFQueue  snapshot_md_updates_;

        std::atomic<bool> run_{false};
        std::thread*      publisher_thread_ = nullptr;
        quill::Logger*    logger_           = nullptr;

        Common::McastSocket       incremental_socket_;
        SnapshotSynthesizer      *snapshot_synthesizer_ = nullptr;
    };
}

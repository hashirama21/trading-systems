#pragma once

#include <unordered_map>
#include <atomic>
#include <thread>

#include "common/types.h"
#include "common/thread_utils.h"
#include "common/lf_queue.h"
#include "common/macros.h"
#include "common/mcast_socket.h"
#include "common/mem_pool.h"
#include "common/logger.h"

#include "market_data/market_update.h"
#include "matcher/me_order.h"

namespace Exchange {
    class SnapshotSynthesizer {
    public:
        SnapshotSynthesizer(MDPMarketUpdateLFQueue *market_updates, const std::string &iface,
                            const std::string &snapshot_ip, int snapshot_port);
        ~SnapshotSynthesizer();

        auto start() -> void;
        auto stop() -> void;
        auto addToSnapshot(const MDPMarketUpdate *market_update);
        auto publishSnapshot();
        auto run() -> void;

        SnapshotSynthesizer()                                      = delete;
        SnapshotSynthesizer(const SnapshotSynthesizer&)            = delete;
        SnapshotSynthesizer(SnapshotSynthesizer&&)                 = delete;
        SnapshotSynthesizer& operator=(const SnapshotSynthesizer&) = delete;
        SnapshotSynthesizer& operator=(SnapshotSynthesizer&&)      = delete;

    private:
        MDPMarketUpdateLFQueue *snapshot_md_updates_ = nullptr;

        quill::Logger*    logger_  = nullptr;
        std::atomic<bool> run_{false};
        std::thread*      synth_thread_ = nullptr;

        Common::McastSocket snapshot_socket_;

        std::array<std::unordered_map<Common::OrderId, MEMarketUpdate*>, Common::ME_MAX_TICKERS> ticker_orders_;
        size_t       last_inc_seq_num_   = 0;
        Common::Nanos last_snapshot_time_ = 0;

        Common::MemPool<MEMarketUpdate> order_pool_;
    };
}

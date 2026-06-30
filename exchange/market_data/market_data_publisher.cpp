#include "market_data_publisher.h"

namespace Exchange {
    MarketDataPublisher::MarketDataPublisher(MEMarketUpdateLFQueue *market_updates, const std::string &iface,
                                             const std::string &snapshot_ip, int snapshot_port,
                                             const std::string &incremental_ip, int incremental_port)
        : outgoing_md_updates_(market_updates),
          snapshot_md_updates_(Common::ME_MAX_MARKET_UPDATES),
          logger_(Common::createLogger("MarketDataPublisher", "exchange_market_data_publisher.log")),
          incremental_socket_(logger_) {
        ASSERT(incremental_socket_.init(incremental_ip, iface, incremental_port, false) >= 0,
               "Unable to create incremental mcast socket. error:" + std::string(std::strerror(errno)));
        snapshot_synthesizer_ = new SnapshotSynthesizer(&snapshot_md_updates_, iface, snapshot_ip, snapshot_port);
    }

    auto MarketDataPublisher::run() noexcept -> void {
        LOG_INFO(logger_, "MarketDataPublisher running");
        while (run_) {
            for (auto mu = outgoing_md_updates_->getNextToRead();
                 outgoing_md_updates_->size() && mu;
                 mu = outgoing_md_updates_->getNextToRead()) {
                TTT_MEASURE(T5_MarketDataPublisher_LFQueue_read, logger_);
                LOG_DEBUG(logger_, "Sending seq:{} {}", next_inc_seq_num_, mu->toString());

                START_MEASURE(Exchange_McastSocket_send);
                incremental_socket_.send(&next_inc_seq_num_, sizeof(next_inc_seq_num_));
                incremental_socket_.send(mu, sizeof(MEMarketUpdate));
                END_MEASURE(Exchange_McastSocket_send, logger_);

                outgoing_md_updates_->updateReadIndex();
                TTT_MEASURE(T6_MarketDataPublisher_UDP_write, logger_);

                auto next_write = snapshot_md_updates_.getNextToWriteTo();
                next_write->seq_num_         = next_inc_seq_num_;
                next_write->me_market_update_ = *mu;
                snapshot_md_updates_.updateWriteIndex();

                ++next_inc_seq_num_;
            }
            incremental_socket_.sendAndRecv();
        }
    }
}

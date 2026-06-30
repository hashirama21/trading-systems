#include "snapshot_synthesizer.h"

using namespace Common;

namespace Exchange {
    SnapshotSynthesizer::SnapshotSynthesizer(MDPMarketUpdateLFQueue *market_updates, const std::string &iface,
                                             const std::string &snapshot_ip, int snapshot_port)
        : snapshot_md_updates_(market_updates),
          logger_(Common::createLogger("SnapshotSynthesizer", "exchange_snapshot_synthesizer.log")),
          snapshot_socket_(logger_),
          order_pool_(ME_MAX_ORDER_IDS) {
        ASSERT(snapshot_socket_.init(snapshot_ip, iface, snapshot_port, false) >= 0,
               "Unable to create snapshot mcast socket. error:" + std::string(std::strerror(errno)));
    }

    SnapshotSynthesizer::~SnapshotSynthesizer() {
        stop();
        if (synth_thread_) {
            synth_thread_->join();
            delete synth_thread_;
            synth_thread_ = nullptr;
        }
    }

    auto SnapshotSynthesizer::start() -> void {
        run_ = true;
        synth_thread_ = Common::createAndStartThread(-1, "Exchange/SnapshotSynthesizer", [this]() { run(); });
        ASSERT(synth_thread_ != nullptr, "Failed to start SnapshotSynthesizer thread.");
    }

    auto SnapshotSynthesizer::stop() -> void {
        run_ = false;
    }

    auto SnapshotSynthesizer::addToSnapshot(const MDPMarketUpdate *market_update) {
        const auto &mu = market_update->me_market_update_;
        auto &orders   = ticker_orders_.at(mu.ticker_id_);

        switch (mu.type_) {
            case MarketUpdateType::ADD: {
                ASSERT(orders.find(mu.order_id_) == orders.end(),
                       "Received ADD but order already exists:" + mu.toString());
                orders[mu.order_id_] = order_pool_.allocate(mu);
                break;
            }
            case MarketUpdateType::MODIFY: {
                auto it = orders.find(mu.order_id_);
                ASSERT(it != orders.end(), "Received MODIFY but order does not exist:" + mu.toString());
                it->second->qty_   = mu.qty_;
                it->second->price_ = mu.price_;
                break;
            }
            case MarketUpdateType::CANCEL: {
                auto it = orders.find(mu.order_id_);
                ASSERT(it != orders.end(), "Received CANCEL but order does not exist:" + mu.toString());
                order_pool_.deallocate(it->second);
                orders.erase(it);
                break;
            }
            default:
                break;
        }

        ASSERT(market_update->seq_num_ == last_inc_seq_num_ + 1,
               "Expected incremental seq_nums to increase.");
        last_inc_seq_num_ = market_update->seq_num_;
    }

    auto SnapshotSynthesizer::publishSnapshot() {
        size_t snapshot_size = 0;

        const MDPMarketUpdate start{snapshot_size++, {MarketUpdateType::SNAPSHOT_START, last_inc_seq_num_}};
        LOG_DEBUG(logger_, "{}", start.toString());
        snapshot_socket_.send(&start, sizeof(MDPMarketUpdate));

        for (size_t ticker_id = 0; ticker_id < ticker_orders_.size(); ++ticker_id) {
            const auto &orders = ticker_orders_.at(ticker_id);

            MEMarketUpdate clear_mu;
            clear_mu.type_      = MarketUpdateType::CLEAR;
            clear_mu.ticker_id_ = ticker_id;
            const MDPMarketUpdate clear{snapshot_size++, clear_mu};
            LOG_DEBUG(logger_, "{}", clear.toString());
            snapshot_socket_.send(&clear, sizeof(MDPMarketUpdate));

            for (const auto &[order_id, order] : orders) {
                if (order) {
                    const MDPMarketUpdate mu{snapshot_size++, *order};
                    LOG_DEBUG(logger_, "{}", mu.toString());
                    snapshot_socket_.send(&mu, sizeof(MDPMarketUpdate));
                    snapshot_socket_.sendAndRecv();
                }
            }
        }

        const MDPMarketUpdate end{snapshot_size++, {MarketUpdateType::SNAPSHOT_END, last_inc_seq_num_}};
        LOG_DEBUG(logger_, "{}", end.toString());
        snapshot_socket_.send(&end, sizeof(MDPMarketUpdate));
        snapshot_socket_.sendAndRecv();

        LOG_DEBUG(logger_, "Published snapshot of {} orders.", snapshot_size - 1);
    }

    auto SnapshotSynthesizer::run() -> void {
        LOG_INFO(logger_, "SnapshotSynthesizer running");
        while (run_) {
            for (auto mu = snapshot_md_updates_->getNextToRead();
                 snapshot_md_updates_->size() && mu;
                 mu = snapshot_md_updates_->getNextToRead()) {
                LOG_DEBUG(logger_, "Processing {}", mu->toString());
                addToSnapshot(mu);
                snapshot_md_updates_->updateReadIndex();
            }

            if (getCurrentNanos() - last_snapshot_time_ > 60 * NANOS_TO_SECS) {
                last_snapshot_time_ = getCurrentNanos();
                publishSnapshot();
            }
        }
    }
}

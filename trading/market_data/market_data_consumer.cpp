#include "market_data_consumer.h"

namespace Trading {
    MarketDataConsumer::MarketDataConsumer(Common::ClientId client_id,
                                           Exchange::MEMarketUpdateLFQueue *market_updates,
                                           const std::string &iface,
                                           const std::string &snapshot_ip, int snapshot_port,
                                           const std::string &incremental_ip, int incremental_port)
        : incoming_md_updates_(market_updates),
          logger_(Common::createLogger("MarketDataConsumer_" + std::to_string(client_id),
                                       "trading_market_data_consumer_" + std::to_string(client_id) + ".log")),
          incremental_mcast_socket_(logger_),
          snapshot_mcast_socket_(logger_),
          iface_(iface), snapshot_ip_(snapshot_ip), snapshot_port_(snapshot_port) {
        auto recv_cb = [this](auto socket) { recvCallback(socket); };

        incremental_mcast_socket_.recv_callback_ = recv_cb;
        ASSERT(incremental_mcast_socket_.init(incremental_ip, iface, incremental_port, true) >= 0,
               "Unable to create incremental mcast socket. error:" + std::string(std::strerror(errno)));
        ASSERT(incremental_mcast_socket_.join(incremental_ip),
               "Join failed on:" + std::to_string(incremental_mcast_socket_.socket_fd_) +
               " error:" + std::string(std::strerror(errno)));

        snapshot_mcast_socket_.recv_callback_ = recv_cb;
    }

    auto MarketDataConsumer::run() noexcept -> void {
        LOG_INFO(logger_, "MarketDataConsumer running");
        while (run_) {
            incremental_mcast_socket_.sendAndRecv();
            snapshot_mcast_socket_.sendAndRecv();
        }
    }

    auto MarketDataConsumer::startSnapshotSync() -> void {
        snapshot_queued_msgs_.clear();
        incremental_queued_msgs_.clear();
        ASSERT(snapshot_mcast_socket_.init(snapshot_ip_, iface_, snapshot_port_, true) >= 0,
               "Unable to create snapshot mcast socket. error:" + std::string(std::strerror(errno)));
        ASSERT(snapshot_mcast_socket_.join(snapshot_ip_),
               "Join failed on:" + std::to_string(snapshot_mcast_socket_.socket_fd_) +
               " error:" + std::string(std::strerror(errno)));
    }

    auto MarketDataConsumer::checkSnapshotSync() -> void {
        if (snapshot_queued_msgs_.empty()) return;

        const auto &first = snapshot_queued_msgs_.begin()->second;
        if (first.type_ != Exchange::MarketUpdateType::SNAPSHOT_START) {
            LOG_DEBUG(logger_, "No SNAPSHOT_START yet.");
            snapshot_queued_msgs_.clear();
            return;
        }

        std::vector<Exchange::MEMarketUpdate> final_events;
        bool   have_complete_snapshot = true;
        size_t next_snapshot_seq = 0;
        for (auto &[seq, mu] : snapshot_queued_msgs_) {
            LOG_DEBUG(logger_, "{} => {}", seq, mu.toString());
            if (seq != next_snapshot_seq) {
                have_complete_snapshot = false;
                LOG_DEBUG(logger_, "Gap in snapshot: expected:{} found:{} {}", next_snapshot_seq, seq, mu.toString());
                break;
            }
            if (mu.type_ != Exchange::MarketUpdateType::SNAPSHOT_START &&
                mu.type_ != Exchange::MarketUpdateType::SNAPSHOT_END)
                final_events.push_back(mu);
            ++next_snapshot_seq;
        }

        if (!have_complete_snapshot) {
            LOG_DEBUG(logger_, "Gaps in snapshot stream.");
            snapshot_queued_msgs_.clear();
            return;
        }

        const auto &last = snapshot_queued_msgs_.rbegin()->second;
        if (last.type_ != Exchange::MarketUpdateType::SNAPSHOT_END) {
            LOG_DEBUG(logger_, "No SNAPSHOT_END yet.");
            return;
        }

        bool   have_complete_incremental = true;
        size_t num_incrementals = 0;
        next_exp_inc_seq_num_ = last.order_id_ + 1;
        for (auto it = incremental_queued_msgs_.begin(); it != incremental_queued_msgs_.end(); ++it) {
            LOG_DEBUG(logger_, "next_exp:{} seq:{} {}", next_exp_inc_seq_num_, it->first, it->second.toString());
            if (it->first < next_exp_inc_seq_num_) continue;
            if (it->first != next_exp_inc_seq_num_) {
                LOG_DEBUG(logger_, "Gap in incremental: expected:{} found:{} {}", next_exp_inc_seq_num_, it->first, it->second.toString());
                have_complete_incremental = false;
                break;
            }
            if (it->second.type_ != Exchange::MarketUpdateType::SNAPSHOT_START &&
                it->second.type_ != Exchange::MarketUpdateType::SNAPSHOT_END)
                final_events.push_back(it->second);
            ++next_exp_inc_seq_num_;
            ++num_incrementals;
        }

        if (!have_complete_incremental) {
            LOG_DEBUG(logger_, "Gaps in incremental queue.");
            snapshot_queued_msgs_.clear();
            return;
        }

        for (const auto &mu : final_events) {
            auto next_write = incoming_md_updates_->getNextToWriteTo();
            *next_write = mu;
            incoming_md_updates_->updateWriteIndex();
        }

        LOG_INFO(logger_, "Recovered {} snapshot and {} incremental orders.",
                 snapshot_queued_msgs_.size() - 2, num_incrementals);

        snapshot_queued_msgs_.clear();
        incremental_queued_msgs_.clear();
        in_recovery_ = false;
        snapshot_mcast_socket_.leave(snapshot_ip_, snapshot_port_);
    }

    auto MarketDataConsumer::queueMessage(bool is_snapshot, const Exchange::MDPMarketUpdate *request) {
        if (is_snapshot) {
            if (snapshot_queued_msgs_.find(request->seq_num_) != snapshot_queued_msgs_.end()) {
                LOG_DEBUG(logger_, "Duplicate on snapshot socket: {}", request->toString());
                snapshot_queued_msgs_.clear();
            }
            snapshot_queued_msgs_[request->seq_num_] = request->me_market_update_;
        } else {
            incremental_queued_msgs_[request->seq_num_] = request->me_market_update_;
        }
        LOG_DEBUG(logger_, "snap:{} inc:{} {} => {}", snapshot_queued_msgs_.size(),
                  incremental_queued_msgs_.size(), request->seq_num_, request->toString());
        checkSnapshotSync();
    }

    auto MarketDataConsumer::recvCallback(Common::McastSocket *socket) noexcept -> void {
        TTT_MEASURE(T7_MarketDataConsumer_UDP_read, logger_);
        START_MEASURE(Trading_MarketDataConsumer_recvCallback);

        const auto is_snapshot = (socket->socket_fd_ == snapshot_mcast_socket_.socket_fd_);
        if (UNLIKELY(is_snapshot && !in_recovery_)) {
            socket->next_rcv_valid_index_ = 0;
            LOG_DEBUG(logger_, "Not expecting snapshot messages.");
            return;
        }

        if (socket->next_rcv_valid_index_ >= sizeof(Exchange::MDPMarketUpdate)) {
            size_t i = 0;
            for (; i + sizeof(Exchange::MDPMarketUpdate) <= socket->next_rcv_valid_index_;
                 i += sizeof(Exchange::MDPMarketUpdate)) {
                auto request = reinterpret_cast<const Exchange::MDPMarketUpdate*>(socket->inbound_data_.data() + i);
                LOG_DEBUG(logger_, "Received {} socket len:{} {}", (is_snapshot ? "snapshot" : "incremental"),
                          sizeof(Exchange::MDPMarketUpdate), request->toString());

                const bool already_in_recovery = in_recovery_;
                in_recovery_ = (already_in_recovery || request->seq_num_ != next_exp_inc_seq_num_);

                if (UNLIKELY(in_recovery_)) {
                    if (UNLIKELY(!already_in_recovery)) {
                        LOG_DEBUG(logger_, "Packet drop on {} socket. expected:{} got:{}", (is_snapshot ? "snapshot" : "incremental"),
                                  next_exp_inc_seq_num_, request->seq_num_);
                        startSnapshotSync();
                    }
                    queueMessage(is_snapshot, request);
                } else if (!is_snapshot) {
                    LOG_DEBUG(logger_, "{}", request->toString());
                    ++next_exp_inc_seq_num_;
                    auto next_write = incoming_md_updates_->getNextToWriteTo();
                    *next_write = request->me_market_update_;
                    incoming_md_updates_->updateWriteIndex();
                    TTT_MEASURE(T8_MarketDataConsumer_LFQueue_write, logger_);
                }
            }
            memcpy(socket->inbound_data_.data(), socket->inbound_data_.data() + i,
                   socket->next_rcv_valid_index_ - i);
            socket->next_rcv_valid_index_ -= i;
        }
        END_MEASURE(Trading_MarketDataConsumer_recvCallback, logger_);
    }
}

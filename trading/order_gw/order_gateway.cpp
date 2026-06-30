#include "order_gateway.h"

using namespace Common;

namespace Trading {
    OrderGateway::OrderGateway(ClientId client_id,
                               Exchange::ClientRequestLFQueue  *client_requests,
                               Exchange::ClientResponseLFQueue *client_responses,
                               std::string ip, const std::string &iface, int port)
        : client_id_(client_id), ip_(ip), iface_(iface), port_(port),
          outgoing_requests_(client_requests), incoming_responses_(client_responses),
          logger_(Common::createLogger("OrderGateway_" + std::to_string(client_id),
                                       "trading_order_gateway_" + std::to_string(client_id) + ".log")),
          tcp_socket_(logger_) {
        tcp_socket_.recv_callback_ = [this](auto socket, auto rx_time) { recvCallback(socket, rx_time); };
    }

    auto OrderGateway::run() noexcept -> void {
        LOG_INFO(logger_, "OrderGateway running");
        while (run_) {
            tcp_socket_.sendAndRecv();

            for (auto cr = outgoing_requests_->getNextToRead(); cr; cr = outgoing_requests_->getNextToRead()) {
                TTT_MEASURE(T11_OrderGateway_LFQueue_read, logger_);
                LOG_DEBUG(logger_, "Sending cid:{} seq:{} {}", client_id_, next_outgoing_seq_num_, cr->toString());

                START_MEASURE(Trading_TCPSocket_send);
                tcp_socket_.send(&next_outgoing_seq_num_, sizeof(next_outgoing_seq_num_));
                tcp_socket_.send(cr, sizeof(Exchange::MEClientRequest));
                END_MEASURE(Trading_TCPSocket_send, logger_);

                outgoing_requests_->updateReadIndex();
                TTT_MEASURE(T12_OrderGateway_TCP_write, logger_);
                ++next_outgoing_seq_num_;
            }
        }
    }

    auto OrderGateway::recvCallback(TCPSocket *socket, Nanos rx_time) noexcept -> void {
        TTT_MEASURE(T7t_OrderGateway_TCP_read, logger_);
        START_MEASURE(Trading_OrderGateway_recvCallback);

        LOG_DEBUG(logger_, "Received socket:{} len:{} rx:{}", socket->socket_fd_,
                  socket->next_rcv_valid_index_, rx_time);

        if (socket->next_rcv_valid_index_ >= sizeof(Exchange::OMClientResponse)) {
            size_t i = 0;
            for (; i + sizeof(Exchange::OMClientResponse) <= socket->next_rcv_valid_index_;
                 i += sizeof(Exchange::OMClientResponse)) {
                auto response = reinterpret_cast<const Exchange::OMClientResponse*>(socket->inbound_data_.data() + i);
                LOG_DEBUG(logger_, "Received {}", response->toString());

                if (response->me_client_response_.client_id_ != client_id_) {
                    LOG_DEBUG(logger_, "ERROR Wrong client id. expected:{} got:{}", client_id_,
                              response->me_client_response_.client_id_);
                    continue;
                }
                if (response->seq_num_ != next_exp_seq_num_) {
                    LOG_DEBUG(logger_, "ERROR Wrong seq. expected:{} got:{}", next_exp_seq_num_, response->seq_num_);
                    continue;
                }
                ++next_exp_seq_num_;

                auto next_write = incoming_responses_->getNextToWriteTo();
                *next_write = response->me_client_response_;
                incoming_responses_->updateWriteIndex();
                TTT_MEASURE(T8t_OrderGateway_LFQueue_write, logger_);
            }
            memcpy(socket->inbound_data_.data(), socket->inbound_data_.data() + i,
                   socket->next_rcv_valid_index_ - i);
            socket->next_rcv_valid_index_ -= i;
        }
        END_MEASURE(Trading_OrderGateway_recvCallback, logger_);
    }
}

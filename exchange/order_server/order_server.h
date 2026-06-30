#pragma once

#include <atomic>
#include <thread>

#include "common/thread_utils.h"
#include "common/macros.h"
#include "common/tcp_server.h"
#include "common/logger.h"
#include "common/perf_utils.h"

#include "order_server/client_request.h"
#include "order_server/client_response.h"
#include "order_server/fifo_sequencer.h"

namespace Exchange {
    class OrderServer {
    public:
        OrderServer(ClientRequestLFQueue *client_requests, ClientResponseLFQueue *client_responses,
                    const std::string &iface, int port);
        ~OrderServer();

        auto start() -> void;
        auto stop() -> void;

        auto run() noexcept {
            LOG_INFO(logger_, "OrderServer running");
            while (run_) {
                tcp_server_.poll();
                tcp_server_.sendAndRecv();

                for (auto client_response = outgoing_responses_->getNextToRead();
                     outgoing_responses_->size() && client_response;
                     client_response = outgoing_responses_->getNextToRead()) {
                    TTT_MEASURE(T5t_OrderServer_LFQueue_read, logger_);

                    auto &next_out_seq = cid_next_outgoing_seq_num_[client_response->client_id_];
                    LOG_DEBUG(logger_, "Processing cid:{} seq:{} {}", client_response->client_id_,
                              next_out_seq, client_response->toString());

                    ASSERT(cid_tcp_socket_[client_response->client_id_] != nullptr,
                           "No TCPSocket for ClientId:" + std::to_string(client_response->client_id_));

                    START_MEASURE(Exchange_TCPSocket_send);
                    cid_tcp_socket_[client_response->client_id_]->send(&next_out_seq, sizeof(next_out_seq));
                    cid_tcp_socket_[client_response->client_id_]->send(client_response, sizeof(MEClientResponse));
                    END_MEASURE(Exchange_TCPSocket_send, logger_);

                    outgoing_responses_->updateReadIndex();
                    TTT_MEASURE(T6t_OrderServer_TCP_write, logger_);
                    ++next_out_seq;
                }
            }
        }

        auto recvCallback(Common::TCPSocket *socket, Common::Nanos rx_time) noexcept {
            TTT_MEASURE(T1_OrderServer_TCP_read, logger_);
            LOG_DEBUG(logger_, "Received socket:{} len:{} rx:{}", socket->socket_fd_,
                      socket->next_rcv_valid_index_, rx_time);

            if (socket->next_rcv_valid_index_ >= sizeof(OMClientRequest)) {
                size_t i = 0;
                for (; i + sizeof(OMClientRequest) <= socket->next_rcv_valid_index_; i += sizeof(OMClientRequest)) {
                    auto request = reinterpret_cast<const OMClientRequest*>(socket->inbound_data_.data() + i);
                    LOG_DEBUG(logger_, "Received {}", request->toString());

                    const auto cid = request->me_client_request_.client_id_;

                    if (UNLIKELY(cid_tcp_socket_[cid] == nullptr))
                        cid_tcp_socket_[cid] = socket;

                    if (cid_tcp_socket_[cid] != socket) {
                        LOG_DEBUG(logger_, "ClientId:{} on wrong socket:{} expected:{}", cid,
                                  socket->socket_fd_, cid_tcp_socket_[cid]->socket_fd_);
                        const MEClientResponse reject{ClientResponseType::CANCEL_REJECTED, cid,
                            request->me_client_request_.ticker_id_,
                            request->me_client_request_.order_id_,
                            Common::OrderId_INVALID, Common::Side::INVALID,
                            Common::Price_INVALID, Common::Qty_INVALID, Common::Qty_INVALID};
                        outgoing_responses_->getNextToWriteTo()[0] = reject;
                        outgoing_responses_->updateWriteIndex();
                        continue;
                    }

                    auto &next_exp = cid_next_exp_seq_num_[cid];
                    if (request->seq_num_ != next_exp) {
                        LOG_DEBUG(logger_, "Wrong seq for cid:{} expected:{} got:{}", cid,
                                  next_exp, request->seq_num_);
                        const MEClientResponse reject{ClientResponseType::CANCEL_REJECTED, cid,
                            request->me_client_request_.ticker_id_,
                            request->me_client_request_.order_id_,
                            Common::OrderId_INVALID, Common::Side::INVALID,
                            Common::Price_INVALID, Common::Qty_INVALID, Common::Qty_INVALID};
                        outgoing_responses_->getNextToWriteTo()[0] = reject;
                        outgoing_responses_->updateWriteIndex();
                        continue;
                    }
                    ++next_exp;

                    START_MEASURE(Exchange_FIFOSequencer_addClientRequest);
                    fifo_sequencer_.addClientRequest(rx_time, request->me_client_request_);
                    END_MEASURE(Exchange_FIFOSequencer_addClientRequest, logger_);
                }
                memcpy(socket->inbound_data_.data(), socket->inbound_data_.data() + i,
                       socket->next_rcv_valid_index_ - i);
                socket->next_rcv_valid_index_ -= i;
            }
        }

        auto recvFinishedCallback() noexcept {
            START_MEASURE(Exchange_FIFOSequencer_sequenceAndPublish);
            fifo_sequencer_.sequenceAndPublish();
            END_MEASURE(Exchange_FIFOSequencer_sequenceAndPublish, logger_);
        }

        OrderServer()                                  = delete;
        OrderServer(const OrderServer&)                = delete;
        OrderServer(OrderServer&&)                     = delete;
        OrderServer& operator=(const OrderServer&)     = delete;
        OrderServer& operator=(OrderServer&&)          = delete;

    private:
        const std::string iface_;
        const int         port_ = 0;

        ClientResponseLFQueue *outgoing_responses_ = nullptr;

        std::atomic<bool> run_{false};
        std::thread*      server_thread_ = nullptr;
        quill::Logger*    logger_        = nullptr;

        std::array<size_t, Common::ME_MAX_NUM_CLIENTS>         cid_next_outgoing_seq_num_;
        std::array<size_t, Common::ME_MAX_NUM_CLIENTS>         cid_next_exp_seq_num_;
        std::array<Common::TCPSocket*, Common::ME_MAX_NUM_CLIENTS> cid_tcp_socket_;

        Common::TCPServer tcp_server_;
        FIFOSequencer     fifo_sequencer_;
    };
}

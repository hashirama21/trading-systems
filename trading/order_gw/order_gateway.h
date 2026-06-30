#pragma once

#include <atomic>
#include <thread>

#include "common/thread_utils.h"
#include "common/macros.h"
#include "common/tcp_socket.h"
#include "common/logger.h"
#include "common/perf_utils.h"

#include "exchange/order_server/client_request.h"
#include "exchange/order_server/client_response.h"

namespace Trading {
    class OrderGateway {
    public:
        OrderGateway(Common::ClientId client_id,
                     Exchange::ClientRequestLFQueue  *client_requests,
                     Exchange::ClientResponseLFQueue *client_responses,
                     std::string ip, const std::string &iface, int port);

        ~OrderGateway() {
            stop();
            if (gw_thread_) {
                gw_thread_->join();
                delete gw_thread_;
                gw_thread_ = nullptr;
            }
        }

        auto start() {
            run_ = true;
            ASSERT(tcp_socket_.connect(ip_, iface_, port_, false) >= 0,
                   "Unable to connect to ip:" + ip_ + " port:" + std::to_string(port_) +
                   " on iface:" + iface_ + " error:" + std::string(std::strerror(errno)));
            gw_thread_ = Common::createAndStartThread(-1, "Trading/OrderGateway", [this]() { run(); });
            ASSERT(gw_thread_ != nullptr, "Failed to start OrderGateway thread.");
        }

        auto stop() -> void { run_ = false; }

        OrderGateway()                                   = delete;
        OrderGateway(const OrderGateway&)                = delete;
        OrderGateway(OrderGateway&&)                     = delete;
        OrderGateway& operator=(const OrderGateway&)     = delete;
        OrderGateway& operator=(OrderGateway&&)          = delete;

    private:
        const Common::ClientId client_id_;
        std::string            ip_;
        const std::string      iface_;
        const int              port_ = 0;

        Exchange::ClientRequestLFQueue  *outgoing_requests_  = nullptr;
        Exchange::ClientResponseLFQueue *incoming_responses_  = nullptr;

        std::atomic<bool> run_{false};
        std::thread*      gw_thread_ = nullptr;
        quill::Logger*    logger_    = nullptr;

        size_t next_outgoing_seq_num_ = 1;
        size_t next_exp_seq_num_      = 1;

        Common::TCPSocket tcp_socket_;

        auto run() noexcept -> void;
        auto recvCallback(Common::TCPSocket *socket, Common::Nanos rx_time) noexcept -> void;
    };
}

#include "order_server.h"

namespace Exchange {
    OrderServer::OrderServer(ClientRequestLFQueue *client_requests, ClientResponseLFQueue *client_responses,
                             const std::string &iface, int port)
        : iface_(iface), port_(port), outgoing_responses_(client_responses),
          logger_(Common::createLogger("OrderServer", "exchange_order_server.log")),
          tcp_server_(logger_),
          fifo_sequencer_(client_requests, logger_) {
        cid_next_outgoing_seq_num_.fill(1);
        cid_next_exp_seq_num_.fill(1);
        cid_tcp_socket_.fill(nullptr);

        tcp_server_.recv_callback_          = [this](auto s, auto t) { recvCallback(s, t); };
        tcp_server_.recv_finished_callback_ = [this]() { recvFinishedCallback(); };
    }

    OrderServer::~OrderServer() {
        stop();
        if (server_thread_) {
            server_thread_->join();
            delete server_thread_;
            server_thread_ = nullptr;
        }
    }

    auto OrderServer::start() -> void {
        run_ = true;
        tcp_server_.listen(iface_, port_);
        server_thread_ = Common::createAndStartThread(-1, "Exchange/OrderServer", [this]() { run(); });
        ASSERT(server_thread_ != nullptr, "Failed to start OrderServer thread.");
    }

    auto OrderServer::stop() -> void {
        run_ = false;
    }
}

#include "order_manager.h"
#include "trade_engine.h"

using namespace Common;

namespace Trading {
    auto OrderManager::newOrder(OMOrder *order, TickerId ticker_id, Price price, Side side, Qty qty) noexcept -> void {
        const Exchange::MEClientRequest req{Exchange::ClientRequestType::NEW, trade_engine_->clientId(),
                                           ticker_id, next_order_id_, side, price, qty};
        trade_engine_->sendClientRequest(&req);

        *order = {ticker_id, next_order_id_, side, price, qty, OMOrderState::PENDING_NEW};
        ++next_order_id_;

        LOG_DEBUG(logger_, "Sent new order {} for {}", req.toString(), order->toString());
    }

    auto OrderManager::cancelOrder(OMOrder *order) noexcept -> void {
        const Exchange::MEClientRequest req{Exchange::ClientRequestType::CANCEL, trade_engine_->clientId(),
                                           order->ticker_id_, order->order_id_,
                                           order->side_, order->price_, order->qty_};
        trade_engine_->sendClientRequest(&req);

        order->order_state_ = OMOrderState::PENDING_CANCEL;
        LOG_DEBUG(logger_, "Sent cancel {} for {}", req.toString(), order->toString());
    }
}

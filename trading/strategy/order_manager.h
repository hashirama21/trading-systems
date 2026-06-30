#pragma once

#include "common/macros.h"
#include "common/logger.h"
#include "common/perf_utils.h"

#include "exchange/order_server/client_response.h"

#include "om_order.h"
#include "risk_manager.h"

namespace Trading {
    class TradeEngine;

    class OrderManager {
    public:
        OrderManager(quill::Logger *logger, TradeEngine *trade_engine, RiskManager &risk_manager)
            : trade_engine_(trade_engine), risk_manager_(risk_manager), logger_(logger) {}

        auto onOrderUpdate(const Exchange::MEClientResponse *cr) noexcept -> void {
            LOG_DEBUG(logger_, "{}", cr->toString());
            auto order = &ticker_side_order_.at(cr->ticker_id_).at(Common::sideToIndex(cr->side_));
            LOG_DEBUG(logger_, "{}", order->toString());

            switch (cr->type_) {
                case Exchange::ClientResponseType::ACCEPTED:
                    order->order_state_ = OMOrderState::LIVE;
                    break;
                case Exchange::ClientResponseType::CANCELED:
                    order->order_state_ = OMOrderState::DEAD;
                    break;
                case Exchange::ClientResponseType::FILLED:
                    order->qty_ = cr->leaves_qty_;
                    if (!order->qty_) order->order_state_ = OMOrderState::DEAD;
                    break;
                default:
                    break;
            }
        }

        auto newOrder(OMOrder *order, Common::TickerId ticker_id, Common::Price price,
                      Common::Side side, Common::Qty qty) noexcept -> void;

        auto cancelOrder(OMOrder *order) noexcept -> void;

        auto moveOrder(OMOrder *order, Common::TickerId ticker_id, Common::Price price,
                       Common::Side side, Common::Qty qty) noexcept {
            switch (order->order_state_) {
                case OMOrderState::LIVE:
                    if (order->price_ != price) {
                        START_MEASURE(Trading_OrderManager_cancelOrder);
                        cancelOrder(order);
                        END_MEASURE(Trading_OrderManager_cancelOrder, logger_);
                    }
                    break;
                case OMOrderState::INVALID:
                case OMOrderState::DEAD:
                    if (LIKELY(price != Common::Price_INVALID)) {
                        START_MEASURE(Trading_RiskManager_checkPreTradeRisk);
                        const auto risk = risk_manager_.checkPreTradeRisk(ticker_id, side, qty);
                        END_MEASURE(Trading_RiskManager_checkPreTradeRisk, logger_);
                        if (LIKELY(risk == RiskCheckResult::ALLOWED)) {
                            START_MEASURE(Trading_OrderManager_newOrder);
                            newOrder(order, ticker_id, price, side, qty);
                            END_MEASURE(Trading_OrderManager_newOrder, logger_);
                        } else {
                            LOG_DEBUG(logger_, "Ticker:{} Side:{} Qty:{} Risk:{}",
                                      Common::tickerIdToString(ticker_id), Common::sideToString(side),
                                      Common::qtyToString(qty), riskCheckResultToString(risk));
                        }
                    }
                    break;
                default:
                    break;
            }
        }

        auto moveOrders(Common::TickerId ticker_id, Common::Price bid_price,
                        Common::Price ask_price, Common::Qty clip) noexcept {
            {
                auto bid = &ticker_side_order_.at(ticker_id).at(Common::sideToIndex(Common::Side::BUY));
                START_MEASURE(Trading_OrderManager_moveOrder);
                moveOrder(bid, ticker_id, bid_price, Common::Side::BUY, clip);
                END_MEASURE(Trading_OrderManager_moveOrder, logger_);
            }
            {
                auto ask = &ticker_side_order_.at(ticker_id).at(Common::sideToIndex(Common::Side::SELL));
                START_MEASURE(Trading_OrderManager_moveOrder);
                moveOrder(ask, ticker_id, ask_price, Common::Side::SELL, clip);
                END_MEASURE(Trading_OrderManager_moveOrder, logger_);
            }
        }

        auto getOMOrderSideHashMap(Common::TickerId ticker_id) const {
            return &ticker_side_order_.at(ticker_id);
        }

        OrderManager()                                   = delete;
        OrderManager(const OrderManager&)                = delete;
        OrderManager(OrderManager&&)                     = delete;
        OrderManager& operator=(const OrderManager&)     = delete;
        OrderManager& operator=(OrderManager&&)          = delete;

    private:
        TradeEngine         *trade_engine_  = nullptr;
        const RiskManager   &risk_manager_;
        quill::Logger       *logger_        = nullptr;

        OMOrderTickerSideHashMap ticker_side_order_;
        Common::OrderId          next_order_id_ = 1;
    };
}

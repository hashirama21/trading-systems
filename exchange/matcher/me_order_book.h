#pragma once

#include "common/types.h"
#include "common/mem_pool.h"
#include "common/logger.h"
#include "common/perf_utils.h"

#include "order_server/client_response.h"
#include "market_data/market_update.h"

#include "me_order.h"

namespace Exchange {
    class MatchingEngine;

    class MEOrderBook final {
    public:
        explicit MEOrderBook(Common::TickerId ticker_id, quill::Logger* logger, MatchingEngine *matching_engine);
        ~MEOrderBook();

        auto add(Common::ClientId client_id, Common::OrderId client_order_id, Common::TickerId ticker_id,
                 Common::Side side, Common::Price price, Common::Qty qty) noexcept -> void;

        auto cancel(Common::ClientId client_id, Common::OrderId order_id,
                    Common::TickerId ticker_id) noexcept -> void;

        auto toString(bool detailed, bool validity_check) const -> std::string;

        MEOrderBook()                              = delete;
        MEOrderBook(const MEOrderBook&)            = delete;
        MEOrderBook(MEOrderBook&&)                 = delete;
        MEOrderBook& operator=(const MEOrderBook&) = delete;
        MEOrderBook& operator=(MEOrderBook&&)      = delete;

    private:
        Common::TickerId ticker_id_ = Common::TickerId_INVALID;
        MatchingEngine  *matching_engine_ = nullptr;

        ClientOrderHashMap      cid_oid_to_order_;
        Common::MemPool<MEOrdersAtPrice> orders_at_price_pool_;

        MEOrdersAtPrice *bids_by_price_ = nullptr;
        MEOrdersAtPrice *asks_by_price_ = nullptr;

        OrdersAtPriceHashMap price_orders_at_price_;

        Common::MemPool<MEOrder> order_pool_;

        MEClientResponse client_response_;
        MEMarketUpdate   market_update_;

        Common::OrderId next_market_order_id_ = 1;
        quill::Logger*  logger_ = nullptr;

        auto generateNewMarketOrderId() noexcept -> Common::OrderId {
            return next_market_order_id_++;
        }

        auto getOrdersAtPrice(Common::Price price) const noexcept -> MEOrdersAtPrice* {
            auto it = price_orders_at_price_.find(price);
            return it != price_orders_at_price_.end() ? it->second : nullptr;
        }

        auto addOrdersAtPrice(MEOrdersAtPrice *new_oap) noexcept {
            price_orders_at_price_[new_oap->price_] = new_oap;

            const auto best = (new_oap->side_ == Common::Side::BUY ? bids_by_price_ : asks_by_price_);
            if (UNLIKELY(!best)) {
                (new_oap->side_ == Common::Side::BUY ? bids_by_price_ : asks_by_price_) = new_oap;
                new_oap->prev_entry_ = new_oap->next_entry_ = new_oap;
            } else {
                auto target = best;
                bool add_after = ((new_oap->side_ == Common::Side::SELL && new_oap->price_ > target->price_) ||
                                  (new_oap->side_ == Common::Side::BUY  && new_oap->price_ < target->price_));
                if (add_after) {
                    target = target->next_entry_;
                    add_after = ((new_oap->side_ == Common::Side::SELL && new_oap->price_ > target->price_) ||
                                 (new_oap->side_ == Common::Side::BUY  && new_oap->price_ < target->price_));
                }
                while (add_after && target != best) {
                    add_after = ((new_oap->side_ == Common::Side::SELL && new_oap->price_ > target->price_) ||
                                 (new_oap->side_ == Common::Side::BUY  && new_oap->price_ < target->price_));
                    if (add_after) target = target->next_entry_;
                }
                if (add_after) {
                    if (target == best) target = best->prev_entry_;
                    new_oap->prev_entry_ = target;
                    target->next_entry_->prev_entry_ = new_oap;
                    new_oap->next_entry_ = target->next_entry_;
                    target->next_entry_ = new_oap;
                } else {
                    new_oap->prev_entry_ = target->prev_entry_;
                    new_oap->next_entry_ = target;
                    target->prev_entry_->next_entry_ = new_oap;
                    target->prev_entry_ = new_oap;

                    if ((new_oap->side_ == Common::Side::BUY  && new_oap->price_ > best->price_) ||
                        (new_oap->side_ == Common::Side::SELL && new_oap->price_ < best->price_)) {
                        target->next_entry_ = (target->next_entry_ == best ? new_oap : target->next_entry_);
                        (new_oap->side_ == Common::Side::BUY ? bids_by_price_ : asks_by_price_) = new_oap;
                    }
                }
            }
        }

        auto removeOrdersAtPrice(Common::Side side, Common::Price price) noexcept {
            const auto best = (side == Common::Side::BUY ? bids_by_price_ : asks_by_price_);
            auto oap = getOrdersAtPrice(price);

            if (UNLIKELY(oap->next_entry_ == oap)) {
                (side == Common::Side::BUY ? bids_by_price_ : asks_by_price_) = nullptr;
            } else {
                oap->prev_entry_->next_entry_ = oap->next_entry_;
                oap->next_entry_->prev_entry_ = oap->prev_entry_;
                if (oap == best)
                    (side == Common::Side::BUY ? bids_by_price_ : asks_by_price_) = oap->next_entry_;
                oap->prev_entry_ = oap->next_entry_ = nullptr;
            }

            price_orders_at_price_.erase(price);
            orders_at_price_pool_.deallocate(oap);
        }

        auto getNextPriority(Common::Price price) noexcept {
            const auto oap = getOrdersAtPrice(price);
            return oap ? oap->first_me_order_->prev_order_->priority_ + 1 : 1lu;
        }

        auto match(Common::TickerId ticker_id, Common::ClientId client_id, Common::Side side,
                   Common::OrderId client_order_id, Common::OrderId new_market_order_id,
                   MEOrder *itr, Common::Qty *leaves_qty) noexcept;

        auto checkForMatch(Common::ClientId client_id, Common::OrderId client_order_id,
                           Common::TickerId ticker_id, Common::Side side,
                           Common::Price price, Common::Qty qty,
                           Common::Qty new_market_order_id) noexcept;

        auto removeOrder(MEOrder *order) noexcept {
            auto oap = getOrdersAtPrice(order->price_);
            if (order->prev_order_ == order) {
                removeOrdersAtPrice(order->side_, order->price_);
            } else {
                const auto before = order->prev_order_;
                const auto after  = order->next_order_;
                before->next_order_ = after;
                after->prev_order_  = before;
                if (oap->first_me_order_ == order)
                    oap->first_me_order_ = after;
                order->prev_order_ = order->next_order_ = nullptr;
            }
            cid_oid_to_order_[order->client_id_].erase(order->client_order_id_);
            order_pool_.deallocate(order);
        }

        auto addOrder(MEOrder *order) noexcept {
            const auto oap = getOrdersAtPrice(order->price_);
            if (!oap) {
                order->next_order_ = order->prev_order_ = order;
                auto new_oap = orders_at_price_pool_.allocate(order->side_, order->price_, order, nullptr, nullptr);
                addOrdersAtPrice(new_oap);
            } else {
                auto first = oap->first_me_order_;
                first->prev_order_->next_order_ = order;
                order->prev_order_ = first->prev_order_;
                order->next_order_ = first;
                first->prev_order_ = order;
            }
            cid_oid_to_order_[order->client_id_][order->client_order_id_] = order;
        }
    };
}

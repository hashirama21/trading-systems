#pragma once

#include "common/types.h"
#include "common/mem_pool.h"
#include "common/logger.h"
#include "common/perf_utils.h"

#include "market_order.h"
#include "exchange/market_data/market_update.h"

namespace Trading {
    class TradeEngine;

    class MarketOrderBook final {
    public:
        MarketOrderBook(Common::TickerId ticker_id, quill::Logger *logger);
        ~MarketOrderBook();

        auto onMarketUpdate(const Exchange::MEMarketUpdate *market_update) noexcept -> void;

        auto setTradeEngine(TradeEngine *te) { trade_engine_ = te; }

        auto updateBBO(bool update_bid, bool update_ask) noexcept {
            if (update_bid) {
                if (bids_by_price_) {
                    bbo_.bid_price_ = bids_by_price_->price_;
                    bbo_.bid_qty_   = bids_by_price_->first_mkt_order_->qty_;
                    for (auto o = bids_by_price_->first_mkt_order_->next_order_;
                         o != bids_by_price_->first_mkt_order_; o = o->next_order_)
                        bbo_.bid_qty_ += o->qty_;
                } else {
                    bbo_.bid_price_ = Common::Price_INVALID;
                    bbo_.bid_qty_   = Common::Qty_INVALID;
                }
            }
            if (update_ask) {
                if (asks_by_price_) {
                    bbo_.ask_price_ = asks_by_price_->price_;
                    bbo_.ask_qty_   = asks_by_price_->first_mkt_order_->qty_;
                    for (auto o = asks_by_price_->first_mkt_order_->next_order_;
                         o != asks_by_price_->first_mkt_order_; o = o->next_order_)
                        bbo_.ask_qty_ += o->qty_;
                } else {
                    bbo_.ask_price_ = Common::Price_INVALID;
                    bbo_.ask_qty_   = Common::Qty_INVALID;
                }
            }
        }

        auto getBBO() const noexcept -> const BBO* { return &bbo_; }

        auto toString(bool detailed, bool validity_check) const -> std::string;

        MarketOrderBook()                                    = delete;
        MarketOrderBook(const MarketOrderBook&)              = delete;
        MarketOrderBook(MarketOrderBook&&)                   = delete;
        MarketOrderBook& operator=(const MarketOrderBook&)   = delete;
        MarketOrderBook& operator=(MarketOrderBook&&)        = delete;

    private:
        const Common::TickerId ticker_id_;
        TradeEngine           *trade_engine_ = nullptr;

        OrderHashMap              oid_to_order_;
        Common::MemPool<MarketOrdersAtPrice> orders_at_price_pool_;

        MarketOrdersAtPrice *bids_by_price_ = nullptr;
        MarketOrdersAtPrice *asks_by_price_ = nullptr;

        OrdersAtPriceHashMap      price_orders_at_price_;
        Common::MemPool<MarketOrder> order_pool_;

        BBO            bbo_;
        quill::Logger *logger_ = nullptr;

        auto getOrdersAtPrice(Common::Price price) const noexcept -> MarketOrdersAtPrice* {
            auto it = price_orders_at_price_.find(price);
            return it != price_orders_at_price_.end() ? it->second : nullptr;
        }

        auto addOrdersAtPrice(MarketOrdersAtPrice *new_oap) noexcept {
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

        auto removeOrder(MarketOrder *order) noexcept -> void {
            auto oap = getOrdersAtPrice(order->price_);
            if (order->prev_order_ == order) {
                removeOrdersAtPrice(order->side_, order->price_);
            } else {
                const auto before = order->prev_order_;
                const auto after  = order->next_order_;
                before->next_order_ = after;
                after->prev_order_  = before;
                if (oap->first_mkt_order_ == order)
                    oap->first_mkt_order_ = after;
                order->prev_order_ = order->next_order_ = nullptr;
            }
            oid_to_order_.erase(order->order_id_);
            order_pool_.deallocate(order);
        }

        auto addOrder(MarketOrder *order) noexcept -> void {
            const auto oap = getOrdersAtPrice(order->price_);
            if (!oap) {
                order->next_order_ = order->prev_order_ = order;
                auto new_oap = orders_at_price_pool_.allocate(order->side_, order->price_, order, nullptr, nullptr);
                addOrdersAtPrice(new_oap);
            } else {
                auto first = oap->first_mkt_order_;
                first->prev_order_->next_order_ = order;
                order->prev_order_ = first->prev_order_;
                order->next_order_ = first;
                first->prev_order_ = order;
            }
            oid_to_order_[order->order_id_] = order;
        }
    };
}

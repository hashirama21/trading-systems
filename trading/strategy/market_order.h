#pragma once

#include <sstream>
#include <unordered_map>

#include "common/types.h"

namespace Trading {
    struct MarketOrder {
        Common::OrderId   order_id_  = Common::OrderId_INVALID;
        Common::Side      side_      = Common::Side::INVALID;
        Common::Price     price_     = Common::Price_INVALID;
        Common::Qty       qty_       = Common::Qty_INVALID;
        Common::Priority  priority_  = Common::Priority_INVALID;

        MarketOrder *prev_order_ = nullptr;
        MarketOrder *next_order_ = nullptr;

        MarketOrder() = default;

        MarketOrder(Common::OrderId order_id, Common::Side side, Common::Price price, Common::Qty qty,
                    Common::Priority priority, MarketOrder *prev_order, MarketOrder *next_order) noexcept
            : order_id_(order_id), side_(side), price_(price), qty_(qty), priority_(priority),
              prev_order_(prev_order), next_order_(next_order) {}

        auto toString() const -> std::string;
    };

    struct MarketOrdersAtPrice {
        Common::Side  side_  = Common::Side::INVALID;
        Common::Price price_ = Common::Price_INVALID;

        MarketOrder *first_mkt_order_ = nullptr;

        MarketOrdersAtPrice *prev_entry_ = nullptr;
        MarketOrdersAtPrice *next_entry_ = nullptr;

        MarketOrdersAtPrice() = default;

        MarketOrdersAtPrice(Common::Side side, Common::Price price, MarketOrder *first,
                            MarketOrdersAtPrice *prev, MarketOrdersAtPrice *next)
            : side_(side), price_(price), first_mkt_order_(first), prev_entry_(prev), next_entry_(next) {}

        auto toString() const {
            std::stringstream ss;
            ss << "MarketOrdersAtPrice["
               << "side:"  << Common::sideToString(side_) << " "
               << "price:" << Common::priceToString(price_) << " "
               << "first:" << (first_mkt_order_ ? first_mkt_order_->toString() : "null") << " "
               << "prev:"  << Common::priceToString(prev_entry_ ? prev_entry_->price_ : Common::Price_INVALID) << " "
               << "next:"  << Common::priceToString(next_entry_ ? next_entry_->price_ : Common::Price_INVALID)
               << "]";
            return ss.str();
        }
    };

    using OrdersAtPriceHashMap    = std::unordered_map<Common::Price, MarketOrdersAtPrice*>;
    using OrderHashMap            = std::unordered_map<Common::OrderId, MarketOrder*>;
    using MarketOrderBookHashMap  = std::array<class MarketOrderBook*, Common::ME_MAX_TICKERS>;

    struct BBO {
        Common::Price bid_price_ = Common::Price_INVALID, ask_price_ = Common::Price_INVALID;
        Common::Qty   bid_qty_   = Common::Qty_INVALID,   ask_qty_   = Common::Qty_INVALID;

        auto toString() const {
            std::stringstream ss;
            ss << "BBO{"
               << Common::qtyToString(bid_qty_) << "@" << Common::priceToString(bid_price_)
               << "X"
               << Common::priceToString(ask_price_) << "@" << Common::qtyToString(ask_qty_)
               << "}";
            return ss.str();
        }
    };
}

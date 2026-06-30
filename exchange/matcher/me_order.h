#pragma once

#include <sstream>
#include <unordered_map>

#include "common/types.h"

namespace Exchange {
    struct MEOrder {
        Common::TickerId ticker_id_        = Common::TickerId_INVALID;
        Common::ClientId client_id_        = Common::ClientId_INVALID;
        Common::OrderId  client_order_id_  = Common::OrderId_INVALID;
        Common::OrderId  market_order_id_  = Common::OrderId_INVALID;
        Common::Side     side_             = Common::Side::INVALID;
        Common::Price    price_            = Common::Price_INVALID;
        Common::Qty      qty_              = Common::Qty_INVALID;
        Common::Priority priority_         = Common::Priority_INVALID;

        MEOrder *prev_order_ = nullptr;
        MEOrder *next_order_ = nullptr;

        MEOrder() = default;

        MEOrder(Common::TickerId ticker_id, Common::ClientId client_id, Common::OrderId client_order_id,
                Common::OrderId market_order_id, Common::Side side, Common::Price price,
                Common::Qty qty, Common::Priority priority, MEOrder *prev_order, MEOrder *next_order) noexcept
            : ticker_id_(ticker_id), client_id_(client_id), client_order_id_(client_order_id),
              market_order_id_(market_order_id), side_(side), price_(price), qty_(qty),
              priority_(priority), prev_order_(prev_order), next_order_(next_order) {}

        auto toString() const -> std::string;
    };

    using ClientOrderHashMap = std::unordered_map<Common::ClientId, std::unordered_map<Common::OrderId, MEOrder*>>;

    struct MEOrdersAtPrice {
        Common::Side     side_  = Common::Side::INVALID;
        Common::Price    price_ = Common::Price_INVALID;

        MEOrder *first_me_order_ = nullptr;

        MEOrdersAtPrice *prev_entry_ = nullptr;
        MEOrdersAtPrice *next_entry_ = nullptr;

        MEOrdersAtPrice() = default;

        MEOrdersAtPrice(Common::Side side, Common::Price price, MEOrder *first_me_order,
                        MEOrdersAtPrice *prev_entry, MEOrdersAtPrice *next_entry)
            : side_(side), price_(price), first_me_order_(first_me_order),
              prev_entry_(prev_entry), next_entry_(next_entry) {}

        auto toString() const {
            std::stringstream ss;
            ss << "MEOrdersAtPrice["
               << "side:"  << Common::sideToString(side_) << " "
               << "price:" << Common::priceToString(price_) << " "
               << "first_me_order:" << (first_me_order_ ? first_me_order_->toString() : "null") << " "
               << "prev:"  << Common::priceToString(prev_entry_ ? prev_entry_->price_ : Common::Price_INVALID) << " "
               << "next:"  << Common::priceToString(next_entry_ ? next_entry_->price_ : Common::Price_INVALID)
               << "]";
            return ss.str();
        }
    };

    using OrdersAtPriceHashMap = std::unordered_map<Common::Price, MEOrdersAtPrice*>;
    using OrderBookHashMap     = std::array<class MEOrderBook*, Common::ME_MAX_TICKERS>;
}

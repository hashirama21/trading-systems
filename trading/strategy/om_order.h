#pragma once

#include <array>
#include <sstream>

#include "common/types.h"

namespace Trading {
    enum class OMOrderState : int8_t {
        INVALID        = 0,
        PENDING_NEW    = 1,
        LIVE           = 2,
        PENDING_CANCEL = 3,
        DEAD           = 4
    };

    inline auto OMOrderStateToString(OMOrderState state) -> std::string {
        switch (state) {
            case OMOrderState::PENDING_NEW:    return "PENDING_NEW";
            case OMOrderState::LIVE:           return "LIVE";
            case OMOrderState::PENDING_CANCEL: return "PENDING_CANCEL";
            case OMOrderState::DEAD:           return "DEAD";
            case OMOrderState::INVALID:        return "INVALID";
        }
        return "UNKNOWN";
    }

    struct OMOrder {
        Common::TickerId ticker_id_    = Common::TickerId_INVALID;
        Common::OrderId  order_id_     = Common::OrderId_INVALID;
        Common::Side     side_         = Common::Side::INVALID;
        Common::Price    price_        = Common::Price_INVALID;
        Common::Qty      qty_          = Common::Qty_INVALID;
        OMOrderState     order_state_  = OMOrderState::INVALID;

        auto toString() const {
            std::stringstream ss;
            ss << "OMOrder["
               << "tid:"   << Common::tickerIdToString(ticker_id_) << " "
               << "oid:"   << Common::orderIdToString(order_id_) << " "
               << "side:"  << Common::sideToString(side_) << " "
               << "price:" << Common::priceToString(price_) << " "
               << "qty:"   << Common::qtyToString(qty_) << " "
               << "state:" << OMOrderStateToString(order_state_)
               << "]";
            return ss.str();
        }
    };

    using OMOrderSideHashMap        = std::array<OMOrder, Common::sideToIndex(Common::Side::MAX) + 1>;
    using OMOrderTickerSideHashMap  = std::array<OMOrderSideHashMap, Common::ME_MAX_TICKERS>;
}

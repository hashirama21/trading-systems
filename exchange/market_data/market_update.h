#pragma once

#include <sstream>

#include "common/types.h"
#include "common/lf_queue.h"

namespace Exchange {
    enum class MarketUpdateType : uint8_t {
        INVALID        = 0,
        CLEAR          = 1,
        ADD            = 2,
        MODIFY         = 3,
        CANCEL         = 4,
        TRADE          = 5,
        SNAPSHOT_START = 6,
        SNAPSHOT_END   = 7
    };

    inline std::string marketUpdateTypeToString(MarketUpdateType type) {
        switch (type) {
            case MarketUpdateType::CLEAR:          return "CLEAR";
            case MarketUpdateType::ADD:            return "ADD";
            case MarketUpdateType::MODIFY:         return "MODIFY";
            case MarketUpdateType::CANCEL:         return "CANCEL";
            case MarketUpdateType::TRADE:          return "TRADE";
            case MarketUpdateType::SNAPSHOT_START: return "SNAPSHOT_START";
            case MarketUpdateType::SNAPSHOT_END:   return "SNAPSHOT_END";
            case MarketUpdateType::INVALID:        return "INVALID";
        }
        return "UNKNOWN";
    }

#pragma pack(push, 1)
    struct MEMarketUpdate {
        MarketUpdateType  type_      = MarketUpdateType::INVALID;
        Common::OrderId   order_id_  = Common::OrderId_INVALID;
        Common::TickerId  ticker_id_ = Common::TickerId_INVALID;
        Common::Side      side_      = Common::Side::INVALID;
        Common::Price     price_     = Common::Price_INVALID;
        Common::Qty       qty_       = Common::Qty_INVALID;
        Common::Priority  priority_  = Common::Priority_INVALID;

        auto toString() const {
            std::stringstream ss;
            ss << "MEMarketUpdate["
               << " type:"    << marketUpdateTypeToString(type_)
               << " ticker:"  << Common::tickerIdToString(ticker_id_)
               << " oid:"     << Common::orderIdToString(order_id_)
               << " side:"    << Common::sideToString(side_)
               << " qty:"     << Common::qtyToString(qty_)
               << " price:"   << Common::priceToString(price_)
               << " priority:"<< Common::priorityToString(priority_)
               << "]";
            return ss.str();
        }
    };

    struct MDPMarketUpdate {
        size_t          seq_num_          = 0;
        MEMarketUpdate  me_market_update_;

        auto toString() const {
            std::stringstream ss;
            ss << "MDPMarketUpdate[seq:" << seq_num_ << " " << me_market_update_.toString() << "]";
            return ss.str();
        }
    };
#pragma pack(pop)

    using MEMarketUpdateLFQueue  = Common::LFQueue<MEMarketUpdate>;
    using MDPMarketUpdateLFQueue = Common::LFQueue<MDPMarketUpdate>;
}

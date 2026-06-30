#pragma once

#include <sstream>

#include "common/types.h"
#include "common/lf_queue.h"

namespace Exchange {
    enum class ClientRequestType : uint8_t {
        INVALID = 0,
        NEW     = 1,
        CANCEL  = 2
    };

    inline std::string clientRequestTypeToString(ClientRequestType type) {
        switch (type) {
            case ClientRequestType::NEW:    return "NEW";
            case ClientRequestType::CANCEL: return "CANCEL";
            case ClientRequestType::INVALID:return "INVALID";
        }
        return "UNKNOWN";
    }

#pragma pack(push, 1)
    struct MEClientRequest {
        ClientRequestType type_      = ClientRequestType::INVALID;
        Common::ClientId  client_id_ = Common::ClientId_INVALID;
        Common::TickerId  ticker_id_ = Common::TickerId_INVALID;
        Common::OrderId   order_id_  = Common::OrderId_INVALID;
        Common::Side      side_      = Common::Side::INVALID;
        Common::Price     price_     = Common::Price_INVALID;
        Common::Qty       qty_       = Common::Qty_INVALID;

        auto toString() const {
            std::stringstream ss;
            ss << "MEClientRequest["
               << "type:"   << clientRequestTypeToString(type_)
               << " client:" << Common::clientIdToString(client_id_)
               << " ticker:" << Common::tickerIdToString(ticker_id_)
               << " oid:"   << Common::orderIdToString(order_id_)
               << " side:"  << Common::sideToString(side_)
               << " qty:"   << Common::qtyToString(qty_)
               << " price:" << Common::priceToString(price_)
               << "]";
            return ss.str();
        }
    };

    struct OMClientRequest {
        size_t          seq_num_           = 0;
        MEClientRequest me_client_request_;

        auto toString() const {
            std::stringstream ss;
            ss << "OMClientRequest[seq:" << seq_num_ << " " << me_client_request_.toString() << "]";
            return ss.str();
        }
    };
#pragma pack(pop)

    using ClientRequestLFQueue = Common::LFQueue<MEClientRequest>;
}

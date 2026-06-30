#pragma once

#include <sstream>

#include "common/macros.h"
#include "common/logger.h"

#include "position_keeper.h"
#include "om_order.h"

namespace Trading {
    class OrderManager;

    enum class RiskCheckResult : int8_t {
        INVALID          = 0,
        ORDER_TOO_LARGE  = 1,
        POSITION_TOO_LARGE = 2,
        LOSS_TOO_LARGE   = 3,
        ALLOWED          = 4
    };

    inline auto riskCheckResultToString(RiskCheckResult r) {
        switch (r) {
            case RiskCheckResult::INVALID:            return "INVALID";
            case RiskCheckResult::ORDER_TOO_LARGE:    return "ORDER_TOO_LARGE";
            case RiskCheckResult::POSITION_TOO_LARGE: return "POSITION_TOO_LARGE";
            case RiskCheckResult::LOSS_TOO_LARGE:     return "LOSS_TOO_LARGE";
            case RiskCheckResult::ALLOWED:            return "ALLOWED";
        }
        return "";
    }

    struct RiskInfo {
        const PositionInfo *position_info_ = nullptr;
        Common::RiskCfg     risk_cfg_;

        auto checkPreTradeRisk(Common::Side side, Common::Qty qty) const noexcept {
            if (UNLIKELY(qty > risk_cfg_.max_order_size_))
                return RiskCheckResult::ORDER_TOO_LARGE;
            if (UNLIKELY(std::abs(position_info_->position_ + Common::sideToValue(side) * static_cast<int32_t>(qty))
                         > static_cast<int32_t>(risk_cfg_.max_position_)))
                return RiskCheckResult::POSITION_TOO_LARGE;
            if (UNLIKELY(position_info_->total_pnl_ < risk_cfg_.max_loss_))
                return RiskCheckResult::LOSS_TOO_LARGE;
            return RiskCheckResult::ALLOWED;
        }

        auto toString() const {
            std::stringstream ss;
            ss << "RiskInfo[pos:" << position_info_->toString() << " " << risk_cfg_.toString() << "]";
            return ss.str();
        }
    };

    using TickerRiskInfoHashMap = std::array<RiskInfo, Common::ME_MAX_TICKERS>;

    class RiskManager {
    public:
        RiskManager(quill::Logger *logger, const PositionKeeper *position_keeper,
                    const Common::TradeEngineCfgHashMap &ticker_cfg);

        auto checkPreTradeRisk(Common::TickerId ticker_id, Common::Side side, Common::Qty qty) const noexcept {
            return ticker_risk_.at(ticker_id).checkPreTradeRisk(side, qty);
        }

        RiskManager()                                  = delete;
        RiskManager(const RiskManager&)                = delete;
        RiskManager(RiskManager&&)                     = delete;
        RiskManager& operator=(const RiskManager&)     = delete;
        RiskManager& operator=(RiskManager&&)          = delete;

    private:
        quill::Logger        *logger_      = nullptr;
        TickerRiskInfoHashMap ticker_risk_;
    };
}

#include "risk_manager.h"
#include "order_manager.h"

namespace Trading {
    RiskManager::RiskManager(quill::Logger *logger, const PositionKeeper *position_keeper,
                             const Common::TradeEngineCfgHashMap &ticker_cfg)
        : logger_(logger) {
        for (Common::TickerId i = 0; i < Common::ME_MAX_TICKERS; ++i) {
            ticker_risk_.at(i).position_info_ = position_keeper->getPositionInfo(i);
            ticker_risk_.at(i).risk_cfg_      = ticker_cfg[i].risk_cfg_;
        }
    }
}
